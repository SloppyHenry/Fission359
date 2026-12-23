// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/surface_ink.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <unordered_map>
#include <utility>

#include "fission/geo/deform.h"

#include "triangle_tree.h"

namespace fission::geo {

namespace {

constexpr double kSmooth = 0.7660444; // cosine of 40 degrees: a sharper edge ends the surface
constexpr double kOverlap = 0.1;      // mm the ink reaches past the surface on its other side
constexpr double kLeastFloor = 0.4;   // mm that stay behind an engraving
constexpr double kLeastHeight = 1e-5; // mm: a flatter triangle has no normal worth asking for
constexpr double kOnSide = 1e-7;      // mm: this near to a triangle counts as on it

Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point3d plus(const Point3d& a, const Point3d& b, double t) {
    return {a.x + t * b.x, a.y + t * b.y, a.z + t * b.z};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double lengthOf(const Point3d& a) {
    return std::hypot(a.x, a.y, a.z);
}
Point3d unit(const Point3d& a) {
    const double length = lengthOf(a);
    return length > 0.0 ? Point3d{a.x / length, a.y / length, a.z / length} : a;
}

double areaOf(const std::vector<Point2d>& loop) {
    double twice = 0.0;
    for (std::size_t i = 0; i < loop.size(); ++i) {
        const Point2d& a = loop[i];
        const Point2d& b = loop[(i + 1) % loop.size()];
        twice += a.x * b.y - b.x * a.y;
    }
    return 0.5 * twice;
}

// The point of a triangle nearest to `p`, as shares of its corners.
std::array<double, 3> nearestShares(const Point3d& p, const Point3d& a, const Point3d& b,
                                    const Point3d& c) {
    const Point3d ab = minus(b, a);
    const Point3d ac = minus(c, a);
    const Point3d ap = minus(p, a);
    const double d1 = dot(ab, ap);
    const double d2 = dot(ac, ap);
    if (d1 <= 0.0 && d2 <= 0.0) {
        return {1, 0, 0};
    }
    const Point3d bp = minus(p, b);
    const double d3 = dot(ab, bp);
    const double d4 = dot(ac, bp);
    if (d3 >= 0.0 && d4 <= d3) {
        return {0, 1, 0};
    }
    const double vc = d1 * d4 - d3 * d2;
    if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
        const double t = d1 / (d1 - d3);
        return {1 - t, t, 0};
    }
    const Point3d cp = minus(p, c);
    const double d5 = dot(ab, cp);
    const double d6 = dot(ac, cp);
    if (d6 >= 0.0 && d5 <= d6) {
        return {0, 0, 1};
    }
    const double vb = d5 * d2 - d1 * d6;
    if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
        const double t = d2 / (d2 - d6);
        return {1 - t, 0, t};
    }
    const double va = d3 * d6 - d5 * d4;
    if (va <= 0.0 && d4 >= d3 && d5 >= d6) {
        const double t = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return {0, 1 - t, t};
    }
    const double all = va + vb + vc;
    return {va / all, vb / all, vc / all};
}

} // namespace

struct InkSurface::Data {
    TriangleSoup soup;
    std::vector<std::uint8_t> on;
    std::vector<Point3d> facets;      // unit normals; 0 for a triangle without a height
    std::vector<std::uint32_t> first; // for every point: where its triangles begin in `around`
    std::vector<std::uint32_t> around;

    std::array<Point3d, 3> corners(std::size_t t) const {
        return {soup.positions[soup.indices[3 * t]], soup.positions[soup.indices[3 * t + 1]],
                soup.positions[soup.indices[3 * t + 2]]};
    }

    // The normal at corner `k` of a triangle: the mean of those around the point that lie nearly
    // the same way, each by its angle there.
    Point3d cornerNormal(std::size_t t, std::size_t k) const {
        const std::uint32_t point = soup.indices[3 * t + k];
        Point3d sum{};
        for (std::uint32_t i = first[point]; i < first[point + 1]; ++i) {
            const std::uint32_t other = around[i];
            const bool same = lengthOf(facets[t]) < 0.5 || dot(facets[t], facets[other]) >= kSmooth;
            if (on[other] == 0 || lengthOf(facets[other]) < 0.5 || !same) {
                continue;
            }
            const std::size_t at = soup.indices[3 * other] == point       ? 0
                                   : soup.indices[3 * other + 1] == point ? 1
                                                                          : 2;
            const auto c = corners(other);
            const Point3d a = minus(c[(at + 1) % 3], c[at]);
            const Point3d b = minus(c[(at + 2) % 3], c[at]);
            sum = plus(sum, facets[other], std::atan2(lengthOf(cross(a, b)), dot(a, b)));
        }
        return lengthOf(sum) > 1e-9 ? unit(sum) : facets[t];
    }

    SurfaceSpot spot(std::size_t t, const std::array<double, 3>& shares) const {
        const auto c = corners(t);
        SurfaceSpot out{{}, {}};
        for (std::size_t k = 0; k < 3; ++k) {
            out.at = plus(out.at, c[k], shares[k]);
            out.out = plus(out.out, cornerNormal(t, k), shares[k]);
        }
        out.out = unit(out.out);
        return out;
    }
};

InkSurface::InkSurface(TriangleSoup soup, std::vector<std::uint8_t> on)
    : data_(std::make_unique<Data>()) {
    Data& d = *data_;
    d.soup = std::move(soup);
    const std::size_t count = d.soup.indices.size() / 3;
    d.on = std::move(on);
    if (d.on.size() != count) {
        d.on.assign(count, 1);
    }
    d.facets.resize(count);
    d.first.assign(d.soup.positions.size() + 1, 0);
    for (std::size_t t = 0; t < count; ++t) {
        const auto c = d.corners(t);
        const Point3d sides[] = {minus(c[1], c[0]), minus(c[2], c[1]), minus(c[0], c[2])};
        const Point3d n = cross(sides[0], minus(c[2], c[0]));
        const double longest =
            std::max({lengthOf(sides[0]), lengthOf(sides[1]), lengthOf(sides[2])});
        if (lengthOf(n) > kLeastHeight * longest) {
            d.facets[t] = unit(n);
        }
        for (std::size_t k = 0; k < 3; ++k) {
            ++d.first[d.soup.indices[3 * t + k] + 1];
        }
    }
    for (std::size_t i = 1; i < d.first.size(); ++i) {
        d.first[i] += d.first[i - 1];
    }
    d.around.resize(3 * count);
    std::vector<std::uint32_t> next(d.first.begin(), d.first.end() - 1);
    for (std::size_t i = 0; i < 3 * count; ++i) {
        d.around[next[d.soup.indices[i]]++] = static_cast<std::uint32_t>(i / 3);
    }
}

InkSurface::~InkSurface() = default;
InkSurface::InkSurface(InkSurface&&) noexcept = default;
InkSurface& InkSurface::operator=(InkSurface&&) noexcept = default;

const TriangleSoup& InkSurface::soup() const {
    return data_->soup;
}

Bounds InkSurface::box(const std::array<Point3d, 3>& axes) const {
    constexpr double kFar = std::numeric_limits<double>::max();
    Bounds box{{kFar, kFar, kFar}, {-kFar, -kFar, -kFar}};
    for (std::size_t t = 0; t < data_->on.size(); ++t) {
        for (std::size_t k = 0; data_->on[t] != 0 && k < 3; ++k) {
            const Point3d& p = data_->soup.positions[data_->soup.indices[3 * t + k]];
            const Point3d q{dot(p, axes[0]), dot(p, axes[1]), dot(p, axes[2])};
            box.min = {std::min(box.min.x, q.x), std::min(box.min.y, q.y),
                       std::min(box.min.z, q.z)};
            box.max = {std::max(box.max.x, q.x), std::max(box.max.y, q.y),
                       std::max(box.max.z, q.z)};
        }
    }
    return box;
}

std::optional<SurfaceSpot> InkSurface::nearest(const Point3d& point) const {
    const Data& d = *data_;
    double best = std::numeric_limits<double>::max();
    std::size_t triangle = 0;
    std::array<double, 3> shares{};
    for (std::size_t t = 0; t < d.on.size(); ++t) {
        if (d.on[t] == 0 || lengthOf(d.facets[t]) < 0.5) {
            continue;
        }
        const auto c = d.corners(t);
        const std::array<double, 3> s = nearestShares(point, c[0], c[1], c[2]);
        const Point3d at{s[0] * c[0].x + s[1] * c[1].x + s[2] * c[2].x,
                         s[0] * c[0].y + s[1] * c[1].y + s[2] * c[2].y,
                         s[0] * c[0].z + s[1] * c[1].z + s[2] * c[2].z};
        const double away = lengthOf(minus(at, point));
        if (away < best) {
            best = away;
            triangle = t;
            shares = s;
        }
    }
    if (best == std::numeric_limits<double>::max()) {
        return std::nullopt;
    }
    return d.spot(triangle, shares);
}

std::optional<SurfaceSpot> InkSurface::along(const Point3d& point, const Point3d& way) const {
    const Data& d = *data_;
    double best = std::numeric_limits<double>::max();
    std::size_t triangle = 0;
    std::array<double, 3> shares{};
    for (std::size_t t = 0; t < d.on.size(); ++t) {
        const double towards = dot(d.facets[t], way);
        if (d.on[t] == 0 || !(towards > 0.05)) {
            continue;
        }
        const auto c = d.corners(t);
        const double distance = dot(minus(c[0], point), d.facets[t]) / towards;
        if (std::abs(distance) >= best) {
            continue;
        }
        const Point3d at = plus(point, way, distance);
        const std::array<double, 3> s = nearestShares(at, c[0], c[1], c[2]);
        const Point3d on{s[0] * c[0].x + s[1] * c[1].x + s[2] * c[2].x,
                         s[0] * c[0].y + s[1] * c[1].y + s[2] * c[2].y,
                         s[0] * c[0].z + s[1] * c[1].z + s[2] * c[2].z};
        if (lengthOf(minus(on, at)) < 1e-6) {
            best = std::abs(distance);
            triangle = t;
            shares = s;
        }
    }
    if (best == std::numeric_limits<double>::max()) {
        return std::nullopt;
    }
    return d.spot(triangle, shares);
}

namespace {

// The triangles of a patch in the plane, sorted into squares.
class FlatPatch final : public InkSurface::Patch {
public:
    struct Corner {
        Point2d at;
        double up = 0.0; // above the plane
        Point3d out;
    };
    using Triangle = std::array<Corner, 3>;

    FlatPatch(std::vector<Triangle> triangles, AreaLoops area, const SketchFrame& frame,
              const Point3d& out)
        : triangles_(std::move(triangles)), area_(std::move(area)), frame_(frame), out_(out) {
        if (triangles_.empty()) {
            return;
        }
        low_ = high_ = triangles_[0][0].at;
        for (const Triangle& t : triangles_) {
            for (const Corner& c : t) {
                low_ = {std::min(low_.x, c.at.x), std::min(low_.y, c.at.y)};
                high_ = {std::max(high_.x, c.at.x), std::max(high_.y, c.at.y)};
            }
        }
        across_ = std::clamp(static_cast<int>(std::sqrt(double(triangles_.size()))), 1, 1000);
        first_.assign(std::size_t(across_) * std::size_t(across_) + 1, 0);
        const auto each = [&](const auto& see) {
            for (std::uint32_t t = 0; t < triangles_.size(); ++t) {
                const Triangle& c = triangles_[t];
                const auto [x0, x1] = std::minmax({c[0].at.x, c[1].at.x, c[2].at.x});
                const auto [y0, y1] = std::minmax({c[0].at.y, c[1].at.y, c[2].at.y});
                for (int row = rowOf(y0 - kOnSide); row <= rowOf(y1 + kOnSide); ++row) {
                    for (int column = columnOf(x0 - kOnSide); column <= columnOf(x1 + kOnSide);
                         ++column) {
                        see(cellOf(column, row), t);
                    }
                }
            }
        };
        each([&](std::size_t cell, std::uint32_t) { ++first_[cell + 1]; });
        for (std::size_t i = 1; i < first_.size(); ++i) {
            first_[i] += first_[i - 1];
        }
        inside_.resize(first_.back());
        std::vector<std::size_t> next(first_.begin(), first_.end() - 1);
        each([&](std::size_t cell, std::uint32_t t) { inside_[next[cell]++] = t; });
    }

    const AreaLoops& area() const override { return area_; }

    std::optional<SurfaceSpot> at(Point2d p) const override {
        if (triangles_.empty() || p.x < low_.x - kOnSide || p.y < low_.y - kOnSide ||
            p.x > high_.x + kOnSide || p.y > high_.y + kOnSide) {
            return std::nullopt;
        }
        const std::size_t cell = cellOf(columnOf(p.x), rowOf(p.y));
        std::optional<SurfaceSpot> best;
        double highest = -std::numeric_limits<double>::max();
        for (std::size_t i = first_[cell]; i < first_[cell + 1]; ++i) {
            const Triangle& t = triangles_[inside_[i]];
            const auto twice = [](const Point2d& a, const Point2d& b, const Point2d& c) {
                return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
            };
            const double all = twice(t[0].at, t[1].at, t[2].at);
            if (!(all > 0.0)) {
                continue;
            }
            const std::array<double, 3> s{twice(t[1].at, t[2].at, p) / all,
                                          twice(t[2].at, t[0].at, p) / all,
                                          twice(t[0].at, t[1].at, p) / all};
            // Outside by less than a hair: rounding, or a gap between two triangles.
            bool on = true;
            for (std::size_t k = 0; k < 3; ++k) {
                const Point2d& a = t[(k + 1) % 3].at;
                const Point2d& b = t[(k + 2) % 3].at;
                on = on && s[k] * all >= -kOnSide * std::hypot(b.x - a.x, b.y - a.y);
            }
            const double up = s[0] * t[0].up + s[1] * t[1].up + s[2] * t[2].up;
            if (!on || up <= highest) {
                continue;
            }
            highest = up;
            SurfaceSpot spot;
            spot.at = plus(plus(plus(frame_.origin, frame_.u, p.x), frame_.v, p.y), out_, up);
            for (std::size_t k = 0; k < 3; ++k) {
                spot.out = plus(spot.out, t[k].out, s[k]);
            }
            spot.out = unit(spot.out);
            best = spot;
        }
        return best;
    }

private:
    int columnOf(double x) const { return placeOf(x, low_.x, high_.x); }
    int rowOf(double y) const { return placeOf(y, low_.y, high_.y); }
    int placeOf(double x, double low, double high) const {
        const double width = std::max(high - low, 1e-9);
        return std::clamp(static_cast<int>((x - low) / width * across_), 0, across_ - 1);
    }
    std::size_t cellOf(int column, int row) const {
        return std::size_t(row) * std::size_t(across_) + std::size_t(column);
    }

    std::vector<Triangle> triangles_;
    AreaLoops area_;
    SketchFrame frame_;
    Point3d out_;
    Point2d low_;
    Point2d high_;
    int across_ = 1;
    std::vector<std::size_t> first_;
    std::vector<std::uint32_t> inside_;
};

} // namespace

std::shared_ptr<const InkSurface::Patch> InkSurface::patch(const SketchFrame& frame) const {
    const Data& d = *data_;
    const Point3d out = unit(cross(frame.u, frame.v));
    const double least = std::cos(kSteepestInk * std::numbers::pi / 180.0);
    const auto takes = [&](std::size_t t) {
        return d.on[t] != 0 && (lengthOf(d.facets[t]) < 0.5 || dot(d.facets[t], out) >= least);
    };
    const auto smooth = [&](std::size_t a, std::size_t b) {
        return lengthOf(d.facets[a]) < 0.5 || lengthOf(d.facets[b]) < 0.5 ||
               dot(d.facets[a], d.facets[b]) >= kSmooth;
    };
    // The triangle under the origin.
    std::size_t start = d.on.size();
    double best = std::numeric_limits<double>::max();
    for (std::size_t t = 0; t < d.on.size(); ++t) {
        if (!takes(t) || lengthOf(d.facets[t]) < 0.5) {
            continue;
        }
        const auto c = d.corners(t);
        const std::array<double, 3> s = nearestShares(frame.origin, c[0], c[1], c[2]);
        const Point3d at{s[0] * c[0].x + s[1] * c[1].x + s[2] * c[2].x,
                         s[0] * c[0].y + s[1] * c[1].y + s[2] * c[2].y,
                         s[0] * c[0].z + s[1] * c[1].z + s[2] * c[2].z};
        const double away = lengthOf(minus(at, frame.origin));
        if (away < best) {
            best = away;
            start = t;
        }
    }
    if (start == d.on.size() || best > 0.05) {
        return std::make_shared<FlatPatch>(std::vector<FlatPatch::Triangle>{}, AreaLoops{}, frame,
                                           out);
    }

    std::vector<std::uint8_t> taken(d.on.size(), 0);
    std::vector<std::uint32_t> list{static_cast<std::uint32_t>(start)};
    taken[start] = 1;
    // Where the patch ends: from point to point, with the patch on the left.
    std::unordered_multimap<std::uint32_t, std::uint32_t> rim;
    for (std::size_t i = 0; i < list.size(); ++i) {
        const std::uint32_t t = list[i];
        for (std::size_t k = 0; k < 3; ++k) {
            const std::uint32_t a = d.soup.indices[3 * std::size_t(t) + k];
            const std::uint32_t b = d.soup.indices[3 * std::size_t(t) + (k + 1) % 3];
            bool open = true;
            for (std::uint32_t n = d.first[a]; open && n < d.first[a + 1]; ++n) {
                const std::uint32_t other = d.around[n];
                for (std::size_t m = 0; m < 3; ++m) {
                    if (d.soup.indices[3 * std::size_t(other) + m] == b &&
                        d.soup.indices[3 * std::size_t(other) + (m + 1) % 3] == a && takes(other) &&
                        smooth(t, other)) {
                        open = false;
                        if (taken[other] == 0) {
                            taken[other] = 1;
                            list.push_back(other);
                        }
                    }
                }
            }
            if (open) {
                rim.emplace(a, b);
            }
        }
    }

    const auto flat = [&](const Point3d& p) {
        const Point3d way = minus(p, frame.origin);
        return Point2d{dot(way, frame.u), dot(way, frame.v)};
    };
    std::vector<FlatPatch::Triangle> triangles;
    triangles.reserve(list.size());
    for (const std::uint32_t t : list) {
        if (lengthOf(d.facets[t]) < 0.5) {
            continue;
        }
        const auto c = d.corners(t);
        FlatPatch::Triangle made;
        for (std::size_t k = 0; k < 3; ++k) {
            made[k] = {flat(c[k]), dot(minus(c[k], frame.origin), out), d.cornerNormal(t, k)};
        }
        triangles.push_back(made);
    }
    AreaLoops area;
    while (!rim.empty()) {
        std::vector<Point2d> loop;
        const std::uint32_t begin = rim.begin()->first;
        std::uint32_t at = begin;
        for (auto side = rim.find(at); side != rim.end(); side = rim.find(at)) {
            loop.push_back(flat(d.soup.positions[at]));
            at = side->second;
            rim.erase(side);
            if (at == begin) {
                break;
            }
        }
        if (loop.size() >= 3) {
            area.push_back(std::move(loop));
        }
    }
    // The outside runs anticlockwise and is the largest.
    std::ranges::stable_sort(area,
                             [](const auto& a, const auto& b) { return areaOf(a) > areaOf(b); });
    return std::make_shared<FlatPatch>(std::move(triangles), std::move(area), frame, out);
}

InkResult inkOnSurface(const InkSurface& surface, const InkSurface::Patch& patch,
                       const TriangleSoup& slab, double height, const StopAsked& stop) {
    InkResult result;
    double low = std::numeric_limits<double>::max();
    double high = -low;
    for (const Point3d& p : slab.positions) {
        low = std::min(low, p.z);
        high = std::max(high, p.z);
    }
    if (slab.indices.empty() || !(high > low) || height == 0.0) {
        result.missed = true;
        return result;
    }
    const double middle = 0.5 * (low + high);
    const auto bent = [&](double by, bool& missed) {
        const double above = by > 0.0 ? by : kOverlap;
        const double below = by > 0.0 ? -kOverlap : by;
        RefineSpec spec;
        spec.map = [&patch, &missed](const Point3d& p) {
            const auto spot = patch.at({p.x, p.y});
            if (!spot) {
                missed = true;
                return p;
            }
            return plus(spot->at, spot->out, p.z);
        };
        spec.tolerance = 0.005;
        spec.coarsest = 2.0;
        TriangleSoup flat = slab;
        for (Point3d& p : flat.positions) {
            p.z = p.z > middle ? above : below;
        }
        return deformMesh(std::move(flat), spec, stop).soup;
    };

    TriangleSoup tool = bent(height, result.missed);
    if (stop && stop()) {
        result.stopped = true;
        return result;
    }
    if (result.missed || tool.indices.empty()) {
        result.missed = true;
        return result;
    }

    if (height < 0.0) { // how thick the material is behind the engraving
        const TriangleTree tree(surface.soup());
        const TriangleSoup& soup = surface.soup();
        double wall = std::numeric_limits<double>::max();
        TriangleSoup floor = slab;
        for (Point3d& p : floor.positions) {
            p.z = p.z > middle ? 1.0 : -1.0;
        }
        RefineSpec even; // places for the rays, about as far apart as the strokes are wide
        even.length = 0.5;
        floor = refineMesh(std::move(floor), even, stop).soup;
        for (const Point3d& p : floor.positions) {
            const auto spot = patch.at({p.x, p.y});
            if (!spot || p.z > 0.0) {
                continue;
            }
            const Point3d in{-spot->out.x, -spot->out.y, -spot->out.z};
            const Point3d from = plus(spot->at, in, 0.02);
            tree.along(
                from, in, [&] { return wall; },
                [&](std::uint32_t t) {
                    const Point3d& a = soup.positions[soup.indices[3 * std::size_t(t)]];
                    const Point3d ab =
                        minus(soup.positions[soup.indices[3 * std::size_t(t) + 1]], a);
                    const Point3d ac =
                        minus(soup.positions[soup.indices[3 * std::size_t(t) + 2]], a);
                    const Point3d h = cross(in, ac);
                    const double det = dot(ab, h);
                    if (!(det < 0.0)) { // only where the ray leaves the body
                        return;
                    }
                    const Point3d s = minus(from, a);
                    const double u = dot(s, h) / det;
                    const Point3d q = cross(s, ab);
                    const double v = dot(in, q) / det;
                    const double way = dot(ac, q) / det;
                    if (u >= -1e-9 && v >= -1e-9 && u + v <= 1.0 + 1e-9 && way > 0.0) {
                        wall = std::min(wall, way + 0.02);
                    }
                });
        }
        if (-height > wall - 1e-3) {
            result.largest = wall > 0.05 ? std::max(wall - kLeastFloor, wall / 2.0) : 0.0;
            return result;
        }
    }

    // In a hollow the tops of the letters come together, below a bulge their floors do.
    if (cutsItself(tool, nullptr, stop)) {
        double works = 0.0;
        double by = height;
        for (int i = 0; i < 8 && works == 0.0; ++i) {
            by *= 0.7;
            bool missed = false;
            const TriangleSoup smaller = bent(by, missed);
            works = !missed && !cutsItself(smaller, nullptr, stop) ? std::abs(by) : 0.0;
        }
        result.largest = works;
        return result;
    }
    result.tool = std::move(tool);
    return result;
}

} // namespace fission::geo
