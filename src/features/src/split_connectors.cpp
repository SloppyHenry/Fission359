// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/split_connectors.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/extrude.h"
#include "fission/geo/rotation.h"
#include "fission/geo/section.h"
#include "fission/geo/sketch_edge.h"
#include "fission/geo/sketch_intersections.h"

namespace fission::features {

namespace {

// A cylinder along `axis` from `from` to `to`, its middle line through (c1, c2) on the other two
// axes (in the order x, y, z).
geo::NamedSolid cylinderAlong(const geo::GeometryKernel& kernel, int axis, double radius,
                              double from, double to, double c1, double c2) {
    geo::NamedSolid tool = kernel.makeCylinder(radius, to - from, {0, 0, 0});
    if (axis == 0) {
        tool = kernel.rotate(tool, {0, 0, 0}, geo::Angles{0.0, 90.0, 0.0});
        return kernel.translate(tool, {from, c1, c2});
    }
    if (axis == 1) {
        tool = kernel.rotate(tool, {0, 0, 0}, geo::Angles{-90.0, 0.0, 0.0});
        return kernel.translate(tool, {c1, from, c2});
    }
    return kernel.translate(tool, {c1, c2, from});
}

// A peg with a trapezoid section across the cut: `size` wide on its far side, 60 % of that on
// the near side and `size` deep; `grow` makes it larger on every side (the hole). It reaches
// from `from` to `to` along `axis`, its middle at (c1, c2).
geo::NamedSolid dovetailAlong(const geo::GeometryKernel& kernel, int axis, double size, double grow,
                              double from, double to, double c1, double c2) {
    // Sketch coordinates (a, b) and the frame whose normal u x v points along the axis.
    geo::SketchFrame frame;
    double a = c1;
    double b = c2;
    if (axis == 0) {
        frame.origin = {from, 0, 0};
        frame.u = {0, 1, 0};
        frame.v = {0, 0, 1};
    } else if (axis == 1) {
        frame.origin = {0, from, 0};
        frame.u = {0, 0, 1};
        frame.v = {1, 0, 0};
        a = c2;
        b = c1;
    } else {
        frame.origin = {0, 0, from};
    }
    const double wide = size / 2.0 + grow;
    const double narrow = 0.3 * size + grow;
    const double half = size / 2.0 + grow;
    const geo::Point2d p1{a - narrow, b - half};
    const geo::Point2d p2{a + narrow, b - half};
    const geo::Point2d p3{a + wide, b + half};
    const geo::Point2d p4{a - wide, b + half};
    std::vector<geo::SketchCurve> curves;
    for (const auto& [from2, to2] : {std::pair{p1, p2}, {p2, p3}, {p3, p4}, {p4, p1}}) {
        curves.push_back({geo::SketchCurveKind::line, {from2, to2}});
    }
    return kernel.extrudeRegion(curves, {a, b}, frame,
                                {to - from, geo::ExtrudeExtent::distance, 0.0, {}});
}

void apply(const geo::GeometryKernel& kernel, geo::BooleanOp op, core::FeatureOutput& part,
           std::vector<geo::NamedSolid> tools, const std::string& name) {
    geo::NamedSolid made = kernel.boolean(op, {part.solid, part.faces}, tools);
    std::set<std::string> roles;
    const bool unique =
        std::all_of(made.faces.begin(), made.faces.end(),
                    [&](const geo::NamedFace& face) { return roles.insert(face.role).second; });
    if (!unique) {
        // The part has connectors of an earlier split already: these get names of their own. Only
        // then, so that names saved in files stay what they were.
        for (geo::NamedSolid& tool : tools) {
            for (geo::NamedFace& face : tool.faces) {
                face.role = name + "/" + face.role;
            }
        }
        made = kernel.boolean(op, {part.solid, part.faces}, tools);
    }
    part.solid = std::move(made.solid);
    part.faces = std::move(made.faces);
}

} // namespace

std::vector<ConnectorSpot> connectorSpots(const geo::Bounds& box, int axis, int count) {
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const double high[3] = {box.max.x, box.max.y, box.max.z};
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;
    const double sizeU = high[u] - low[u];
    const double sizeV = high[v] - low[v];
    std::vector<ConnectorSpot> spots;
    for (int i = 0; i < count; ++i) {
        const double share = static_cast<double>(i + 1) / (count + 1);
        spots.push_back(sizeU >= sizeV
                            ? ConnectorSpot{low[u] + share * sizeU, low[v] + 0.5 * sizeV}
                            : ConnectorSpot{low[u] + 0.5 * sizeU, low[v] + share * sizeV});
    }
    return spots;
}

std::optional<std::vector<int>> parseWithout(const std::string& text) {
    std::vector<int> numbers;
    std::string digits;
    bool closed = false; // a blank after the digits: only a comma may follow
    const auto take = [&] {
        if (digits.empty() || digits.size() > 6) {
            return false;
        }
        numbers.push_back(std::stoi(digits));
        digits.clear();
        closed = false;
        return numbers.back() >= 1;
    };
    if (text.find_first_not_of(" \t") == std::string::npos) {
        return numbers;
    }
    for (const char c : text) {
        if (c >= '0' && c <= '9') {
            if (closed) {
                return std::nullopt;
            }
            digits += c;
        } else if (c == ' ' || c == '\t') {
            closed = !digits.empty();
        } else if (c != ',' || !take()) {
            return std::nullopt;
        }
    }
    if (!take()) {
        return std::nullopt;
    }
    return numbers;
}

namespace {

constexpr double kEmbed = 1.0; // a tool reaches into the other side so that the cut is clean

geo::Point3d onAxis(int axis, double at, double c1, double c2) {
    return axis == 0   ? geo::Point3d{at, c1, c2}
           : axis == 1 ? geo::Point3d{c1, at, c2}
                       : geo::Point3d{c1, c2, at};
}

// How far a connector takes material below and above the cut.
struct Reach {
    double below = 0.0;
    double above = 0.0;
};
Reach reachOf(const ConnectorSpec& spec) {
    if (spec.pegs) {
        return {kConnectorWall, spec.length + spec.clearance};
    }
    const double half = spec.length / 2.0 + spec.clearance;
    return {half, half};
}

// One section of the body: its triangles, and the lines round it.
struct Section {
    struct Line {
        double a1, a2, b1, b2;
    };
    std::vector<std::array<geo::Point2d, 3>> triangles;
    std::vector<Line> border;

    // Inside, and at least `keep` away from the border.
    bool holds(double c1, double c2, double keep) const {
        const bool inside = std::any_of(triangles.begin(), triangles.end(), [&](const auto& t) {
            const auto side = [&](const geo::Point2d& a, const geo::Point2d& b) {
                return (b.x - a.x) * (c2 - a.y) - (b.y - a.y) * (c1 - a.x);
            };
            const double s0 = side(t[0], t[1]);
            const double s1 = side(t[1], t[2]);
            const double s2 = side(t[2], t[0]);
            return (s0 >= 0 && s1 >= 0 && s2 >= 0) || (s0 <= 0 && s1 <= 0 && s2 <= 0);
        });
        return inside && std::all_of(border.begin(), border.end(), [&](const Line& line) {
                   const double d1 = line.b1 - line.a1;
                   const double d2 = line.b2 - line.a2;
                   const double length2 = d1 * d1 + d2 * d2;
                   const double share =
                       length2 > 0.0
                           ? std::clamp(((c1 - line.a1) * d1 + (c2 - line.a2) * d2) / length2, 0.0,
                                        1.0)
                           : 0.0;
                   const double e1 = c1 - (line.a1 + share * d1);
                   const double e2 = c2 - (line.a2 + share * d2);
                   return e1 * e1 + e2 * e2 >= keep * keep;
               });
    }
};

Section sectionAt(const geo::GeometryKernel& kernel, const geo::Solid& body, int axis, double at) {
    const geo::Point3d normal{axis == 0 ? 1.0 : 0.0, axis == 1 ? 1.0 : 0.0, axis == 2 ? 1.0 : 0.0};
    const geo::SectionMesh mesh =
        kernel.sectionMesh(body, onAxis(axis, at, 0.0, 0.0), normal, 0.05);
    const auto flat = [axis](const geo::Point3d& p) {
        return axis == 0   ? geo::Point2d{p.y, p.z}
               : axis == 1 ? geo::Point2d{p.x, p.z}
                           : geo::Point2d{p.x, p.y};
    };
    Section section;
    // A line between two triangles is inside; one that belongs to a single triangle is border.
    using Key = std::array<long long, 4>;
    std::map<Key, std::pair<int, Section::Line>> lines;
    const auto cell = [](double value) { return std::llround(value * 1e4); };
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
        std::array<geo::Point2d, 3> t;
        for (std::size_t k = 0; k < 3; ++k) {
            t[k] = flat(mesh.positions[mesh.indices[i + k]]);
        }
        section.triangles.push_back(t);
        for (std::size_t k = 0; k < 3; ++k) {
            const geo::Point2d& a = t[k];
            const geo::Point2d& b = t[(k + 1) % 3];
            std::array<long long, 2> from{cell(a.x), cell(a.y)};
            std::array<long long, 2> to{cell(b.x), cell(b.y)};
            if (to < from) {
                std::swap(from, to);
            }
            auto& line = lines[{from[0], from[1], to[0], to[1]}];
            ++line.first;
            line.second = {a.x, a.y, b.x, b.y};
        }
    }
    for (const auto& [key, line] : lines) {
        if (line.first == 1) {
            section.border.push_back(line.second);
        }
    }
    return section;
}

// All of a connector's hole with `wall` round it lies in the body (exact).
bool liesInside(const geo::GeometryKernel& kernel, const geo::Solid& body,
                const ConnectorSpec& spec, const ConnectorSpot& spot, double wall, double from,
                double to) {
    try {
        const geo::NamedSolid probe =
            spec.dovetail
                ? dovetailAlong(kernel, spec.axis, spec.diameter, spec.clearance + wall, from, to,
                                spot.c1, spot.c2)
                : cylinderAlong(kernel, spec.axis, spec.diameter / 2.0 + spec.clearance + wall,
                                from, to, spot.c1, spot.c2);
        geo::NamedSolid whole{body, {}};
        const geo::SolidReport all = kernel.measure(body);
        for (int face = 1; face <= all.faces; ++face) {
            whole.faces.push_back({static_cast<std::uint32_t>(face), "body"});
        }
        const geo::NamedSolid shared = kernel.boolean(geo::BooleanOp::intersect, probe, {whole});
        const double wanted = kernel.measure(probe.solid).volume;
        return std::abs(kernel.measure(shared.solid).volume - wanted) <= 1e-5 * wanted;
    } catch (const geo::GeometryError&) {
        return false; // nothing shared, or not to be told: no connector on a guess
    }
}

} // namespace

std::vector<std::optional<ConnectorSpot>> connectorPlaces(const geo::GeometryKernel& kernel,
                                                          const geo::Solid& body,
                                                          const geo::Bounds& box,
                                                          const ConnectorSpec& spec) {
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const double high[3] = {box.max.x, box.max.y, box.max.z};
    const int u = spec.axis == 0 ? 1 : 0;
    const int v = spec.axis == 2 ? 1 : 2;
    const std::vector<ConnectorSpot> usual = connectorSpots(box, spec.axis, spec.count);
    const double hole = spec.diameter / 2.0 + spec.clearance;
    const Reach reach = reachOf(spec);
    // Beyond the end of the body there is nothing to reach into: a hole may go through there.
    constexpr double kInset = 0.01; // clear of the outer faces: no touching faces for the kernel
    const double from = std::max(spec.at - reach.below, low[spec.axis] + kInset);
    const double to = std::min(spec.at + reach.above, high[spec.axis] - kInset);

    std::vector<std::optional<ConnectorSpot>> places(usual.size());
    if (!(to > from)) {
        return places;
    }
    std::vector<ConnectorSpot> taken;
    for (std::size_t i = 0; i < usual.size(); ++i) {
        const ConnectorSpot& spot = usual[i];
        // The wall as far as the box of the body has room for it: a block holds every connector
        // that does not come out of its side.
        const double room =
            std::min({spot.c1 - low[u], high[u] - spot.c1, spot.c2 - low[v], high[v] - spot.c2}) -
            hole - kInset;
        if (room >= 0.0 &&
            liesInside(kernel, body, spec, spot, std::min(kConnectorWall, room), from, to)) {
            places[i] = spot;
            taken.push_back(spot);
        }
    }
    if (taken.size() == usual.size()) {
        return places;
    }

    // The sections the connector goes through, at most a millimetre apart; the cut comes first.
    std::vector<Section> sections;
    try {
        sections.push_back(sectionAt(kernel, body, spec.axis, spec.at));
        const int steps = std::clamp(static_cast<int>(std::ceil(to - from)), 2, 24);
        for (int i = 0; i <= steps; ++i) {
            sections.push_back(sectionAt(kernel, body, spec.axis, from + (to - from) * i / steps));
        }
    } catch (const geo::GeometryError&) {
        return places;
    }
    const double corner = spec.dovetail ? std::numbers::sqrt2 : 1.0;
    const double keep = corner * (hole + kConnectorWall) + 0.02;
    const double apart = 2.0 * corner * hole + kConnectorWall;
    const double sizeU = high[u] - low[u];
    const double sizeV = high[v] - low[v];
    const double grid = std::max(0.5, std::sqrt(sizeU * sizeV / 10000.0));
    for (std::size_t i = 0; i < usual.size(); ++i) {
        if (places[i]) {
            continue;
        }
        std::vector<std::pair<double, ConnectorSpot>> candidates;
        const auto add = [&](double c1, double c2) {
            const double d1 = c1 - usual[i].c1;
            const double d2 = c2 - usual[i].c2;
            candidates.push_back({d1 * d1 + d2 * d2, {c1, c2}});
        };
        // A grid from the middle of the body, where symmetric bodies have their material.
        const int across = static_cast<int>(sizeU / 2.0 / grid);
        const int along = static_cast<int>(sizeV / 2.0 / grid);
        for (int a = -across; a <= across; ++a) {
            for (int b = -along; b <= along; ++b) {
                add((low[u] + high[u]) / 2.0 + a * grid, (low[v] + high[v]) / 2.0 + b * grid);
            }
        }
        std::stable_sort(candidates.begin(), candidates.end(),
                         [](const auto& a, const auto& b) { return a.first < b.first; });
        // As far from the others as in the row, so that they hold the parts against turning; if
        // there is no such place, half as far, then only clear of them.
        const double row = std::max(sizeU, sizeV) / static_cast<double>(usual.size() + 1);
        for (const double wanted : {0.9 * row, 0.45 * row, 0.0}) {
            const double between = std::max(wanted, apart);
            int tried = 0;
            for (const auto& candidate : candidates) {
                const ConnectorSpot& spot = candidate.second;
                const bool clear =
                    std::all_of(taken.begin(), taken.end(), [&](const ConnectorSpot& t) {
                        return std::hypot(spot.c1 - t.c1, spot.c2 - t.c2) >= between;
                    });
                if (!clear ||
                    !std::all_of(sections.begin(), sections.end(), [&](const Section& section) {
                        return section.holds(spot.c1, spot.c2, keep);
                    })) {
                    continue;
                }
                if (liesInside(kernel, body, spec, spot, kConnectorWall, from, to)) {
                    places[i] = spot;
                    taken.push_back(spot);
                    break;
                }
                if (++tried == 8) {
                    break;
                }
            }
            if (places[i]) {
                break;
            }
        }
    }
    return places;
}

void addConnectors(const geo::GeometryKernel& kernel, const geo::Bounds& box,
                   const ConnectorSpec& spec,
                   const std::vector<std::optional<ConnectorSpot>>& places,
                   core::FeatureOutput& lower, core::FeatureOutput& upper) {
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const double high[3] = {box.max.x, box.max.y, box.max.z};
    const int u = spec.axis == 0 ? 1 : 0;
    const int v = spec.axis == 2 ? 1 : 2;
    const double sizeU = high[u] - low[u];
    const double sizeV = high[v] - low[v];
    const double wide = spec.diameter + 2.0 * spec.clearance;
    // Room: the holes must stay clear of the border (a quarter of the width on each side).
    if (!(wide < 0.5 * std::min(sizeU, sizeV))) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput,
                                 "split: the connectors do not fit into the cut", "pegDiameter");
    }
    std::vector<geo::NamedSolid> solid; // pegs (grow out of the lower part)
    std::vector<geo::NamedSolid> lowerHoles;
    std::vector<geo::NamedSolid> upperHoles;
    for (int i = 0; i < spec.count; ++i) {
        if (std::find(spec.without.begin(), spec.without.end(), i + 1) != spec.without.end()) {
            continue;
        }
        const auto& place = places.at(static_cast<std::size_t>(i));
        if (!place) {
            continue;
        }
        const auto [c1, c2] = *place;
        const double r = spec.diameter / 2.0;
        const double rHole = r + spec.clearance;
        if (spec.pegs) {
            if (spec.dovetail) {
                solid.push_back(dovetailAlong(kernel, spec.axis, spec.diameter, 0.0,
                                              spec.at - kEmbed, spec.at + spec.length, c1, c2));
                upperHoles.push_back(dovetailAlong(kernel, spec.axis, spec.diameter, spec.clearance,
                                                   spec.at - kEmbed,
                                                   spec.at + spec.length + spec.clearance, c1, c2));
                continue;
            }
            solid.push_back(cylinderAlong(kernel, spec.axis, r, spec.at - kEmbed,
                                          spec.at + spec.length, c1, c2));
            upperHoles.push_back(cylinderAlong(kernel, spec.axis, rHole, spec.at - kEmbed,
                                               spec.at + spec.length + spec.clearance, c1, c2));
        } else {
            const double half = spec.length / 2.0 + spec.clearance;
            lowerHoles.push_back(
                cylinderAlong(kernel, spec.axis, rHole, spec.at - half, spec.at + kEmbed, c1, c2));
            upperHoles.push_back(
                cylinderAlong(kernel, spec.axis, rHole, spec.at - kEmbed, spec.at + half, c1, c2));
        }
    }
    if (!solid.empty()) {
        apply(kernel, geo::BooleanOp::merge, lower, std::move(solid), spec.name);
    }
    if (!lowerHoles.empty()) {
        apply(kernel, geo::BooleanOp::subtract, lower, std::move(lowerHoles), spec.name);
    }
    if (!upperHoles.empty()) {
        apply(kernel, geo::BooleanOp::subtract, upper, std::move(upperHoles), spec.name);
    }
}

} // namespace fission::features
