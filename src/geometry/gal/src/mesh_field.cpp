// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The distance field of a mesh. The distance comes from the nearest triangle, found in the tree of
// boxes. The sign comes from the generalized winding number: how much of the view around a place is
// filled by the surface (Jacobson et al. 2013); groups of triangles far away count as one (Barill
// et al. 2018, first order).

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/field.h"

#include "triangle_tree.h"

namespace fission::geo {

namespace {

constexpr double kFar = std::numeric_limits<double>::infinity();
constexpr double kApart = 2.0; // a group counts as one from this many of its radii away

Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
Point3d plus(const Point3d& a, const Point3d& b, double t) {
    return {a.x + b.x * t, a.y + b.y * t, a.z + b.z * t};
}
Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
double square(const Point3d& a) {
    return dot(a, a);
}

using Corners = std::array<Point3d, 3>;

double squareToSide(const Point3d& p, const Point3d& a, const Point3d& b) {
    const Point3d side = minus(b, a);
    const double length = square(side);
    const double t = length > 0.0 ? std::clamp(dot(minus(p, a), side) / length, 0.0, 1.0) : 0.0;
    return square(minus(p, plus(a, side, t)));
}

// Squared distance from p to a triangle; also right for one without an area.
double squareToTriangle(const Point3d& p, const Corners& c) {
    const Point3d n = cross(minus(c[1], c[0]), minus(c[2], c[0]));
    const double area = square(n);
    if (area > 0.0) {
        bool above = true;
        for (std::size_t k = 0; k < 3 && above; ++k) {
            above = dot(n, cross(minus(c[(k + 1) % 3], c[k]), minus(p, c[k]))) >= 0.0;
        }
        if (above) {
            const double height = dot(n, minus(p, c[0]));
            return height * height / area;
        }
    }
    return std::min(
        {squareToSide(p, c[0], c[1]), squareToSide(p, c[1], c[2]), squareToSide(p, c[2], c[0])});
}

// The share of the view from p that the triangle fills, times 4 pi (van Oosterom and Strackee).
double viewAngle(const Point3d& p, const Corners& corners) {
    const Point3d a = minus(corners[0], p);
    const Point3d b = minus(corners[1], p);
    const Point3d c = minus(corners[2], p);
    const double la = std::sqrt(square(a));
    const double lb = std::sqrt(square(b));
    const double lc = std::sqrt(square(c));
    const double up = dot(a, cross(b, c));
    const double down = la * lb * lc + dot(a, b) * lc + dot(b, c) * la + dot(c, a) * lb;
    return up == 0.0 && down == 0.0 ? 0.0 : 2.0 * std::atan2(up, down);
}

double squareToBox(const Point3d& p, const Box& box) {
    const double v[3] = {p.x, p.y, p.z};
    double sum = 0.0;
    for (int i = 0; i < 3; ++i) {
        const double gap = std::max({box.low[i] - v[i], v[i] - box.high[i], 0.0});
        sum += gap * gap;
    }
    return sum;
}

// A group of triangles seen from far away.
struct Group {
    Point3d normal; // sum of the normals, each as long as the area
    Point3d centre;
    double reach = 0.0; // squared distance from which it counts as one
};

class MeshField final : public Field {
public:
    explicit MeshField(const TriangleSoup& soup) : tree_(soup) {
        corners_.resize(tree_.size());
        for (std::size_t place = 0; place < tree_.size(); ++place) {
            const std::size_t t = tree_.triangle(place);
            for (std::size_t k = 0; k < 3; ++k) {
                corners_[place][k] = soup.positions[soup.indices[3 * t + k]];
            }
        }
        // Children stand behind their parents, so going backwards meets them first.
        const auto& nodes = tree_.nodes();
        groups_.resize(nodes.size());
        std::vector<double> areas(nodes.size());
        for (std::size_t at = nodes.size(); at-- > 0;) {
            const TreeNode& node = nodes[at];
            Group& group = groups_[at];
            Point3d sum;
            const auto add = [&](const Point3d& normal, const Point3d& centre, double area) {
                group.normal = plus(group.normal, normal, 1.0);
                sum = plus(sum, centre, area);
                areas[at] += area;
            };
            if (node.right != 0) {
                for (const std::size_t child : {at + 1, static_cast<std::size_t>(node.right)}) {
                    add(groups_[child].normal, groups_[child].centre, areas[child]);
                }
            } else {
                for (std::size_t i = node.first; i < node.last; ++i) {
                    const Corners& c = corners_[i];
                    const Point3d n = cross(minus(c[1], c[0]), minus(c[2], c[0]));
                    const Point3d normal{n.x / 2.0, n.y / 2.0, n.z / 2.0};
                    add(normal,
                        plus(plus(c[0], minus(c[1], c[0]), 1.0 / 3.0), minus(c[2], c[0]),
                             1.0 / 3.0),
                        std::sqrt(square(normal)));
                }
            }
            const Box& box = node.box;
            group.centre = areas[at] > 0.0
                               ? Point3d{sum.x / areas[at], sum.y / areas[at], sum.z / areas[at]}
                               : Point3d{box.low[0], box.low[1], box.low[2]};
            const double v[3] = {group.centre.x, group.centre.y, group.centre.z};
            double radius = 0.0;
            for (int i = 0; i < 3; ++i) {
                const double far = std::max(v[i] - box.low[i], box.high[i] - v[i]);
                radius += far * far;
            }
            group.reach = kApart * kApart * radius;
        }
        steady_ = closed(soup);
    }

    std::unique_ptr<FieldProbe> probe() const override { return std::make_unique<Probe>(*this); }
    Bounds bounds() const override {
        const Box& box = tree_.nodes().front().box;
        return {{box.low[0], box.low[1], box.low[2]}, {box.high[0], box.high[1], box.high[2]}};
    }
    bool steady() const override { return steady_; }

private:
    // Every side of a triangle is met by one that runs the other way.
    static bool closed(const TriangleSoup& soup) {
        // Points at the same place count as one.
        std::vector<std::uint32_t> order(soup.positions.size());
        std::iota(order.begin(), order.end(), 0U);
        const auto key = [&](std::uint32_t i) {
            const Point3d& p = soup.positions[i];
            return std::array<double, 3>{p.x, p.y, p.z};
        };
        std::ranges::sort(order, {}, key);
        std::vector<std::uint32_t> point(order.size());
        for (std::size_t i = 0; i < order.size(); ++i) {
            point[order[i]] =
                i > 0 && key(order[i]) == key(order[i - 1]) ? point[order[i - 1]] : order[i];
        }
        std::vector<std::pair<std::uint64_t, int>> sides;
        sides.reserve(soup.indices.size());
        for (std::size_t i = 0; i < soup.indices.size(); ++i) {
            const std::uint64_t a = point[soup.indices[i]];
            const std::uint64_t b = point[soup.indices[i % 3 == 2 ? i - 2 : i + 1]];
            if (a != b) {
                sides.emplace_back(std::min(a, b) << 32U | std::max(a, b), a < b ? 1 : -1);
            }
        }
        std::ranges::sort(sides);
        for (std::size_t i = 0; i < sides.size();) {
            int balance = 0;
            const std::uint64_t side = sides[i].first;
            for (; i < sides.size() && sides[i].first == side; ++i) {
                balance += sides[i].second;
            }
            if (balance != 0) {
                return false;
            }
        }
        return true;
    }

    // The nearest triangle, when it is closer than `best` (squared); its place, or the one given.
    std::uint32_t nearest(const Point3d& p, double& best, std::uint32_t found) const {
        const auto& nodes = tree_.nodes();
        struct Waiting {
            std::uint32_t node;
            double square;
        };
        std::array<Waiting, 64> waiting{};
        std::size_t count = 0;
        waiting[count++] = {0, squareToBox(p, nodes.front().box)};
        while (count > 0) {
            const Waiting next = waiting[--count];
            if (next.square >= best) {
                continue;
            }
            const TreeNode& node = nodes[next.node];
            if (node.right == 0) {
                for (std::uint32_t i = node.first; i < node.last; ++i) {
                    const double d = squareToTriangle(p, corners_[i]);
                    if (d < best) {
                        best = d;
                        found = i;
                    }
                }
                continue;
            }
            Waiting left{next.node + 1, squareToBox(p, nodes[next.node + 1].box)};
            Waiting right{node.right, squareToBox(p, nodes[node.right].box)};
            if (left.square < right.square) {
                std::swap(left, right);
            }
            waiting[count++] = left; // the closer one last, so that it is looked at first
            waiting[count++] = right;
        }
        return found;
    }

    bool inside(const Point3d& p) const {
        const auto& nodes = tree_.nodes();
        std::array<std::uint32_t, 64> waiting{};
        std::size_t count = 0;
        waiting[count++] = 0;
        double sum = 0.0;
        while (count > 0) {
            const std::uint32_t at = waiting[--count];
            const TreeNode& node = nodes[at];
            const Group& group = groups_[at];
            const Point3d way = minus(group.centre, p);
            const double far = square(way);
            if (far > group.reach) {
                sum += dot(group.normal, way) / (far * std::sqrt(far));
            } else if (node.right == 0) {
                for (std::uint32_t i = node.first; i < node.last; ++i) {
                    sum += viewAngle(p, corners_[i]);
                }
            } else {
                waiting[count++] = node.right;
                waiting[count++] = at + 1;
            }
        }
        return sum > 2.0 * std::numbers::pi; // more than half of the view
    }

    class Probe final : public FieldProbe {
    public:
        explicit Probe(const MeshField& field) : field_(field) {}

        double at(const Point3d& p) override {
            // The triangle that was nearest last time is a good first guess.
            double best = known_ ? squareToTriangle(p, field_.corners_[triangle_]) : kFar;
            triangle_ = field_.nearest(p, best, triangle_);
            const double distance = std::sqrt(best);
            // No surface between the last place and this one: the same side.
            const double gone = known_ ? std::sqrt(square(minus(p, last_))) : kFar;
            if (!(field_.steady_ && gone < 0.999 * std::max(distance, distance_))) {
                inside_ = field_.inside(p);
            }
            known_ = true;
            last_ = p;
            distance_ = distance;
            return inside_ ? -distance : distance;
        }
        void forget() override { known_ = false; }

    private:
        const MeshField& field_;
        bool known_ = false;
        bool inside_ = false;
        std::uint32_t triangle_ = 0;
        Point3d last_;
        double distance_ = 0.0;
    };

    TriangleTree tree_;
    std::vector<Corners> corners_; // in the order of the tree
    std::vector<Group> groups_;    // one for each node
    bool steady_ = false;
};

} // namespace

FieldPtr meshField(TriangleSoup soup) {
    if (soup.indices.empty() || soup.indices.size() % 3 != 0) {
        throw GeometryError(GeometryErrorCode::invalidInput, "field: no triangles");
    }
    if (std::ranges::any_of(soup.indices,
                            [&](std::uint32_t i) { return i >= soup.positions.size(); }) ||
        std::ranges::any_of(soup.positions, [](const Point3d& p) {
            return !std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z);
        })) {
        throw GeometryError(GeometryErrorCode::invalidInput, "field: the mesh is not usable");
    }
    return std::make_shared<const MeshField>(soup);
}

} // namespace fission::geo
