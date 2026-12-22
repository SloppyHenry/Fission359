// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Round is round (product rule 12): the triangles of an export stay within the promised distance of
// the true surface everywhere, also in the middle of every triangle.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "fission/geo/field.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using namespace fission::geo;

namespace {

const GeometryKernel& kernel() {
    static const auto made = occt::makeKernel();
    return *made;
}

struct Body {
    std::string name;
    Solid solid;
    FieldPtr truth;       // how far a place is from the surface
    bool doubly = true;   // curved both ways somewhere
    double unsure = 1e-6; // of `truth`, mm
};

SketchCurve circle(double radius) {
    return {SketchCurveKind::circle, {{0, 0}, {radius, 0}}};
}
LoftProfile round(double z, double radius) {
    return {{circle(radius)}, {0, 0}, {{0, 0, z}, {1, 0, 0}, {0, 1, 0}}};
}
LoftProfile square(double z, double half) {
    const auto line = [](Point2d a, Point2d b) {
        return SketchCurve{SketchCurveKind::line, {a, b}};
    };
    return {{line({-half, -half}, {half, -half}), line({half, -half}, {half, half}),
             line({half, half}, {-half, half}), line({-half, half}, {-half, -half})},
            {0, 0},
            {{0, 0, z}, {1, 0, 0}, {0, 1, 0}}};
}

Body shape(std::string name, const PrimitiveSpec& spec, bool doubly = true) {
    return {std::move(name), kernel().makePrimitive(spec, {}).solid, primitiveField(spec, {}),
            doubly};
}
Body ball(double radius) {
    return shape("ball " + std::to_string(static_cast<int>(radius)), SphereSpec{radius});
}

NamedSolid rounded(const NamedSolid& body, double size) {
    std::vector<BlendEdge> edges;
    for (const ElementSignature& edge : kernel().signatures(body.solid).edges) {
        if (edge.id != 0) {
            edges.push_back({edge.id, "e" + std::to_string(edge.id)});
        }
    }
    return kernel().blendEdges(body, edges, {BlendKind::round, size, 0.0}, "F2/fillet/round");
}

std::vector<Body> singlyCurved() {
    std::vector<Body> out{shape("cone 10/0", ConeSpec{10, 0, 20}, false),
                          shape("cone 60/20", ConeSpec{60, 20, 80}, false)};
    out.push_back(
        {"cylinder 10", kernel().makeCylinder(10, 20, {}).solid, cylinderField(10, 20, {}), false});
    out.push_back({"cylinder 100", kernel().makeCylinder(100, 40, {}).solid,
                   cylinderField(100, 40, {}), false});
    return out;
}

std::vector<Body> fillets() {
    std::vector<Body> out;
    out.push_back({"rounded box", rounded(kernel().makeBox(40, 30, 20, {}, 0.0), 6).solid,
                   offsetField(boxField(28, 18, 8, {6, 6, 6}), 6)});
    out.push_back({"rounded cylinder", rounded(kernel().makeCylinder(15, 20, {}), 4).solid,
                   offsetField(cylinderField(11, 12, {0, 0, 4}), 4)});
    return out;
}

// There is no formula for a loft: triangles that are far finer than what is looked at.
Body loft(std::string name, const std::vector<LoftProfile>& profiles) {
    const Solid solid = kernel().loftRegions(profiles, false).solid;
    return {std::move(name), solid, meshField(kernel().triangles(solid, {0.0005, 0.1})), true,
            0.0005};
}
Body roundLoft() {
    return loft("loft round-round-round", {round(0, 3), round(5, 1.5), round(11, 4)});
}
Body squareLoft() {
    return loft("loft square-round", {square(0, 5), round(12, 4)});
}

// The largest distance between the triangles and the surface; every triangle is looked at in 15
// places.
double worst(const Body& body, const TriangleSoup& soup) {
    const auto probe = body.truth->probe();
    double most = 0.0;
    for (std::size_t t = 0; t < soup.indices.size(); t += 3) {
        const Point3d& a = soup.positions[soup.indices[t]];
        const Point3d& b = soup.positions[soup.indices[t + 1]];
        const Point3d& c = soup.positions[soup.indices[t + 2]];
        for (int i = 0; i <= 4; ++i) {
            for (int j = 0; i + j <= 4; ++j) {
                const double u = i / 4.0;
                const double v = j / 4.0;
                const double w = 1.0 - u - v;
                most = std::max(most, std::abs(probe->at({a.x * w + b.x * u + c.x * v,
                                                          a.y * w + b.y * u + c.y * v,
                                                          a.z * w + b.z * u + c.z * v})));
            }
        }
    }
    return most;
}

// The same body as it is shown on the screen: the kernel's own idea of the tolerance.
TriangleSoup shown(const Solid& solid, const TessellationParams& params) {
    const TriangleMesh mesh = kernel().tessellate(solid, params);
    TriangleSoup soup;
    for (const auto& p : mesh.positions) {
        soup.positions.push_back({p.x, p.y, p.z});
    }
    soup.indices = mesh.indices;
    return soup;
}

struct Quality {
    const char* name;
    TessellationParams params;
};
constexpr double kDegrees = 0.017453292519943295;
const std::vector<Quality>& qualities() {
    static const std::vector<Quality> all{{"normal", {0.01, 5 * kDegrees}},
                                          {"fine", {0.005, 3 * kDegrees}},
                                          {"own 0.03", {0.03, 12 * kDegrees}}};
    return all;
}

void check(const Body& body, const Quality& quality) {
    static const auto meshes = mesh::makeMeshKernel();
    CAPTURE(body.name, quality.name);
    const TriangleSoup soup = kernel().triangles(body.solid, quality.params);
    CHECK(worst(body, soup) <= quality.params.chordTolerance + body.unsure);
    // The faces still meet without a gap.
    CHECK(meshes->report(meshes->fromTriangles(soup)).manifold);
    if (!body.doubly) { // no more triangles than needed
        CHECK(soup.indices.size() == shown(body.solid, quality.params).indices.size());
    }
}
void check(const std::vector<Body>& bodies) {
    for (const Body& body : bodies) {
        for (const Quality& quality : qualities()) {
            check(body, quality);
        }
    }
}

void printTable(const std::vector<Body>& bodies) {
    using Clock = std::chrono::steady_clock;
    const auto ms = [](Clock::time_point from) {
        return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
    };
    for (const Quality& quality : qualities()) {
        for (const Body& body : bodies) {
            auto start = Clock::now();
            const TriangleSoup before = shown(body.solid, quality.params);
            const double first = ms(start);
            start = Clock::now();
            const TriangleSoup after = kernel().triangles(body.solid, quality.params);
            const double second = ms(start);
            std::printf("%-9s %-22s before %.5f mm %7zu tri %6.0f ms | now %.5f mm %7zu tri %6.0f "
                        "ms\n",
                        quality.name, body.name.c_str(), worst(body, before),
                        before.indices.size() / 3, first, worst(body, after),
                        after.indices.size() / 3, second);
        }
    }
}

} // namespace

// One test for each kind of body, so that they run side by side.
TEST_CASE("export: balls keep to the promised distance", "[geometry][export][golden]") {
    check({ball(2), ball(5), ball(10), ball(20)});
}
TEST_CASE("export: a large ball keeps to the promised distance", "[geometry][export][golden]") {
    check(ball(100), qualities().front());
}
TEST_CASE("export: rings keep to the promised distance", "[geometry][export][golden]") {
    const Body ring = shape("ring 12/4", TorusSpec{12, 4});
    check(ring, qualities()[0]);
    check(ring, qualities()[2]);
}
TEST_CASE("export: a fine ring keeps to the promised distance", "[geometry][export][golden]") {
    check(shape("ring 12/4", TorusSpec{12, 4}), qualities()[1]);
}
TEST_CASE("export: cones and cylinders keep to the promised distance",
          "[geometry][export][golden]") {
    check(singlyCurved());
}
TEST_CASE("export: fillets keep to the promised distance", "[geometry][export][golden]") {
    check(fillets());
}
TEST_CASE("export: a round loft keeps to the promised distance", "[geometry][export][golden]") {
    check({roundLoft()});
}
TEST_CASE("export: a loft from square to round keeps to the promised distance",
          "[geometry][export][golden]") {
    check({squareLoft()});
}

// They print distance, triangles and time beside those of the display, which does without the
// check. Only on demand: the large bodies take minutes.
TEST_CASE("export: accuracy table", "[.table]") {
    std::vector<Body> all{ball(2),     ball(5),     ball(10),
                          ball(20),    ball(50),    shape("ring 12/4", TorusSpec{12, 4}),
                          roundLoft(), squareLoft()};
    for (const auto& more : {singlyCurved(), fillets()}) {
        all.insert(all.end(), more.begin(), more.end());
    }
    printTable(all);
}
TEST_CASE("export: accuracy table of large bodies", "[.largetable]") {
    printTable({ball(100), ball(200), shape("ring 60/20", TorusSpec{60, 20}),
                shape("ring 200/60", TorusSpec{200, 60})});
}
