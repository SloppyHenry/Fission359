// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/features/sweep_paths.h"

#include <cmath>
#include <cstddef>
#include <optional>

#include "fission/features/sketch_regions.h"
#include "fission/geo/error.h"

namespace fission::features {

namespace {

constexpr double kJoin = 1e-5; // ends nearer than this are one point (mm)

using geo::Point2d;

double distance(const Point2d& a, const Point2d& b) {
    return std::hypot(a.x - b.x, a.y - b.y);
}

// The two ends of a curve in the plane of its sketch; nothing for a curve that has none (a
// circle).
struct Ends {
    Point2d first;
    Point2d last;
};

std::optional<Ends> endsOf(const geo::SketchCurve& curve) {
    const std::vector<Point2d>& p = curve.points;
    switch (curve.kind) {
    case geo::SketchCurveKind::line:
        return p.size() == 2 ? std::optional<Ends>(Ends{p[0], p[1]}) : std::nullopt;
    case geo::SketchCurveKind::arc: {
        if (p.size() != 3) {
            return std::nullopt;
        }
        // {middle, start, end}: the end only gives the direction from the middle.
        const double radius = distance(p[0], p[1]);
        const double toEnd = distance(p[0], p[2]);
        if (!(toEnd > 0.0)) {
            return std::nullopt;
        }
        return Ends{p[1],
                    {p[0].x + (p[2].x - p[0].x) / toEnd * radius,
                     p[0].y + (p[2].y - p[0].y) / toEnd * radius}};
    }
    case geo::SketchCurveKind::spline:
        return p.size() >= 2 ? std::optional<Ends>(Ends{p.front(), p.back()}) : std::nullopt;
    case geo::SketchCurveKind::circle:
        return std::nullopt;
    }
    return std::nullopt;
}

} // namespace

std::vector<SketchChain> sketchChains(const std::vector<core::SketchElement>& elements) {
    struct Edge {
        std::string id;
        int a = -1;
        int b = -1;
        bool visited = false;
    };
    std::vector<Edge> edges;
    std::vector<SketchChain> result;
    std::vector<Point2d> nodes;
    const auto nodeOf = [&](const Point2d& at) {
        for (std::size_t i = 0; i < nodes.size(); ++i) {
            if (distance(nodes[i], at) < kJoin) {
                return static_cast<int>(i);
            }
        }
        nodes.push_back(at);
        return static_cast<int>(nodes.size()) - 1;
    };
    for (const core::SketchElement& element : elements) {
        if (element.kind == core::SketchElementKind::point || element.construction) {
            continue;
        }
        const std::optional<Ends> ends = endsOf(sketchCurveOfElement(element));
        if (!ends || distance(ends->first, ends->last) < kJoin) {
            // A circle, or a curve whose ends meet: closed on its own.
            result.push_back({{element.id}, true});
            continue;
        }
        edges.push_back({element.id, nodeOf(ends->first), nodeOf(ends->last), false});
    }
    std::vector<std::vector<std::size_t>> at(nodes.size()); // the edges at each node
    for (std::size_t i = 0; i < edges.size(); ++i) {
        at[static_cast<std::size_t>(edges[i].a)].push_back(i);
        at[static_cast<std::size_t>(edges[i].b)].push_back(i);
    }
    const auto otherEnd = [&](std::size_t edge, int node) {
        return edges[edge].a == node ? edges[edge].b : edges[edge].a;
    };
    // Open chains: from every end point and every fork, along the elements that follow one
    // another, up to the next end point or fork.
    for (std::size_t n = 0; n < nodes.size(); ++n) {
        if (at[n].size() == 2) {
            continue;
        }
        for (const std::size_t first : at[n]) {
            if (edges[first].visited) {
                continue;
            }
            SketchChain chain;
            std::size_t edge = first;
            int node = static_cast<int>(n);
            while (true) {
                edges[edge].visited = true;
                chain.elements.push_back(edges[edge].id);
                node = otherEnd(edge, node);
                const std::vector<std::size_t>& here = at[static_cast<std::size_t>(node)];
                if (here.size() != 2) {
                    break;
                }
                const std::size_t next = here[0] == edge ? here[1] : here[0];
                if (edges[next].visited) {
                    break;
                }
                edge = next;
            }
            result.push_back(std::move(chain));
        }
    }
    // What is left lies on loops where every point joins exactly two elements.
    for (std::size_t first = 0; first < edges.size(); ++first) {
        if (edges[first].visited) {
            continue;
        }
        SketchChain chain;
        chain.closed = true;
        std::size_t edge = first;
        int node = edges[first].b;
        while (!edges[edge].visited) {
            edges[edge].visited = true;
            chain.elements.push_back(edges[edge].id);
            const std::vector<std::size_t>& here = at[static_cast<std::size_t>(node)];
            const std::size_t next = here[0] == edge ? here[1] : here[0];
            node = otherEnd(next, node);
            edge = next;
        }
        result.push_back(std::move(chain));
    }
    return result;
}

std::vector<SweepPathOption>
sweepPathOptions(const geo::GeometryKernel& kernel,
                 const std::vector<geo::SketchCurve>& profileCurves, geo::Point2d inside,
                 const geo::SketchFrame& profileFrame,
                 const std::vector<std::pair<core::FeatureId, core::SketchResult>>& candidates) {
    std::vector<SweepPathOption> options;
    for (const auto& [id, sketch] : candidates) {
        if (!sketch.plane) {
            continue;
        }
        const core::SketchPlane& plane = *sketch.plane;
        const geo::SketchFrame frame{plane.origin(), plane.uAxis(), plane.vAxis()};
        for (const SketchChain& chain : sketchChains(sketch.data.elements)) {
            std::vector<geo::SketchCurve> curves;
            for (const std::string& name : chain.elements) {
                for (const core::SketchElement& element : sketch.data.elements) {
                    if (element.id == name) {
                        curves.push_back(sketchCurveOfElement(element));
                    }
                }
            }
            try {
                (void)kernel.sweepRegion(profileCurves, inside, profileFrame, curves, frame);
            } catch (const geo::GeometryError& error) {
                const std::string& subject = error.subject();
                if (subject == "pathStart" || subject == "pathParallel" ||
                    subject == "pathBroken" || subject == "region" || subject == "regionHole") {
                    continue;
                }
                // Another reason (the body would cut itself ...): offered, the step says why.
            }
            options.push_back({id, chain.elements, chain.closed});
        }
    }
    return options;
}

} // namespace fission::features
