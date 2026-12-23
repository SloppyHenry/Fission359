// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/analysis/orientation.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numbers>
#include <tuple>

namespace fission::analysis {
namespace {

using Vec = std::array<double, 3>;

// Weights of the score (AP-3.6, docs/arbeitspakete/anleitungen/AP-3.6.md). Overhang matters
// most (it decides whether the print works), then the load, then the base and the height.
constexpr double kWeightOverhang = 3.0;
constexpr double kWeightBase = 1.5;
constexpr double kWeightHeight = 0.5;
constexpr double kWeightLoad = 2.5;
constexpr double kBedTolerance = 0.05; // mm: "on the bed"
constexpr double kFlatDown = 0.9999;   // n . down: a flat underside

double dot(const Vec& a, const Vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
Vec normalised(const Vec& v) {
    const double len = std::sqrt(dot(v, v));
    return len > 0 ? Vec{v[0] / len, v[1] / len, v[2] / len} : Vec{0, 0, 0};
}

// The turn that brings `d` to (0, 0, -1) (Rodrigues).
std::array<double, 9> turnDownTo(const Vec& d) {
    const Vec target{0, 0, -1};
    const double c = dot(d, target);
    if (c > 1.0 - 1e-12)
        return {1, 0, 0, 0, 1, 0, 0, 0, 1};
    if (c < -1.0 + 1e-12)
        return {1, 0, 0, 0, -1, 0, 0, 0, -1}; // half a turn about X
    const Vec v = cross(d, target);
    const double k = 1.0 / (1.0 + c);
    return {1 - k * (v[1] * v[1] + v[2] * v[2]),
            -v[2] + k * v[0] * v[1],
            v[1] + k * v[0] * v[2],
            v[2] + k * v[0] * v[1],
            1 - k * (v[0] * v[0] + v[2] * v[2]),
            -v[0] + k * v[1] * v[2],
            -v[1] + k * v[0] * v[2],
            v[0] + k * v[1] * v[2],
            1 - k * (v[0] * v[0] + v[1] * v[1])};
}

struct Tri {
    std::array<Vec, 3> p;
    Vec n{};
    double area = 0;
};

} // namespace

std::optional<std::vector<OrientationCandidate>>
suggestOrientations(const geo::TriangleMesh& mesh, const OrientationOptions& options,
                    const core::CancelToken& cancel) {
    std::vector<Tri> tris;
    tris.reserve(mesh.triangleCount());
    double total = 0;
    for (std::size_t i = 0; i < mesh.triangleCount(); ++i) {
        Tri t;
        for (int k = 0; k < 3; ++k) {
            const auto& q = mesh.positions[mesh.indices[i * 3 + k]];
            t.p[k] = {q.x, q.y, q.z};
        }
        const Vec e1{t.p[1][0] - t.p[0][0], t.p[1][1] - t.p[0][1], t.p[1][2] - t.p[0][2]};
        const Vec e2{t.p[2][0] - t.p[0][0], t.p[2][1] - t.p[0][1], t.p[2][2] - t.p[0][2]};
        const Vec c = cross(e1, e2);
        const double len = std::sqrt(dot(c, c));
        if (len < 1e-12)
            continue;
        t.area = len / 2;
        t.n = {c[0] / len, c[1] / len, c[2] / len};
        total += t.area;
        tris.push_back(t);
    }
    if (tris.empty() || total <= 0)
        return std::vector<OrientationCandidate>{};
    if (cancel.stop_requested())
        return std::nullopt;

    // Directions to try: the present one, the 5 other main ones, and the biggest flat faces.
    std::vector<Vec> directions{{0, 0, -1}, {0, 0, 1}, {1, 0, 0},
                                {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
    {
        // Flat faces: triangles with the same normal (about 0.3 degrees) and plane.
        std::map<std::tuple<int, int, int, long>, std::pair<double, Vec>> groups;
        for (const Tri& t : tris) {
            const double off = dot(t.n, t.p[0]);
            const auto key = std::make_tuple(static_cast<int>(std::lround(t.n[0] * 200)),
                                             static_cast<int>(std::lround(t.n[1] * 200)),
                                             static_cast<int>(std::lround(t.n[2] * 200)),
                                             std::lround(off / 0.05));
            auto& g = groups[key];
            g.first += t.area;
            g.second = t.n;
        }
        std::vector<std::pair<double, Vec>> faces;
        for (const auto& [key, g] : groups) {
            if (g.first >= 0.005 * total && g.first >= 4.0)
                faces.push_back(g);
        }
        std::sort(faces.begin(), faces.end(),
                  [](const auto& a, const auto& b) { return a.first > b.first; });
        if (faces.size() > options.largestFaces)
            faces.resize(options.largestFaces);
        for (const auto& f : faces) {
            const Vec d = normalised(f.second);
            bool known = false;
            for (const Vec& e : directions)
                known = known || dot(d, e) > 0.9998; // about 1 degree
            if (!known)
                directions.push_back(d);
        }
    }

    const std::optional<Vec> load =
        options.load ? std::optional<Vec>(normalised(*options.load)) : std::nullopt;
    // The arm the load pulls on: from the centre of gravity to its point, across the load. Short
    // ones do not count (a face that lies just beside the middle), 10 % of the part's size do
    // fully.
    Vec arm{};
    double armCounts = 0.0;
    if (load && options.loadAt) {
        Vec low{1e300, 1e300, 1e300};
        Vec high{-1e300, -1e300, -1e300};
        for (const Tri& t : tris)
            for (const Vec& p : t.p)
                for (std::size_t k = 0; k < 3; ++k) {
                    low[k] = std::min(low[k], p[k]);
                    high[k] = std::max(high[k], p[k]);
                }
        const Vec size{high[0] - low[0], high[1] - low[1], high[2] - low[2]};
        // Tetrahedra from a corner of the box to every triangle.
        double volume = 0.0;
        Vec moment{};
        for (const Tri& t : tris) {
            Vec q[3];
            for (int i = 0; i < 3; ++i)
                q[i] = {t.p[i][0] - low[0], t.p[i][1] - low[1], t.p[i][2] - low[2]};
            const double v = dot(q[0], cross(q[1], q[2]));
            volume += v;
            for (std::size_t k = 0; k < 3; ++k)
                moment[k] += v * (q[0][k] + q[1][k] + q[2][k]) / 4.0;
        }
        const double diagonal = std::sqrt(dot(size, size));
        if (volume > 1e-9 * diagonal * diagonal * diagonal) {
            for (std::size_t k = 0; k < 3; ++k)
                arm[k] = (*options.loadAt)[k] - (low[k] + moment[k] / volume);
            const double along = dot(arm, *load);
            for (std::size_t k = 0; k < 3; ++k)
                arm[k] -= along * (*load)[k];
            const double length = std::sqrt(dot(arm, arm));
            armCounts = std::clamp((length / diagonal - 0.05) / 0.05, 0.0, 1.0);
            if (armCounts > 0.0)
                arm = normalised(arm);
        }
    }
    const double limitCos = std::cos((90.0 - options.overhangDegrees) * std::numbers::pi / 180.0);

    std::vector<OrientationCandidate> out;
    for (const Vec& d : directions) {
        if (cancel.stop_requested())
            return std::nullopt;
        OrientationCandidate c;
        c.down = d;
        c.rotation = turnDownTo(d);
        c.isCurrent = d[2] < -0.9999;
        // Height along "up" = -d.
        double zmin = 1e300, zmax = -1e300;
        for (const Tri& t : tris)
            for (const Vec& p : t.p) {
                const double z = -dot(p, d);
                zmin = std::min(zmin, z);
                zmax = std::max(zmax, z);
            }
        c.height = zmax - zmin;
        c.lift = -zmin;
        for (const Tri& t : tris) {
            const double down = dot(t.n, d);
            if (down <= limitCos)
                continue;
            double zhi = -1e300;
            for (const Vec& p : t.p)
                zhi = std::max(zhi, -dot(p, d) - zmin);
            if (down > kFlatDown && zhi < kBedTolerance) {
                c.baseArea += t.area;
            } else {
                c.overhangArea += t.area;
            }
        }
        c.overhangShare = c.overhangArea / total;
        if (load)
            c.loadAcross = std::max(std::abs(dot(*load, d)), armCounts * std::abs(dot(arm, d)));
        out.push_back(std::move(c));
    }

    // Score: normalised over the candidates, higher is better.
    double maxBase = 0, minH = 1e300, maxH = 0;
    for (const auto& c : out) {
        maxBase = std::max(maxBase, c.baseArea);
        minH = std::min(minH, c.height);
        maxH = std::max(maxH, c.height);
    }
    for (auto& c : out) {
        const double base = maxBase > 0 ? c.baseArea / maxBase : 0.0;
        const double height = maxH > minH ? (c.height - minH) / (maxH - minH) : 0.0;
        c.score = -kWeightOverhang * c.overhangShare + kWeightBase * base - kWeightHeight * height -
                  (load ? kWeightLoad * c.loadAcross : 0.0);
    }
    const OrientationCandidate current =
        *std::find_if(out.begin(), out.end(), [](const auto& c) { return c.isCurrent; });
    for (auto& c : out) {
        if (c.isCurrent)
            continue;
        if (c.overhangShare < current.overhangShare - 0.02)
            c.reasons.push_back(OrientationReason::lessOverhang);
        if (load && c.loadAcross < current.loadAcross - 0.2)
            c.reasons.push_back(OrientationReason::stronger);
        if (c.baseArea > current.baseArea * 1.5 && c.baseArea > 4.0)
            c.reasons.push_back(OrientationReason::bigBase);
        if (c.height < current.height * 0.8)
            c.reasons.push_back(OrientationReason::lower);
    }
    std::stable_sort(out.begin(), out.end(),
                     [](const auto& a, const auto& b) { return a.score > b.score; });
    return out;
}

} // namespace fission::analysis
