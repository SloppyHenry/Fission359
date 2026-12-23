// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/analysis/printcheck.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <thread>
#include <unordered_map>

namespace fission::analysis {
namespace {

using Vec = std::array<double, 3>;

Vec vec(const geo::Point3f& p) {
    return {p.x, p.y, p.z};
}
Vec sub(const Vec& a, const Vec& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}
Vec cross(const Vec& a, const Vec& b) {
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}
double dot(const Vec& a, const Vec& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
double length(const Vec& a) {
    return std::sqrt(dot(a, a));
}

constexpr double kBedEps = 0.05;     // mm: "on the bed"
constexpr double kStartHeight = 0.2; // mm: grows this far alone before it meets the rest: a layer
constexpr std::size_t kMaxMarked = 2000;

struct Tri {
    std::array<Vec, 3> p;
    Vec n{}; // unit normal (zero for a degenerate triangle)
    double area = 0;
    Vec lo{}, hi{};
    Vec centroid{};
};

struct Node {
    Vec lo, hi;
    std::uint32_t left = 0;  // child index, or first triangle slot for a leaf
    std::uint32_t right = 0; // second child (inner node)
    std::uint32_t count = 0; // > 0: leaf with this many triangles
};

class Bvh {
public:
    explicit Bvh(const std::vector<Tri>& tris) : tris_(tris), order_(tris.size()) {
        std::iota(order_.begin(), order_.end(), 0U);
        if (!tris.empty()) {
            nodes_.reserve(tris.size());
            build(0, static_cast<std::uint32_t>(tris.size()));
        }
    }

    // Nearest hit of the ray (o + t d, t in (tMin, tMax)); returns triangle index or -1.
    long nearest(const Vec& o, const Vec& d, double tMin, double tMax, std::uint32_t skip,
                 double& tOut) const {
        long best = -1;
        if (nodes_.empty())
            return best;
        std::array<std::uint32_t, 64> stack{};
        int sp = 0;
        stack[sp++] = 0;
        const Vec inv{safeInv(d[0]), safeInv(d[1]), safeInv(d[2])};
        while (sp > 0) {
            const Node& nd = nodes_[stack[--sp]];
            if (!boxHit(nd, o, inv, tMax))
                continue;
            if (nd.count > 0) {
                for (std::uint32_t i = 0; i < nd.count; ++i) {
                    const std::uint32_t t = order_[nd.left + i];
                    if (t == skip)
                        continue;
                    double th = 0;
                    if (rayTri(tris_[t], o, d, th) && th > tMin && th < tMax) {
                        tMax = th;
                        best = t;
                    }
                }
            } else if (sp + 2 <= 64) {
                stack[sp++] = nd.left;
                stack[sp++] = nd.right;
            }
        }
        tOut = tMax;
        return best;
    }

    // Calls f(a, b) for every pair of triangles whose boxes overlap (a < b).
    template <class F> void pairs(F&& f, const core::CancelToken& cancel) const {
        if (nodes_.empty())
            return;
        std::vector<std::pair<std::uint32_t, std::uint32_t>> stack;
        stack.emplace_back(0, 0);
        std::size_t steps = 0;
        while (!stack.empty()) {
            if ((++steps & 1023U) == 0 && cancel.stop_requested())
                return;
            auto [ia, ib] = stack.back();
            stack.pop_back();
            const Node& a = nodes_[ia];
            const Node& b = nodes_[ib];
            if (ia != ib && !boxesOverlap(a, b))
                continue;
            if (a.count > 0 && b.count > 0) {
                for (std::uint32_t i = 0; i < a.count; ++i) {
                    for (std::uint32_t j = (ia == ib ? i + 1 : 0); j < b.count; ++j) {
                        const std::uint32_t x = order_[a.left + i];
                        const std::uint32_t y = order_[b.left + j];
                        if (boxesOverlap(tris_[x], tris_[y]))
                            f(std::min(x, y), std::max(x, y));
                    }
                }
            } else if (ia == ib) {
                stack.emplace_back(a.left, a.left);
                stack.emplace_back(a.right, a.right);
                stack.emplace_back(a.left, a.right);
            } else if (a.count == 0 && (b.count > 0 || volume(a) >= volume(b))) {
                stack.emplace_back(a.left, ib);
                stack.emplace_back(a.right, ib);
            } else {
                stack.emplace_back(ia, b.left);
                stack.emplace_back(ia, b.right);
            }
        }
    }

private:
    static double safeInv(double v) {
        return std::abs(v) < 1e-12 ? std::copysign(1e12, v) : 1.0 / v;
    }
    static double volume(const Node& n) {
        return (n.hi[0] - n.lo[0]) * (n.hi[1] - n.lo[1]) * (n.hi[2] - n.lo[2]);
    }
    static bool boxHit(const Node& n, const Vec& o, const Vec& inv, double tMax) {
        double t0 = 0, t1 = tMax;
        for (int k = 0; k < 3; ++k) {
            double a = (n.lo[k] - o[k]) * inv[k];
            double b = (n.hi[k] - o[k]) * inv[k];
            if (a > b)
                std::swap(a, b);
            t0 = std::max(t0, a);
            t1 = std::min(t1, b);
            if (t0 > t1)
                return false;
        }
        return true;
    }
    template <class A, class B> static bool boxesOverlap(const A& a, const B& b) {
        for (int k = 0; k < 3; ++k)
            if (a.hi[k] < b.lo[k] || b.hi[k] < a.lo[k])
                return false;
        return true;
    }
    static bool rayTri(const Tri& t, const Vec& o, const Vec& d, double& tOut) {
        const Vec e1 = sub(t.p[1], t.p[0]);
        const Vec e2 = sub(t.p[2], t.p[0]);
        const Vec pv = cross(d, e2);
        const double det = dot(e1, pv);
        if (std::abs(det) < 1e-14)
            return false;
        const double inv = 1.0 / det;
        const Vec tv = sub(o, t.p[0]);
        const double u = dot(tv, pv) * inv;
        if (u < 0 || u > 1)
            return false;
        const Vec qv = cross(tv, e1);
        const double v = dot(d, qv) * inv;
        if (v < 0 || u + v > 1)
            return false;
        tOut = dot(e2, qv) * inv;
        return true;
    }

    std::uint32_t build(std::uint32_t first, std::uint32_t count) {
        const auto self = static_cast<std::uint32_t>(nodes_.size());
        nodes_.emplace_back();
        Vec lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
        Vec clo = lo, chi = hi;
        for (std::uint32_t i = first; i < first + count; ++i) {
            const Tri& t = tris_[order_[i]];
            for (int k = 0; k < 3; ++k) {
                lo[k] = std::min(lo[k], t.lo[k]);
                hi[k] = std::max(hi[k], t.hi[k]);
                clo[k] = std::min(clo[k], t.centroid[k]);
                chi[k] = std::max(chi[k], t.centroid[k]);
            }
        }
        nodes_[self].lo = lo;
        nodes_[self].hi = hi;
        int axis = 0;
        for (int k = 1; k < 3; ++k)
            if (chi[k] - clo[k] > chi[axis] - clo[axis])
                axis = k;
        if (count <= 4 || chi[axis] - clo[axis] < 1e-12) {
            nodes_[self].left = first;
            nodes_[self].count = count;
            return self;
        }
        // Binned surface-area heuristic on the longest axis of the centroids.
        constexpr int kBins = 16;
        struct Bin {
            Vec lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
            std::uint32_t n = 0;
        };
        std::array<Bin, kBins> bins{};
        const double ext = chi[axis] - clo[axis];
        auto binOf = [&](const Tri& t) {
            return std::min(kBins - 1,
                            static_cast<int>((t.centroid[axis] - clo[axis]) / ext * kBins));
        };
        for (std::uint32_t i = first; i < first + count; ++i) {
            const Tri& t = tris_[order_[i]];
            Bin& b = bins[binOf(t)];
            ++b.n;
            for (int k = 0; k < 3; ++k) {
                b.lo[k] = std::min(b.lo[k], t.lo[k]);
                b.hi[k] = std::max(b.hi[k], t.hi[k]);
            }
        }
        auto areaOf = [](const Vec& l, const Vec& h) {
            const double x = h[0] - l[0], y = h[1] - l[1], z = h[2] - l[2];
            return 2 * (x * y + y * z + z * x);
        };
        std::array<double, kBins> leftCost{};
        {
            Vec l{1e300, 1e300, 1e300}, h{-1e300, -1e300, -1e300};
            std::uint32_t n = 0;
            for (int i = 0; i < kBins - 1; ++i) {
                if (bins[i].n > 0) {
                    for (int k = 0; k < 3; ++k) {
                        l[k] = std::min(l[k], bins[i].lo[k]);
                        h[k] = std::max(h[k], bins[i].hi[k]);
                    }
                    n += bins[i].n;
                }
                leftCost[i] = n > 0 ? areaOf(l, h) * n : 0;
            }
        }
        int bestSplit = -1;
        double bestCost = 1e300;
        {
            Vec l{1e300, 1e300, 1e300}, h{-1e300, -1e300, -1e300};
            std::uint32_t n = 0;
            for (int i = kBins - 1; i >= 1; --i) {
                if (bins[i].n > 0) {
                    for (int k = 0; k < 3; ++k) {
                        l[k] = std::min(l[k], bins[i].lo[k]);
                        h[k] = std::max(h[k], bins[i].hi[k]);
                    }
                    n += bins[i].n;
                }
                const double c = leftCost[i - 1] + (n > 0 ? areaOf(l, h) * n : 0);
                if (c < bestCost && n > 0 && n < count) {
                    bestCost = c;
                    bestSplit = i;
                }
            }
        }
        std::uint32_t mid = first;
        if (bestSplit > 0) {
            auto it = std::partition(order_.begin() + first, order_.begin() + first + count,
                                     [&](std::uint32_t t) { return binOf(tris_[t]) < bestSplit; });
            mid = static_cast<std::uint32_t>(it - order_.begin());
        }
        if (mid == first || mid == first + count)
            mid = first + count / 2; // fallback: halve
        const std::uint32_t l = build(first, mid - first);
        const std::uint32_t r = build(mid, first + count - mid);
        nodes_[self].left = l;
        nodes_[self].right = r;
        nodes_[self].count = 0;
        return self;
    }

    const std::vector<Tri>& tris_;
    std::vector<std::uint32_t> order_;
    std::vector<Node> nodes_;
};

// A triangle edge (a -> b) pierces triangle t strictly inside?
bool segmentPierces(const Vec& a, const Vec& b, const Tri& t) {
    if (t.area <= 0)
        return false;
    const Vec d = sub(b, a);
    const double len = length(d);
    if (len < 1e-12)
        return false;
    const double da = dot(sub(a, t.p[0]), t.n);
    const double db = dot(sub(b, t.p[0]), t.n);
    constexpr double eps = 1e-6;
    if ((da > -eps && db > -eps) || (da < eps && db < eps))
        return false; // same side or on plane
    const double s = da / (da - db);
    const Vec x{a[0] + d[0] * s, a[1] + d[1] * s, a[2] + d[2] * s};
    // Inside test with a margin so that touching edges and corners do not count.
    for (int i = 0; i < 3; ++i) {
        const Vec e = sub(t.p[(i + 1) % 3], t.p[i]);
        const Vec c = cross(e, sub(x, t.p[i]));
        if (dot(c, t.n) <= 1e-9 * length(e))
            return false;
    }
    return true;
}

bool trianglesCross(const Tri& a, const Tri& b) {
    for (int i = 0; i < 3; ++i)
        if (segmentPierces(a.p[i], a.p[(i + 1) % 3], b))
            return true;
    for (int i = 0; i < 3; ++i)
        if (segmentPierces(b.p[i], b.p[(i + 1) % 3], a))
            return true;
    return false;
}

struct Dsu {
    std::vector<std::uint32_t> parent;
    explicit Dsu(std::size_t n) : parent(n) { std::iota(parent.begin(), parent.end(), 0U); }
    std::uint32_t find(std::uint32_t x) {
        while (parent[x] != x)
            x = parent[x] = parent[parent[x]];
        return x;
    }
    void join(std::uint32_t a, std::uint32_t b) { parent[find(a)] = find(b); }
};

geo::Point3f toPoint(const Vec& v) {
    return {static_cast<float>(v[0]), static_cast<float>(v[1]), static_cast<float>(v[2])};
}

void addMarked(Finding& f, std::uint32_t t) {
    if (f.triangles.size() < kMaxMarked)
        f.triangles.push_back(t);
}

// Runs fn(i) for i in [0, n) on several threads; stops early when cancelled.
template <class Fn> void parallelFor(std::size_t n, const core::CancelToken& cancel, Fn&& fn) {
    std::atomic<std::size_t> next{0};
    auto work = [&] {
        constexpr std::size_t chunk = 256;
        for (;;) {
            if (cancel.stop_requested())
                return;
            const std::size_t first = next.fetch_add(chunk);
            if (first >= n)
                return;
            const std::size_t last = std::min(n, first + chunk);
            for (std::size_t i = first; i < last; ++i)
                fn(i);
        }
    };
    const unsigned hw = std::max(1U, std::thread::hardware_concurrency());
    const unsigned threads = n < 2048 ? 1U : std::min(hw, 16U);
    std::vector<std::thread> pool;
    for (unsigned i = 1; i < threads; ++i) {
        try {
            pool.emplace_back(work);
        } catch (...) {
            break; // no more threads available: the others carry on
        }
    }
    work();
    for (auto& t : pool)
        t.join();
}

} // namespace

WallClass wallClass(double thickness, const PrintLimits& limits) {
    if (thickness < 0) {
        return WallClass::none;
    }
    const double safe = std::max(limits.minWall, limits.nozzle);
    if (thickness < safe - kWallSlack) {
        return thickness <= limits.nozzle + kWallSlack ? WallClass::tooThin : WallClass::thin;
    }
    return thickness < 2.0 * safe ? WallClass::good : WallClass::thick;
}

std::optional<PrintReport> checkPrintability(const geo::TriangleMesh& mesh,
                                             const PrintLimits& limits,
                                             const core::CancelToken& cancel) {
    PrintReport report;
    const std::size_t triCount = mesh.triangleCount();
    report.wallThickness.assign(triCount, -1.0F);
    report.overhangClass.assign(triCount, OverhangClass::none);
    if (triCount == 0)
        return report;

    // Triangles, bounding box of the model.
    std::vector<Tri> tris(triCount);
    Vec mlo{1e300, 1e300, 1e300}, mhi{-1e300, -1e300, -1e300};
    for (std::size_t i = 0; i < triCount; ++i) {
        Tri& t = tris[i];
        for (int k = 0; k < 3; ++k)
            t.p[k] = vec(mesh.positions[mesh.indices[i * 3 + k]]);
        const Vec c = cross(sub(t.p[1], t.p[0]), sub(t.p[2], t.p[0]));
        const double len = length(c);
        t.area = len / 2;
        if (len > 1e-18)
            t.n = {c[0] / len, c[1] / len, c[2] / len};
        for (int a = 0; a < 3; ++a) {
            t.lo[a] = std::min({t.p[0][a], t.p[1][a], t.p[2][a]});
            t.hi[a] = std::max({t.p[0][a], t.p[1][a], t.p[2][a]});
            t.centroid[a] = (t.p[0][a] + t.p[1][a] + t.p[2][a]) / 3;
            mlo[a] = std::min(mlo[a], t.lo[a]);
            mhi[a] = std::max(mhi[a], t.hi[a]);
        }
    }
    if (cancel.stop_requested())
        return std::nullopt;

    // Weld vertices by position, then count edges.
    std::vector<std::uint32_t> weld(mesh.positions.size());
    {
        struct Key {
            std::int64_t x, y, z;
            bool operator==(const Key& o) const { return x == o.x && y == o.y && z == o.z; }
        };
        struct KeyHash {
            std::size_t operator()(const Key& k) const {
                return static_cast<std::size_t>(k.x * 73856093 ^ k.y * 19349663 ^ k.z * 83492791);
            }
        };
        // Cells of 2 * weldMm; a point near a cell border also looks into the next cell, so
        // that two points a hair apart always meet whichever side of the border they fall on.
        const double weldMm = std::max(limits.weldMm, 1e-6);
        const double cell = 2 * weldMm;
        std::unordered_map<Key, std::uint32_t, KeyHash> ids;
        ids.reserve(mesh.positions.size());
        std::vector<Vec> reps;
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
            const Vec p = vec(mesh.positions[i]);
            std::array<std::int64_t, 3> c{};
            std::array<int, 3> side{};
            for (int k = 0; k < 3; ++k) {
                const double q = p[k] / cell;
                c[k] = static_cast<std::int64_t>(std::floor(q));
                const double f = q - static_cast<double>(c[k]);
                side[k] =
                    f < 0.5 ? (f * cell < weldMm ? -1 : 0) : ((1 - f) * cell < weldMm ? 1 : 0);
            }
            bool found = false;
            for (int dx = 0; dx <= (side[0] != 0) && !found; ++dx)
                for (int dy = 0; dy <= (side[1] != 0) && !found; ++dy)
                    for (int dz = 0; dz <= (side[2] != 0) && !found; ++dz) {
                        const Key k{c[0] + dx * side[0], c[1] + dy * side[1], c[2] + dz * side[2]};
                        const auto it = ids.find(k);
                        if (it != ids.end() && length(sub(reps[it->second], p)) <= weldMm) {
                            weld[i] = it->second;
                            found = true;
                        }
                    }
            if (!found) {
                weld[i] = static_cast<std::uint32_t>(reps.size());
                reps.push_back(p);
                ids.emplace(Key{c[0], c[1], c[2]}, weld[i]);
            }
        }
    }
    auto corner = [&](std::size_t tri, int k) { return weld[mesh.indices[tri * 3 + k]]; };

    struct EdgeUse {
        std::uint32_t total = 0;
        std::uint32_t forward = 0; // uses in the a->b direction (a < b)
        std::uint32_t backward = 0;
        std::uint32_t tri = 0;
    };
    std::unordered_map<std::uint64_t, EdgeUse> edges;
    edges.reserve(triCount * 2);
    Dsu comp(mesh.positions.size()
                 ? static_cast<std::size_t>(*std::max_element(weld.begin(), weld.end())) + 1
                 : 0);
    for (std::size_t i = 0; i < triCount; ++i) {
        // A triangle that collapsed to a line or a point (the pole of a sphere, the tip of a
        // cone) has no say in the edges: its edges are doubled by design.
        const bool collapsed = corner(i, 0) == corner(i, 1) || corner(i, 1) == corner(i, 2) ||
                               corner(i, 0) == corner(i, 2);
        for (int k = 0; k < 3; ++k) {
            const std::uint32_t a = corner(i, k);
            const std::uint32_t b = corner(i, (k + 1) % 3);
            comp.join(a, b);
            if (a == b || collapsed)
                continue;
            const bool fwd = a < b;
            const std::uint64_t key =
                (static_cast<std::uint64_t>(std::min(a, b)) << 32) | std::max(a, b);
            EdgeUse& e = edges[key];
            ++e.total;
            (fwd ? e.forward : e.backward)++;
            e.tri = static_cast<std::uint32_t>(i);
        }
    }
    if (cancel.stop_requested())
        return std::nullopt;

    // 1. Closed? Manifold?
    {
        Finding open{FindingCode::openMesh, Severity::error, {}, 0, 0, 0, {}};
        Finding bad{FindingCode::nonManifold, Severity::error, {}, 0, 0, 0, {}};
        for (const auto& [key, e] : edges) {
            const bool isBad = e.total > 2 || (e.total == 2 && (e.forward != 1 || e.backward != 1));
            if (e.total == 1) {
                if (open.count == 0)
                    open.where = toPoint(tris[e.tri].centroid);
                ++open.count;
                addMarked(open, e.tri);
            } else if (isBad) {
                if (bad.count == 0)
                    bad.where = toPoint(tris[e.tri].centroid);
                ++bad.count;
                addMarked(bad, e.tri);
            }
        }
        open.value = static_cast<double>(open.count);
        bad.value = static_cast<double>(bad.count);
        if (open.count > 0)
            report.findings.push_back(std::move(open));
        if (bad.count > 0)
            report.findings.push_back(std::move(bad));
    }
    const bool watertight = report.findings.empty();

    const Bvh bvh(tris);

    const bool full = !limits.placementOnly;

    // 2. Self-intersection (skip pairs that share a corner: they touch by design).
    if (full) {
        Finding hit{FindingCode::selfIntersect, Severity::error, {}, 0, 0, 0, {}};
        bvh.pairs(
            [&](std::uint32_t a, std::uint32_t b) {
                for (int i = 0; i < 3; ++i)
                    for (int j = 0; j < 3; ++j)
                        if (corner(a, i) == corner(b, j))
                            return;
                if (!trianglesCross(tris[a], tris[b]))
                    return;
                if (hit.count == 0)
                    hit.where = toPoint(tris[a].centroid);
                ++hit.count;
                addMarked(hit, a);
                addMarked(hit, b);
            },
            cancel);
        if (cancel.stop_requested())
            return std::nullopt;
        hit.value = static_cast<double>(hit.count);
        if (hit.count > 0)
            report.findings.push_back(std::move(hit));
    }

    // 3. Overhang: angle between the normal and straight down.
    if (full) {
        const double limitCos =
            std::cos((90.0 - limits.overhangDegrees) * std::numbers::pi / 180.0);
        double area = 0, bridgeArea = 0;
        Finding over{
            FindingCode::overhang, Severity::warning, {}, 0, limits.overhangDegrees, 0, {}};
        Finding bridge{FindingCode::bridge, Severity::note, {}, 0, 0, 0, {}};
        double worstOver = 0, worstBridge = 0;
        for (std::size_t i = 0; i < triCount; ++i) {
            const Tri& t = tris[i];
            if (t.area <= 0)
                continue;
            const double down = -t.n[2];
            if (down <= 1e-9)
                continue;
            if (t.hi[2] < kBedEps) {
                report.overhangClass[i] = OverhangClass::bedContact;
            } else if (down > 0.9998) {
                report.overhangClass[i] = OverhangClass::bridge;
                bridgeArea += t.area;
                ++bridge.count;
                addMarked(bridge, static_cast<std::uint32_t>(i));
                if (t.area > worstBridge) {
                    worstBridge = t.area;
                    bridge.where = toPoint(t.centroid);
                }
            } else if (down > limitCos) {
                report.overhangClass[i] = OverhangClass::overhang;
                area += t.area;
                ++over.count;
                addMarked(over, static_cast<std::uint32_t>(i));
                if (t.area > worstOver) {
                    worstOver = t.area;
                    over.where = toPoint(t.centroid);
                }
            }
        }
        over.value = area;
        bridge.value = bridgeArea;
        if (area > 1.0)
            report.findings.push_back(std::move(over));
        if (bridgeArea > 1.0)
            report.findings.push_back(std::move(bridge));
    }

    // 4. Wall thickness: a ray into the material from each triangle's centre. Only for
    // closed meshes (on an open mesh "inside" is undefined).
    if (watertight && full) {
        parallelFor(triCount, cancel, [&](std::size_t i) {
            const Tri& t = tris[i];
            if (t.area <= 0 || report.overhangClass[i] == OverhangClass::bedContact)
                return;
            const Vec d{-t.n[0], -t.n[1], -t.n[2]};
            double th = 0;
            const long h = bvh.nearest(t.centroid, d, 1e-4, 1e9, static_cast<std::uint32_t>(i), th);
            if (h < 0)
                return;
            if (dot(tris[h].n, t.n) < -0.85)
                report.wallThickness[i] = static_cast<float>(th);
        });
        if (cancel.stop_requested())
            return std::nullopt;

        // Group thin triangles that touch each other; judge each group.
        std::vector<std::uint32_t> thin;
        for (std::size_t i = 0; i < triCount; ++i) {
            const WallClass wall = wallClass(report.wallThickness[i], limits);
            if (wall == WallClass::tooThin || wall == WallClass::thin)
                thin.push_back(static_cast<std::uint32_t>(i));
        }
        Dsu groups(comp.parent.size());
        for (auto i : thin)
            for (int k = 0; k < 3; ++k)
                groups.join(corner(i, k), corner(i, (k + 1) % 3));
        struct Group {
            Vec lo{1e300, 1e300, 1e300}, hi{-1e300, -1e300, -1e300};
            double minW = 1e300;
            std::uint32_t worst = 0;
            std::size_t n = 0;
            std::vector<std::uint32_t> tris;
        };
        std::map<std::uint32_t, Group> byRoot;
        for (auto i : thin) {
            Group& g = byRoot[groups.find(corner(i, 0))];
            ++g.n;
            for (int a = 0; a < 3; ++a) {
                g.lo[a] = std::min(g.lo[a], tris[i].lo[a]);
                g.hi[a] = std::max(g.hi[a], tris[i].hi[a]);
            }
            if (report.wallThickness[i] < g.minW) {
                g.minW = report.wallThickness[i];
                g.worst = i;
            }
            if (g.tris.size() < kMaxMarked)
                g.tris.push_back(i);
        }
        Finding wall{FindingCode::thinWall, Severity::warning, {}, 1e300, limits.minWall, 0, {}};
        Finding spike{FindingCode::thinSpike, Severity::error, {}, 1e300, limits.nozzle, 0, {}};
        Finding small{
            FindingCode::tooSmallDetail, Severity::warning, {}, 1e300, limits.nozzle, 0, {}};
        for (auto& [root, g] : byRoot) {
            std::array<double, 3> ext{g.hi[0] - g.lo[0], g.hi[1] - g.lo[1], g.hi[2] - g.lo[2]};
            std::sort(ext.begin(), ext.end(), std::greater<>());
            Finding* target = &wall;
            if (g.minW < limits.nozzle - 1e-4) { // 1e-4: the numbers of the mesh are floats
                if (ext[0] <= 2.0)
                    target = &small;
                else if (ext[1] <= 2.0 * limits.nozzle)
                    target = &spike;
            }
            if (target == &wall && wallClass(g.minW, limits) == WallClass::tooThin)
                wall.severity = Severity::error;
            target->count += g.n;
            for (auto t : g.tris)
                addMarked(*target, t);
            if (g.minW < target->value) {
                target->value = g.minW;
                target->where = toPoint(tris[g.worst].centroid);
            }
        }
        for (Finding* f : {&wall, &spike, &small})
            if (f->count > 0)
                report.findings.push_back(std::move(*f));
    }

    // 5. Floating bodies: no point within 0.05 mm of the bed and nothing underneath.
    {
        std::map<std::uint32_t, std::pair<double, std::uint32_t>> lowest; // root -> (z, triangle)
        for (std::size_t i = 0; i < triCount; ++i) {
            auto& l = lowest.try_emplace(comp.find(corner(i, 0)), std::make_pair(1e300, 0U))
                          .first->second;
            if (tris[i].lo[2] < l.first)
                l = {tris[i].lo[2], static_cast<std::uint32_t>(i)};
        }
        for (const auto& [root, l] : lowest) {
            if (l.first <= kBedEps)
                continue;
            // Something underneath within reach? Then it rests on another body. The lowest
            // triangles are sampled on a small grid: a lintel rests on its posts, not on the
            // spot under its middle.
            const Tri& t = tris[l.second];
            bool rests = false;
            std::size_t sampled = 0;
            for (std::size_t i = 0; i < triCount && !rests && sampled < 64; ++i) {
                if (tris[i].lo[2] > l.first + kBedEps || comp.find(corner(i, 0)) != root)
                    continue;
                ++sampled;
                constexpr int n = 8;
                for (int a = 0; a <= n && !rests; ++a) {
                    for (int b = 0; a + b <= n && !rests; ++b) {
                        const double u = static_cast<double>(a) / n, v = static_cast<double>(b) / n;
                        const double w = 1.0 - u - v;
                        const Vec o{tris[i].p[0][0] * w + tris[i].p[1][0] * u + tris[i].p[2][0] * v,
                                    tris[i].p[0][1] * w + tris[i].p[1][1] * u + tris[i].p[2][1] * v,
                                    tris[i].p[0][2] * w + tris[i].p[1][2] * u +
                                        tris[i].p[2][2] * v + 1e-3};
                        double th = 0;
                        const long h = bvh.nearest(o, {0, 0, -1}, 1e-5, kBedEps + 2e-3,
                                                   static_cast<std::uint32_t>(i), th);
                        rests = h >= 0 && comp.find(corner(static_cast<std::size_t>(h), 0)) != root;
                    }
                }
            }
            if (rests)
                continue;
            Finding f{FindingCode::floating,
                      Severity::error,
                      toPoint(t.centroid),
                      l.first,
                      0,
                      1,
                      {l.second}};
            report.findings.push_back(std::move(f));
        }
    }

    // 5b. Places that begin in mid-air. Going up through the heights, every lowest point of the
    // surface begins a piece of its own, and an edge joins two pieces at its upper end; the one
    // that began higher ends there. What stood alone for more than a layer was printed in the air.
    // A flat underside, the roof of a hole or a round pin that sticks out sideways begins at
    // something that is there already, so nothing stands alone.
    {
        const std::size_t points = comp.parent.size();
        std::vector<double> height(points, 1e300);
        std::vector<std::uint8_t> lowest(points, 1); // no neighbour is lower
        for (std::size_t i = 0; i < triCount; ++i) {
            for (int k = 0; k < 3; ++k)
                height[corner(i, k)] = std::min(height[corner(i, k)], tris[i].p[k][2]);
        }
        std::vector<double> bodyLow(points, 1e300); // by the root of the body
        std::vector<double> facing(points, 0.0);    // which way the surface looks there, up or down
        for (std::size_t i = 0; i < triCount; ++i) {
            for (int k = 0; k < 3; ++k) {
                const std::uint32_t a = corner(i, k);
                const std::uint32_t b = corner(i, (k + 1) % 3);
                if (height[a] < height[b])
                    lowest[b] = 0;
                else if (height[b] < height[a])
                    lowest[a] = 0;
                const Vec u = sub(tris[i].p[(k + 1) % 3], tris[i].p[k]);
                const Vec v = sub(tris[i].p[(k + 2) % 3], tris[i].p[k]);
                const double both = length(u) * length(v);
                if (both > 1e-18)
                    facing[a] += tris[i].n[2] * std::acos(std::clamp(dot(u, v) / both, -1.0, 1.0));
                double& low = bodyLow[comp.find(a)];
                low = std::min(low, height[a]);
            }
        }
        const auto begins = [&](std::uint32_t point) { // in the air, with material above it
            return height[point] > kBedEps && facing[point] < 0.0 &&
                   height[point] > bodyLow[comp.find(point)] + kBedEps;
        };
        bool any = false;
        for (std::uint32_t p = 0; p < points && !any; ++p)
            any = lowest[p] != 0 && height[p] < 1e299 && begins(p);
        if (any) {
            std::vector<std::pair<std::uint32_t, std::uint32_t>> joins;
            joins.reserve(edges.size());
            for (const auto& entry : edges)
                joins.emplace_back(static_cast<std::uint32_t>(entry.first >> 32),
                                   static_cast<std::uint32_t>(entry.first & 0xffffffffU));
            const auto top = [&](const auto& e) {
                return std::max(height[e.first], height[e.second]);
            };
            std::sort(joins.begin(), joins.end(), [&](const auto& a, const auto& b) {
                const double x = top(a), y = top(b);
                return x != y ? x < y : a < b;
            });
            if (cancel.stop_requested())
                return std::nullopt;
            Dsu pieces(points);
            std::vector<std::uint32_t> first(points); // of each piece: its lowest point
            for (std::uint32_t p = 0; p < points; ++p)
                first[p] = p;
            std::map<std::uint32_t, double> starts; // lowest point -> how far it grows alone
            for (const auto& e : joins) {
                const std::uint32_t a = pieces.find(e.first), b = pieces.find(e.second);
                if (a == b)
                    continue;
                const std::uint32_t low =
                    height[first[a]] <= height[first[b]] ? first[a] : first[b];
                const std::uint32_t high = low == first[a] ? first[b] : first[a];
                const double alone = top(e) - height[high];
                if (alone > kStartHeight && begins(high))
                    starts.emplace(high, alone);
                pieces.join(a, b);
                first[pieces.find(a)] = low;
            }
            // Something right below it, or another body it reaches into, holds it.
            std::map<std::uint32_t, std::vector<std::uint32_t>> around;
            for (std::size_t i = 0; i < triCount && !starts.empty(); ++i) {
                for (int k = 0; k < 3; ++k) {
                    const auto start = starts.find(corner(i, k));
                    if (start != starts.end())
                        around[start->first].push_back(static_cast<std::uint32_t>(i));
                }
            }
            Finding air{FindingCode::startsInAir, Severity::warning, {}, 0, 0, 0, {}};
            double longest = 0;
            for (const auto& [point, alone] : starts) {
                bool held = false;
                Vec where{0, 0, 0};
                const auto& near = around[point];
                for (const std::uint32_t i : near) {
                    for (int k = 0; k < 3; ++k) {
                        if (corner(i, k) == point)
                            where = tris[i].p[k];
                    }
                    Vec from = tris[i].centroid;
                    for (int a = 0; a < 3; ++a) // close to the point, not across a big triangle
                        from[a] = where[a] + (from[a] - where[a]) * 0.05;
                    from[2] = height[point] - 1e-3;
                    double th = 0;
                    const long h = bvh.nearest(from, {0, 0, -1}, 0.0, 1e9, i, th);
                    held = held || (h >= 0 && (th <= kBedEps || tris[h].n[2] < 0));
                }
                if (held)
                    continue;
                ++air.count;
                for (const std::uint32_t i : near)
                    addMarked(air, i);
                if (alone > longest) {
                    longest = alone;
                    air.value = height[point];
                    air.where = toPoint(where);
                }
            }
            if (air.count > 0)
                report.findings.push_back(std::move(air));
        }
    }

    // 6. Fits on the bed? Below it?
    {
        const double sx = mhi[0] - mlo[0], sy = mhi[1] - mlo[1], sz = mhi[2] - mlo[2];
        const bool tooBig =
            sx > limits.bedX + 1e-6 || sy > limits.bedY + 1e-6 || sz > limits.bedZ + 1e-6;
        if (tooBig) {
            Finding f{
                FindingCode::tooLargeForBed,
                Severity::error,
                toPoint({(mlo[0] + mhi[0]) / 2, (mlo[1] + mhi[1]) / 2, (mlo[2] + mhi[2]) / 2}),
                std::max({sx - limits.bedX, sy - limits.bedY, sz - limits.bedZ}),
                0,
                0,
                {}};
            report.findings.push_back(std::move(f));
        }
        if (mlo[2] < -kBedEps) {
            Finding f{FindingCode::belowBed,
                      Severity::warning,
                      toPoint({mlo[0], mlo[1], mlo[2]}),
                      -mlo[2],
                      0,
                      0,
                      {}};
            report.findings.push_back(std::move(f));
        }
    }

    for (const auto& f : report.findings) {
        if (f.severity == Severity::error)
            report.traffic = Traffic::red;
        else if (f.severity == Severity::warning && report.traffic == Traffic::green)
            report.traffic = Traffic::yellow;
    }
    return report;
}

} // namespace fission::analysis
