// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/low_poly.h"

#include <queue>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <limits>
#include <numeric>
#include <utility>
#include <vector>

namespace fission::geo {

namespace {

constexpr double kFlat = 0.9999995; // cosine of about 0.06 degrees: the same plane

Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
double lengthOf(const Point3d& a) {
    return std::hypot(a.x, a.y, a.z);
}

// The sum of squared distances to planes, as a function of the point.
struct Quadric {
    double a[10] = {}; // xx xy xz xw yy yz yw zz zw ww

    void add(const Quadric& other) {
        for (int i = 0; i < 10; ++i) {
            a[i] += other.a[i];
        }
    }
    static Quadric plane(const Point3d& n, double d, double weight) {
        return {{weight * n.x * n.x, weight * n.x * n.y, weight * n.x * n.z, weight * n.x * d,
                 weight * n.y * n.y, weight * n.y * n.z, weight * n.y * d, weight * n.z * n.z,
                 weight * n.z * d, weight * d * d}};
    }
    double at(const Point3d& p) const {
        return a[0] * p.x * p.x + 2 * a[1] * p.x * p.y + 2 * a[2] * p.x * p.z + 2 * a[3] * p.x +
               a[4] * p.y * p.y + 2 * a[5] * p.y * p.z + 2 * a[6] * p.y + a[7] * p.z * p.z +
               2 * a[8] * p.z + a[9];
    }
    // The point with the least error, when there is exactly one.
    bool best(Point3d& out) const {
        const double c0 = a[4] * a[7] - a[5] * a[5];
        const double c1 = a[2] * a[5] - a[1] * a[7];
        const double c2 = a[1] * a[5] - a[2] * a[4];
        const double det = a[0] * c0 + a[1] * c1 + a[2] * c2;
        const double size = (a[0] + a[4] + a[7]) / 3.0;
        if (!(std::abs(det) > 1e-4 * size * size * size)) {
            return false;
        }
        const double bx = -a[3];
        const double by = -a[6];
        const double bz = -a[8];
        out.x = (bx * c0 + by * c1 + bz * c2) / det;
        out.y =
            (bx * c1 + by * (a[0] * a[7] - a[2] * a[2]) + bz * (a[1] * a[2] - a[0] * a[5])) / det;
        out.z =
            (bx * c2 + by * (a[1] * a[2] - a[0] * a[5]) + bz * (a[0] * a[4] - a[1] * a[1])) / det;
        return true;
    }
};

struct Collapse {
    double cost = 0.0;
    std::uint32_t keep = 0;
    std::uint32_t drop = 0;
    std::uint32_t age = 0; // sum of the ages of both points when it was worked out
    Point3d to;

    bool operator<(const Collapse& other) const { // the cheapest on top, always in the same order
        if (cost != other.cost) {
            return cost > other.cost;
        }
        return keep != other.keep ? keep > other.keep : drop > other.drop;
    }
};

class Simplifier {
public:
    explicit Simplifier(const TriangleSoup& soup)
        : points_(soup.positions), corners_(soup.indices.size() / 3), around_(points_.size()),
          quadrics_(points_.size()), age_(points_.size(), 0), alive_(corners_.size(), true),
          left_(corners_.size()) {
        Point3d low = points_.empty() ? Point3d{} : points_.front();
        Point3d high = low;
        for (const Point3d& p : points_) {
            low = {std::min(low.x, p.x), std::min(low.y, p.y), std::min(low.z, p.z)};
            high = {std::max(high.x, p.x), std::max(high.y, p.y), std::max(high.z, p.z)};
        }
        // Seen from the middle of the body the numbers stay small and exact.
        middle_ = {0.5 * (low.x + high.x), 0.5 * (low.y + high.y), 0.5 * (low.z + high.z)};
        for (Point3d& p : points_) {
            p = minus(p, middle_);
        }
        for (std::uint32_t t = 0; t < corners_.size(); ++t) {
            for (std::size_t k = 0; k < 3; ++k) {
                corners_[t][k] = soup.indices[3 * static_cast<std::size_t>(t) + k];
                around_[corners_[t][k]].push_back(t);
            }
            const Point3d n = normal(t);
            const double twice = lengthOf(n);
            if (twice > 0.0) {
                const Point3d unit{n.x / twice, n.y / twice, n.z / twice};
                const Quadric plane =
                    Quadric::plane(unit, -dot(unit, points_[corners_[t][0]]), twice / 6.0);
                for (const std::uint32_t corner : corners_[t]) {
                    quadrics_[corner].add(plane);
                }
            }
        }
        for (std::uint32_t t = 0; t < corners_.size(); ++t) {
            for (std::size_t k = 0; k < 3; ++k) {
                const std::uint32_t a = corners_[t][k];
                const std::uint32_t b = corners_[t][(k + 1) % 3];
                if (a < b) {
                    offer(a, b);
                }
            }
        }
    }

    std::size_t triangles() const { return left_; }

    // One edge less. False when no edge can go without breaking the surface. `gentle`: no triangle
    // may turn over.
    bool step(bool gentle) {
        std::vector<Collapse> refused;
        bool done = false;
        while (!queue_.empty()) {
            const Collapse next = queue_.top();
            queue_.pop();
            if (around_[next.keep].empty() || around_[next.drop].empty() ||
                age_[next.keep] + age_[next.drop] != next.age) {
                continue; // out of date
            }
            if (!closedAfter(next) || (gentle && turnsOver(next))) {
                refused.push_back(next);
                continue;
            }
            carryOut(next);
            done = true;
            break;
        }
        // They may work once something around them has changed.
        if (!done || refused.size() < 64) {
            for (const Collapse& one : refused) {
                queue_.push(one);
            }
        } else {
            waiting_.insert(waiting_.end(), refused.begin(), refused.end());
        }
        if (!done && !waiting_.empty()) {
            for (const Collapse& one : waiting_) {
                queue_.push(one);
            }
            waiting_.clear();
            return step(gentle);
        }
        return done;
    }

    TriangleSoup soup() const {
        TriangleSoup out;
        std::vector<std::uint32_t> number(points_.size(),
                                          std::numeric_limits<std::uint32_t>::max());
        for (std::size_t t = 0; t < corners_.size(); ++t) {
            if (!alive_[t]) {
                continue;
            }
            for (const std::uint32_t corner : corners_[t]) {
                if (number[corner] == std::numeric_limits<std::uint32_t>::max()) {
                    number[corner] = static_cast<std::uint32_t>(out.positions.size());
                    const Point3d& p = points_[corner];
                    out.positions.push_back({p.x + middle_.x, p.y + middle_.y, p.z + middle_.z});
                }
                out.indices.push_back(number[corner]);
            }
        }
        return out;
    }

private:
    Point3d normal(std::uint32_t t) const {
        const auto& c = corners_[t];
        return cross(minus(points_[c[1]], points_[c[0]]), minus(points_[c[2]], points_[c[0]]));
    }

    void offer(std::uint32_t a, std::uint32_t b) {
        Quadric both = quadrics_[a];
        both.add(quadrics_[b]);
        const Point3d& p = points_[a];
        const Point3d& q = points_[b];
        const double length = lengthOf(minus(p, q));
        const Point3d half{0.5 * (p.x + q.x), 0.5 * (p.y + q.y), 0.5 * (p.z + q.z)};
        Collapse made;
        made.keep = a;
        made.drop = b;
        made.age = age_[a] + age_[b];
        Point3d best;
        if (both.best(best) && lengthOf(minus(best, half)) <= 2.0 * length) {
            made.to = best;
        } else {
            made.to = half;
            for (const Point3d& end : {p, q}) {
                if (both.at(end) < both.at(made.to)) {
                    made.to = end;
                }
            }
        }
        // A little for the length: among equally good edges of a flat face the short one goes.
        made.cost = std::max(both.at(made.to), 0.0) + 1e-9 * length * length * length * length;
        queue_.push(made);
    }

    std::vector<std::uint32_t> neighbours(std::uint32_t point) const {
        std::vector<std::uint32_t> all;
        for (const std::uint32_t t : around_[point]) {
            for (const std::uint32_t corner : corners_[t]) {
                if (corner != point) {
                    all.push_back(corner);
                }
            }
        }
        std::sort(all.begin(), all.end());
        all.erase(std::unique(all.begin(), all.end()), all.end());
        return all;
    }

    // The surface stays closed when the two points have exactly two neighbours in common (the tips
    // of the two triangles at the edge), and something is left of it.
    bool closedAfter(const Collapse& next) const {
        const std::vector<std::uint32_t> a = neighbours(next.keep);
        const std::vector<std::uint32_t> b = neighbours(next.drop);
        std::vector<std::uint32_t> common;
        std::set_intersection(a.begin(), a.end(), b.begin(), b.end(), std::back_inserter(common));
        return common.size() == 2 && a.size() + b.size() > 6; // more than a tetrahedron
    }

    bool turnsOver(const Collapse& next) const {
        for (const std::uint32_t point : {next.keep, next.drop}) {
            const std::uint32_t other = point == next.keep ? next.drop : next.keep;
            for (const std::uint32_t t : around_[point]) {
                const auto& c = corners_[t];
                if (c[0] == other || c[1] == other || c[2] == other) {
                    continue; // goes away
                }
                Point3d now[3];
                for (std::size_t k = 0; k < 3; ++k) {
                    now[k] = c[k] == point ? next.to : points_[c[k]];
                }
                const Point3d old = normal(t);
                const Point3d made = cross(minus(now[1], now[0]), minus(now[2], now[0]));
                const double sizes = lengthOf(old) * lengthOf(made);
                if (!(dot(old, made) > 0.1 * sizes) && lengthOf(old) > 1e-9) {
                    return true;
                }
            }
        }
        return false;
    }

    void carryOut(const Collapse& next) {
        points_[next.keep] = next.to;
        quadrics_[next.keep].add(quadrics_[next.drop]);
        std::vector<std::uint32_t> stay;
        for (const std::uint32_t t : around_[next.keep]) {
            const auto& c = corners_[t];
            if (c[0] == next.drop || c[1] == next.drop || c[2] == next.drop) {
                alive_[t] = false;
                --left_;
                for (const std::uint32_t corner : c) {
                    if (corner != next.keep && corner != next.drop) {
                        std::erase(around_[corner], t);
                    }
                }
            } else {
                stay.push_back(t);
            }
        }
        for (const std::uint32_t t : around_[next.drop]) {
            if (alive_[t]) {
                std::replace(corners_[t].begin(), corners_[t].end(), next.drop, next.keep);
                stay.push_back(t);
            }
        }
        around_[next.keep] = std::move(stay);
        around_[next.drop].clear();
        // Every offer at the kept point is out of date now.
        age_[next.keep] += age_[next.drop] + 1;
        for (const std::uint32_t point : neighbours(next.keep)) {
            offer(std::min(point, next.keep), std::max(point, next.keep));
        }
    }

    std::vector<Point3d> points_;
    std::vector<std::array<std::uint32_t, 3>> corners_;
    std::vector<std::vector<std::uint32_t>> around_;
    std::vector<Quadric> quadrics_;
    std::vector<std::uint32_t> age_;
    std::vector<bool> alive_;
    std::size_t left_ = 0;
    Point3d middle_;
    std::priority_queue<Collapse> queue_;
    std::vector<Collapse> waiting_;
};

} // namespace

std::size_t flatPieces(const TriangleSoup& soup) {
    const std::size_t count = soup.indices.size() / 3;
    std::vector<Point3d> normals(count);
    std::vector<std::pair<std::uint64_t, std::uint32_t>> halves;
    halves.reserve(count * 3);
    for (std::uint32_t t = 0; t < count; ++t) {
        const std::uint32_t* c = &soup.indices[3 * static_cast<std::size_t>(t)];
        const Point3d n = cross(minus(soup.positions[c[1]], soup.positions[c[0]]),
                                minus(soup.positions[c[2]], soup.positions[c[0]]));
        const double length = lengthOf(n);
        normals[t] = length > 0.0 ? Point3d{n.x / length, n.y / length, n.z / length} : Point3d{};
        for (int k = 0; k < 3; ++k) {
            const std::uint32_t a = c[k];
            const std::uint32_t b = c[(k + 1) % 3];
            halves.emplace_back(
                (static_cast<std::uint64_t>(std::min(a, b)) << 32U) | std::max(a, b), t);
        }
    }
    std::sort(halves.begin(), halves.end());
    std::vector<std::uint32_t> group(count);
    std::iota(group.begin(), group.end(), 0U);
    const auto root = [&group](std::uint32_t t) {
        while (group[t] != t) {
            group[t] = group[group[t]];
            t = group[t];
        }
        return t;
    };
    std::size_t pieces = count;
    for (std::size_t i = 0; i + 1 < halves.size(); ++i) {
        const std::uint32_t s = halves[i].second;
        const std::uint32_t t = halves[i + 1].second;
        if (halves[i].first == halves[i + 1].first && dot(normals[s], normals[t]) > kFlat &&
            root(s) != root(t)) {
            group[root(s)] = root(t);
            --pieces;
        }
    }
    return pieces;
}

LowPolyMesh lowPolyMesh(const TriangleSoup& soup, std::size_t facets, const StopAsked& stop) {
    Simplifier simplifier(soup);
    std::size_t steps = 0;
    for (;;) {
        if (++steps % 256 == 0 && stop && stop()) {
            return {};
        }
        // A flat piece is at least one triangle, seldom more than a few: only then it is counted.
        const std::size_t left = simplifier.triangles();
        if (left <= facets) {
            break;
        }
        if (left <= 4 * facets + 16 && flatPieces(simplifier.soup()) <= facets) {
            break;
        }
        if (!simplifier.step(true) && !simplifier.step(false)) {
            break;
        }
    }
    LowPolyMesh result;
    result.soup = simplifier.soup();
    result.pieces = flatPieces(result.soup);
    return result;
}

} // namespace fission::geo
