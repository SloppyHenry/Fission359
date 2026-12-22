// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/geo/mesh_healing.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <tuple>
#include <utility>

#include "fission/geo/mesh_repair.h"
#include "fission/geo/solid.h"

namespace fission::geo {

namespace {

constexpr std::uint32_t kNone = 0xFFFFFFFFU;

using Triangle = std::array<std::uint32_t, 3>;

Point3d minus(const Point3d& a, const Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

Point3d cross(const Point3d& a, const Point3d& b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

double dot(const Point3d& a, const Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

double areaOf(const Point3d& a, const Point3d& b, const Point3d& c) {
    const Point3d n = cross(minus(b, a), minus(c, a));
    return std::hypot(n.x, n.y, n.z) / 2.0;
}

// One side of a triangle. `edge` is the same for both directions.
struct Side {
    std::uint64_t edge = 0;
    std::uint32_t triangle = 0;
    bool forward = false; // from the smaller point number to the larger one

    bool operator<(const Side& other) const {
        return std::tie(edge, triangle, forward) <
               std::tie(other.edge, other.triangle, other.forward);
    }
};

std::uint64_t edgeOf(std::uint32_t a, std::uint32_t b) {
    return (static_cast<std::uint64_t>(std::min(a, b)) << 32U) | std::max(a, b);
}

struct Component {
    std::vector<std::uint32_t> triangles;
    Bounds box;
    double volume = 0.0;
    double area = 0.0;
    bool dropped = false;
};

class Healer {
public:
    Healer(const TriangleSoup& soup, const std::function<bool()>& cancelled)
        : cancelled_(cancelled) {
        const TriangleSoup welded = weldedMesh(soup);
        points_ = welded.positions;
        take(welded.indices);
        out_.removed = (soup.indices.size() - welded.indices.size()) / 3;
    }

    MeshHealing run() {
        // Each step leaves everything as it is when there is nothing for it to do.
        joinNearPoints();
        if (!stop()) {
            removeDoubled();
        }
        if (!stop()) {
            turnAlike();
        }
        if (!stop()) {
            closeGaps();
        }
        if (!stop()) {
            measureComponents();
            dropFlatOnes();
            turnOutwards();
        }
        if (!stop()) {
            finish();
        }
        return std::move(out_);
    }

private:
    bool stop() const { return cancelled_ && cancelled_(); }

    void take(const std::vector<std::uint32_t>& indices) {
        triangles_.clear();
        triangles_.reserve(indices.size() / 3);
        for (std::size_t i = 0; i + 2 < indices.size(); i += 3) {
            triangles_.push_back({indices[i], indices[i + 1], indices[i + 2]});
        }
    }

    std::vector<Side> sortedSides() const {
        std::vector<Side> sides;
        sides.reserve(triangles_.size() * 3);
        for (std::size_t t = 0; t < triangles_.size(); ++t) {
            for (std::size_t i = 0; i < 3; ++i) {
                const std::uint32_t a = triangles_[t][i];
                const std::uint32_t b = triangles_[t][(i + 1) % 3];
                sides.push_back({edgeOf(a, b), static_cast<std::uint32_t>(t), a < b});
            }
        }
        std::sort(sides.begin(), sides.end());
        return sides;
    }

    // Calls `visit(first, last)` for the sides of every edge.
    template <typename Visit>
    static void eachEdge(const std::vector<Side>& sides, const Visit& visit) {
        for (std::size_t i = 0; i < sides.size();) {
            std::size_t j = i + 1;
            while (j < sides.size() && sides[j].edge == sides[i].edge) {
                ++j;
            }
            visit(i, j);
            i = j;
        }
    }

    // Only points at open sides, and only within a hundred-thousandth of the size: programs that
    // round differently on both sides of a seam leave such gaps.
    void joinNearPoints() {
        const std::vector<Side> sides = sortedSides();
        std::vector<std::uint32_t> open;
        eachEdge(sides, [&](std::size_t first, std::size_t last) {
            if (last - first == 1) {
                open.push_back(static_cast<std::uint32_t>(sides[first].edge >> 32U));
                open.push_back(static_cast<std::uint32_t>(sides[first].edge & 0xFFFFFFFFU));
            }
        });
        if (open.empty()) {
            return;
        }
        std::sort(open.begin(), open.end());
        open.erase(std::unique(open.begin(), open.end()), open.end());
        const Bounds box = boxOf(points_);
        const double near = box.diagonal() * 1e-5;
        if (near <= 0.0) {
            return;
        }
        // Along x, only the neighbours within reach have to be looked at.
        std::sort(open.begin(), open.end(), [this](std::uint32_t a, std::uint32_t b) {
            return std::tie(points_[a].x, a) < std::tie(points_[b].x, b);
        });
        std::vector<std::uint32_t> same(points_.size());
        std::iota(same.begin(), same.end(), 0U);
        std::size_t joined = 0;
        for (std::size_t i = 0; i < open.size(); ++i) {
            if (i % 1024 == 0 && stop()) {
                return;
            }
            if (same[open[i]] != open[i]) {
                continue;
            }
            const Point3d& p = points_[open[i]];
            for (std::size_t j = i + 1; j < open.size() && points_[open[j]].x - p.x <= near; ++j) {
                const Point3d d = minus(points_[open[j]], p);
                if (same[open[j]] == open[j] && dot(d, d) <= near * near) {
                    same[open[j]] = open[i];
                    ++joined;
                }
            }
        }
        if (joined == 0) {
            return;
        }
        std::vector<Triangle> kept;
        kept.reserve(triangles_.size());
        for (Triangle triangle : triangles_) {
            for (std::uint32_t& corner : triangle) {
                corner = same[corner];
            }
            if (triangle[0] != triangle[1] && triangle[1] != triangle[2] &&
                triangle[2] != triangle[0]) {
                kept.push_back(triangle);
            }
        }
        out_.joinedPoints = joined;
        triangles_ = std::move(kept);
    }

    // Triangles between the same three points. One stays when the triangles round it need it,
    // none when they close up without it.
    void removeDoubled() {
        std::vector<std::uint32_t> order(triangles_.size());
        std::iota(order.begin(), order.end(), 0U);
        std::vector<Triangle> corners = triangles_;
        for (Triangle& triangle : corners) {
            std::sort(triangle.begin(), triangle.end());
        }
        std::sort(order.begin(), order.end(), [&corners](std::uint32_t a, std::uint32_t b) {
            return std::tie(corners[a], a) < std::tie(corners[b], b);
        });
        std::vector<bool> gone(triangles_.size(), false);
        std::vector<Side> sides;
        std::size_t removed = 0;
        for (std::size_t i = 0; i < order.size();) {
            std::size_t j = i + 1;
            while (j < order.size() && corners[order[j]] == corners[order[i]]) {
                ++j;
            }
            const std::size_t copies = j - i;
            if (copies > 1) {
                if (sides.empty()) {
                    sides = sortedSides();
                }
                const Triangle& c = corners[order[i]];
                bool needed = false;
                for (const std::uint64_t edge :
                     {edgeOf(c[0], c[1]), edgeOf(c[1], c[2]), edgeOf(c[0], c[2])}) {
                    const auto [first, last] = std::equal_range(
                        sides.begin(), sides.end(), Side{edge, 0, false},
                        [](const Side& a, const Side& b) { return a.edge < b.edge; });
                    const auto uses = static_cast<std::size_t>(last - first);
                    needed = needed || (uses - copies) % 2 == 1;
                }
                for (std::size_t k = i + (needed ? 1 : 0); k < j; ++k) {
                    gone[order[k]] = true;
                    ++removed;
                }
            }
            i = j;
        }
        if (removed == 0) {
            return;
        }
        std::vector<Triangle> kept;
        kept.reserve(triangles_.size() - removed);
        for (std::size_t t = 0; t < triangles_.size(); ++t) {
            if (!gone[t]) {
                kept.push_back(triangles_[t]);
            }
        }
        triangles_ = std::move(kept);
        out_.removed += removed;
    }

    void turn(std::uint32_t triangle) {
        std::swap(triangles_[triangle][1], triangles_[triangle][2]);
        turned_[triangle] = !turned_[triangle];
    }

    // Neighbours run along their common edge in opposite directions. What disagrees with most of
    // its component is turned; whether the component as a whole faces outwards comes later.
    void turnAlike() {
        turned_.assign(triangles_.size(), false);
        componentOf_.assign(triangles_.size(), kNone);
        // The neighbour across each side, and whether it runs the same (wrong) way.
        struct Neighbour {
            std::uint32_t triangle = kNone;
            bool disagrees = false;
        };
        std::vector<std::array<Neighbour, 3>> neighbours(triangles_.size());
        const std::vector<Side> sides = sortedSides();
        const auto put = [&](const Side& at, const Side& other) {
            for (Neighbour& free : neighbours[at.triangle]) {
                if (free.triangle == kNone) {
                    free = {other.triangle, at.forward == other.forward};
                    return;
                }
            }
        };
        eachEdge(sides, [&](std::size_t first, std::size_t last) {
            if (last - first == 2) {
                put(sides[first], sides[first + 1]);
                put(sides[first + 1], sides[first]);
            }
        });
        std::vector<std::uint32_t> todo;
        for (std::uint32_t start = 0; start < triangles_.size(); ++start) {
            if (componentOf_[start] != kNone) {
                continue;
            }
            const auto id = static_cast<std::uint32_t>(components_.size());
            components_.emplace_back();
            std::vector<std::uint32_t>& members = components_.back().triangles;
            std::size_t turnedHere = 0;
            componentOf_[start] = id;
            todo.push_back(start);
            while (!todo.empty()) {
                const std::uint32_t t = todo.back();
                todo.pop_back();
                members.push_back(t);
                turnedHere += turned_[t] ? 1 : 0;
                for (const Neighbour& next : neighbours[t]) {
                    if (next.triangle != kNone && componentOf_[next.triangle] == kNone) {
                        componentOf_[next.triangle] = id;
                        // Only marked here; the corners are swapped below.
                        turned_[next.triangle] = turned_[t] != next.disagrees;
                        todo.push_back(next.triangle);
                    }
                }
            }
            const bool other = turnedHere * 2 > members.size();
            for (const std::uint32_t t : members) {
                const bool wanted = turned_[t] != other;
                turned_[t] = false;
                if (wanted) {
                    turn(t);
                }
            }
        }
    }

    void closeGaps() {
        const std::vector<Side> sides = sortedSides();
        // From where to where the filling has to run, per component: the open sides backwards.
        std::map<std::pair<std::uint32_t, std::uint32_t>, std::vector<std::uint32_t>> next;
        eachEdge(sides, [&](std::size_t first, std::size_t last) {
            if (last - first != 1) {
                return;
            }
            const auto low = static_cast<std::uint32_t>(sides[first].edge >> 32U);
            const auto high = static_cast<std::uint32_t>(sides[first].edge & 0xFFFFFFFFU);
            const std::uint32_t component = componentOf_[sides[first].triangle];
            const bool forward = sides[first].forward;
            next[{component, forward ? high : low}].push_back(forward ? low : high);
        });
        for (auto& [start, targets] : next) {
            while (!targets.empty()) {
                if (stop()) {
                    return;
                }
                // Walk until a point comes again; what lies between is one gap.
                std::vector<std::uint32_t> path{start.second};
                std::map<std::uint32_t, std::size_t> seen{{start.second, 0}};
                while (!path.empty()) {
                    const auto at = next.find({start.first, path.back()});
                    if (at == next.end() || at->second.empty()) {
                        if (path.size() > 1) {
                            ++out_.badEdges; // it does not lead back: a sheet stands on another
                                             // face
                        }
                        break;
                    }
                    const std::uint32_t to = at->second.back();
                    at->second.pop_back();
                    const auto before = seen.find(to);
                    if (before == seen.end()) {
                        seen.emplace(to, path.size());
                        path.push_back(to);
                        continue;
                    }
                    const std::size_t from = before->second;
                    fill({path.begin() + static_cast<std::ptrdiff_t>(from), path.end()},
                         start.first, sides);
                    for (std::size_t i = from + 1; i < path.size(); ++i) {
                        seen.erase(path[i]);
                    }
                    path.resize(from + 1);
                    if (from == 0) {
                        break;
                    }
                }
            }
        }
    }

    // Of all ways to fill the gap with triangles the one with the smallest area.
    void fill(const std::vector<std::uint32_t>& gap, std::uint32_t component,
              const std::vector<Side>& sides) {
        const std::size_t n = gap.size();
        if (n > kLargestGapToClose || n < 3) {
            ++out_.openGaps;
            return;
        }
        const double diagonal = boxOf(points_).diagonal();
        // A side that is there already would get two more triangles: only when nothing else works.
        const auto cost = [&](std::size_t a, std::size_t b) {
            if (b == a + 1 || (a == 0 && b == n - 1)) {
                return 0.0;
            }
            const bool taken = std::binary_search(
                sides.begin(), sides.end(), Side{edgeOf(gap[a], gap[b]), 0, false},
                [](const Side& x, const Side& y) { return x.edge < y.edge; });
            return taken ? diagonal * diagonal : 0.0;
        };
        std::vector<double> best(n * n, 0.0);
        std::vector<std::size_t> choice(n * n, 0);
        for (std::size_t width = 2; width < n; ++width) {
            for (std::size_t a = 0; a + width < n; ++a) {
                const std::size_t b = a + width;
                double least = std::numeric_limits<double>::infinity();
                for (std::size_t m = a + 1; m < b; ++m) {
                    const double sum = best[a * n + m] + best[m * n + b] +
                                       areaOf(points_[gap[a]], points_[gap[m]], points_[gap[b]]);
                    if (sum < least) {
                        least = sum;
                        choice[a * n + b] = m;
                    }
                }
                best[a * n + b] = least + cost(a, b);
            }
        }
        std::vector<std::pair<std::size_t, std::size_t>> todo{{0, n - 1}};
        while (!todo.empty()) {
            const auto [a, b] = todo.back();
            todo.pop_back();
            if (b < a + 2) {
                continue;
            }
            const std::size_t m = choice[a * n + b];
            components_[component].triangles.push_back(
                static_cast<std::uint32_t>(triangles_.size()));
            triangles_.push_back({gap[a], gap[m], gap[b]});
            componentOf_.push_back(component);
            turned_.push_back(false);
            todo.emplace_back(a, m);
            todo.emplace_back(m, b);
        }
        ++out_.closedGaps;
    }

    static void widen(Bounds& box, const Point3d& p) {
        box.min = {std::min(box.min.x, p.x), std::min(box.min.y, p.y), std::min(box.min.z, p.z)};
        box.max = {std::max(box.max.x, p.x), std::max(box.max.y, p.y), std::max(box.max.z, p.z)};
    }

    static Bounds boxOf(const std::vector<Point3d>& points) {
        Bounds box;
        if (!points.empty()) {
            box = {points.front(), points.front()};
        }
        for (const Point3d& p : points) {
            widen(box, p);
        }
        return box;
    }

    void measureComponents() {
        for (Component& component : components_) {
            const Point3d origin = points_[triangles_[component.triangles.front()][0]];
            component.box = {origin, origin};
            for (const std::uint32_t t : component.triangles) {
                const Point3d& a = points_[triangles_[t][0]];
                const Point3d& b = points_[triangles_[t][1]];
                const Point3d& c = points_[triangles_[t][2]];
                component.volume +=
                    dot(minus(a, origin), cross(minus(b, origin), minus(c, origin))) / 6.0;
                component.area += areaOf(a, b, c);
                widen(component.box, a);
                widen(component.box, b);
                widen(component.box, c);
            }
        }
    }

    // Sheets without thickness (what is left of doubled faces, or a face that lay loose).
    void dropFlatOnes() {
        double dropped = 0.0;
        double all = 0.0;
        std::size_t count = 0;
        for (Component& component : components_) {
            all += component.area;
            if (std::abs(component.volume) <= 1e-9 * std::pow(component.area, 1.5)) {
                component.dropped = true;
                dropped += component.area;
                out_.removed += component.triangles.size();
                ++count;
            }
        }
        // Mostly loose faces: that is no body with a flaw but a surface that was never closed.
        if (count > 0 && dropped * 2.0 > all) {
            out_.openGaps += count;
        }
    }

    // Whether a point of `inner` lies inside `outer`: how often a ray to the outside passes it.
    bool contains(const Component& outer, const Component& inner) const {
        const Bounds& o = outer.box;
        const Bounds& i = inner.box;
        if (i.min.x < o.min.x || i.min.y < o.min.y || i.min.z < o.min.z || i.max.x > o.max.x ||
            i.max.y > o.max.y || i.max.z > o.max.z) {
            return false;
        }
        const Point3d from = points_[triangles_[inner.triangles.front()][0]];
        const Point3d along{0.5257311, 0.2911731, 0.7992619}; // along no usual direction
        bool inside = false;
        for (const std::uint32_t t : outer.triangles) {
            const Point3d& a = points_[triangles_[t][0]];
            const Point3d ab = minus(points_[triangles_[t][1]], a);
            const Point3d ac = minus(points_[triangles_[t][2]], a);
            const Point3d h = cross(along, ac);
            const double det = dot(ab, h);
            if (det == 0.0) {
                continue;
            }
            const Point3d s = minus(from, a);
            const double u = dot(s, h) / det;
            const Point3d q = cross(s, ab);
            const double v = dot(along, q) / det;
            if (u >= 0.0 && v >= 0.0 && u + v < 1.0 && dot(ac, q) / det > 0.0) {
                inside = !inside;
            }
        }
        return inside;
    }

    // An outer skin faces outwards. A skin that faces inwards is a hollow when it lies in a body,
    // else it is the wrong way round, and then so is all that lies in it.
    void turnOutwards() {
        holder_.assign(components_.size(), kNone);
        const bool inwards =
            std::any_of(components_.begin(), components_.end(), [](const Component& component) {
                return !component.dropped && component.volume < 0.0;
            });
        if (!inwards) {
            return;
        }
        // Large ones first: whatever holds a component comes before it.
        std::vector<std::uint32_t> order;
        for (std::uint32_t i = 0; i < components_.size(); ++i) {
            if (!components_[i].dropped) {
                order.push_back(i);
            }
        }
        std::sort(order.begin(), order.end(), [this](std::uint32_t a, std::uint32_t b) {
            const double x = std::abs(components_[a].volume);
            const double y = std::abs(components_[b].volume);
            return x != y ? x > y : a < b;
        });
        std::vector<bool> flipped(components_.size(), false);
        for (std::size_t i = 0; i < order.size(); ++i) {
            if (stop()) {
                return;
            }
            Component& component = components_[order[i]];
            int layers = 0;
            std::uint32_t nearest = kNone;
            for (std::size_t j = 0; j < i; ++j) {
                if (contains(components_[order[j]], component)) {
                    layers += components_[order[j]].volume > 0.0 ? 1 : -1;
                    nearest = order[j];
                }
            }
            bool turnIt = nearest != kNone && flipped[nearest];
            const bool facesIn = (component.volume < 0.0) != turnIt;
            if (facesIn && layers <= 0) {
                turnIt = !turnIt;
            }
            if (turnIt) {
                flipped[order[i]] = true;
                component.volume = -component.volume;
                for (const std::uint32_t t : component.triangles) {
                    turn(t);
                }
            }
            if (component.volume < 0.0) {
                // The hollow belongs to the smallest solid skin round it.
                for (std::size_t j = i; j-- > 0;) {
                    if (components_[order[j]].volume > 0.0 &&
                        contains(components_[order[j]], component)) {
                        holder_[order[i]] = order[j];
                        break;
                    }
                }
            }
        }
    }

    void finish() {
        std::vector<std::uint32_t> pieceOfComponent(components_.size(), kNone);
        std::vector<Bounds> boxes;
        for (std::size_t i = 0; i < components_.size(); ++i) {
            if (!components_[i].dropped && holder_[i] == kNone) {
                pieceOfComponent[i] = static_cast<std::uint32_t>(boxes.size());
                boxes.push_back(components_[i].box);
            }
        }
        out_.pieces = boxes.size();
        std::vector<std::uint32_t> number(points_.size(), kNone);
        for (std::size_t t = 0; t < triangles_.size(); ++t) {
            const std::uint32_t component = componentOf_[t];
            if (components_[component].dropped) {
                continue;
            }
            out_.turned += turned_[t] ? 1 : 0;
            const std::uint32_t holder = holder_[component];
            out_.pieceOf.push_back(pieceOfComponent[holder != kNone ? holder : component]);
            for (const std::uint32_t corner : triangles_[t]) {
                if (number[corner] == kNone) {
                    number[corner] = static_cast<std::uint32_t>(out_.soup.positions.size());
                    out_.soup.positions.push_back(points_[corner]);
                }
                out_.soup.indices.push_back(number[corner]);
            }
        }
        out_.mayOverlap = anyOverlap(std::move(boxes));
        // The last word: every edge must be run along as often one way as the other.
        if (out_.openGaps == 0) {
            take(out_.soup.indices);
            const std::vector<Side> sides = sortedSides();
            eachEdge(sides, [&](std::size_t first, std::size_t last) {
                std::ptrdiff_t balance = 0;
                for (std::size_t i = first; i < last; ++i) {
                    balance += sides[i].forward ? 1 : -1;
                }
                out_.badEdges += balance != 0 ? 1 : 0;
            });
        }
    }

    static bool anyOverlap(std::vector<Bounds> boxes) {
        std::sort(boxes.begin(), boxes.end(),
                  [](const Bounds& a, const Bounds& b) { return a.min.x < b.min.x; });
        for (std::size_t i = 0; i < boxes.size(); ++i) {
            const Bounds& a = boxes[i];
            for (std::size_t j = i + 1; j < boxes.size() && boxes[j].min.x < a.max.x; ++j) {
                const Bounds& b = boxes[j];
                if (a.min.y < b.max.y && b.min.y < a.max.y && a.min.z < b.max.z &&
                    b.min.z < a.max.z) {
                    return true;
                }
            }
        }
        return false;
    }

    const std::function<bool()>& cancelled_;
    std::vector<Point3d> points_;
    std::vector<Triangle> triangles_;
    std::vector<bool> turned_; // differs from the file
    std::vector<std::uint32_t> componentOf_;
    std::vector<Component> components_;
    std::vector<std::uint32_t> holder_; // for a hollow: the component it is a hollow of
    MeshHealing out_;
};

} // namespace

MeshHealing healMesh(const TriangleSoup& soup, const std::function<bool()>& cancelled) {
    return Healer(soup, cancelled).run();
}

} // namespace fission::geo
