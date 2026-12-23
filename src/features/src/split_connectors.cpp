// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/split_connectors.h"

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/extrude.h"
#include "fission/geo/rotation.h"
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

void addConnectors(const geo::GeometryKernel& kernel, const geo::Bounds& box,
                   const ConnectorSpec& spec, core::FeatureOutput& lower,
                   core::FeatureOutput& upper) {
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
    const std::vector<ConnectorSpot> spots = connectorSpots(box, spec.axis, spec.count);
    std::vector<geo::NamedSolid> solid; // pegs (grow out of the lower part)
    std::vector<geo::NamedSolid> lowerHoles;
    std::vector<geo::NamedSolid> upperHoles;
    for (int i = 0; i < spec.count; ++i) {
        if (std::find(spec.without.begin(), spec.without.end(), i + 1) != spec.without.end()) {
            continue;
        }
        const auto [c1, c2] = spots[static_cast<std::size_t>(i)];
        const double r = spec.diameter / 2.0;
        const double rHole = r + spec.clearance;
        constexpr double kEmbed = 1.0; // reaches into the other side so that the cut is clean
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
