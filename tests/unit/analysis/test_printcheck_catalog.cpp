// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The test catalogue of the print check (AP-3.2c): known parts, each with the findings and the
// traffic light it must get. The parts are made in code (hand-built meshes for the faults, the
// kernel's own shapes for the round ones), so that each one says in a line what is wrong with it.

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <set>
#include <string>
#include <vector>

#include "fission/analysis/printcheck.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/primitives.h"
#include "fission/io/export.h"

using namespace fission::analysis;
using fission::geo::Point3d;
using fission::geo::Point3f;
using fission::geo::TriangleMesh;

namespace {

void tri(TriangleMesh& m, Point3f a, Point3f b, Point3f c) {
    const auto base = static_cast<std::uint32_t>(m.positions.size());
    m.positions.insert(m.positions.end(), {a, b, c});
    for (std::uint32_t k = 0; k < 3; ++k)
        m.indices.push_back(base + k);
}
void quad(TriangleMesh& m, Point3f a, Point3f b, Point3f c, Point3f d) {
    tri(m, a, b, c);
    tri(m, a, c, d);
}
void box(TriangleMesh& m, float x0, float y0, float z0, float x1, float y1, float z1,
         bool skipTop = false) {
    const Point3f p000{x0, y0, z0}, p100{x1, y0, z0}, p110{x1, y1, z0}, p010{x0, y1, z0};
    const Point3f p001{x0, y0, z1}, p101{x1, y0, z1}, p111{x1, y1, z1}, p011{x0, y1, z1};
    quad(m, p000, p010, p110, p100);
    if (!skipTop)
        quad(m, p001, p101, p111, p011);
    quad(m, p000, p100, p101, p001);
    quad(m, p100, p110, p111, p101);
    quad(m, p110, p010, p011, p111);
    quad(m, p010, p000, p001, p011);
}
// Wider upwards: the sides lean out by `lean` mm over 10 mm.
TriangleMesh wedge(float lean) {
    TriangleMesh m;
    const float h = 10, w = 20;
    const Point3f a{lean, 0, 0}, b{w + lean, 0, 0}, c{w + lean, 20, 0}, d{lean, 20, 0};
    const Point3f e{0, 0, h}, f{w + 2 * lean, 0, h}, g{w + 2 * lean, 20, h}, i{0, 20, h};
    quad(m, a, d, c, b);
    quad(m, e, f, g, i);
    quad(m, a, b, f, e);
    quad(m, b, c, g, f);
    quad(m, c, d, i, g);
    quad(m, d, a, e, i);
    return m;
}
TriangleMesh shape(const std::function<void(TriangleMesh&)>& build) {
    TriangleMesh m;
    build(m);
    return m;
}
TriangleMesh fromKernel(
    const std::function<fission::geo::NamedSolid(const fission::geo::GeometryKernel&)>& make) {
    const auto kernel = fission::geo::occt::makeKernel();
    const auto part = make(*kernel);
    return kernel->tessellate(part.solid,
                              fission::io::exportTessellation(fission::io::ExportQuality::normal));
}

struct Part {
    std::string name;
    TriangleMesh mesh;
    std::set<FindingCode> expected;
    Traffic traffic;
};

std::vector<Part> catalogue() {
    using C = FindingCode;
    std::vector<Part> p;
    p.push_back(
        {"cube 20 mm", shape([](auto& m) { box(m, 0, 0, 0, 20, 20, 20); }), {}, Traffic::green});
    p.push_back({"open box (no lid)",
                 shape([](auto& m) { box(m, 0, 0, 0, 20, 20, 20, true); }),
                 {C::openMesh},
                 Traffic::red});
    p.push_back({"two boxes cutting through each other",
                 shape([](auto& m) {
                     box(m, 0, 0, 0, 20, 20, 20);
                     box(m, 9, 11, 12, 30, 31, 29);
                 }),
                 {C::selfIntersect, C::bridge, C::floating},
                 Traffic::red});
    p.push_back({"two boxes meeting edge to edge",
                 shape([](auto& m) {
                     box(m, 0, 0, 0, 10, 10, 10);
                     box(m, 10, 10, 0, 20, 20, 10);
                 }),
                 {C::nonManifold},
                 Traffic::red});
    p.push_back({"plate 0.3 mm",
                 shape([](auto& m) { box(m, 0, 0, 0, 20, 20, 0.3F); }),
                 {C::thinWall},
                 Traffic::red});
    p.push_back({"plate 0.6 mm",
                 shape([](auto& m) { box(m, 0, 0, 0, 20, 20, 0.6F); }),
                 {C::thinWall},
                 Traffic::yellow});
    p.push_back({"plate 1.2 mm",
                 shape([](auto& m) { box(m, 0, 0, 0, 20, 20, 1.2F); }),
                 {},
                 Traffic::green});
    p.push_back({"rib 0.3 x 0.3 x 10 mm",
                 shape([](auto& m) { box(m, 0, 0, 0, 10, 0.3F, 0.3F); }),
                 {C::thinSpike},
                 Traffic::red});
    p.push_back({"nub 0.3 x 0.3 x 1 mm",
                 shape([](auto& m) { box(m, 0, 0, 0, 1, 0.3F, 0.3F); }),
                 {C::tooSmallDetail},
                 Traffic::yellow});
    p.push_back({"wedge leaning 60 degrees", wedge(17.0F), {C::overhang}, Traffic::yellow});
    p.push_back({"wedge leaning 27 degrees", wedge(5.0F), {}, Traffic::green});
    p.push_back({"gate with a flat lintel (bridge)",
                 shape([](auto& m) {
                     box(m, 0, 0, 0, 5, 20, 20);
                     box(m, 25, 0, 0, 30, 20, 20);
                     box(m, 0, -2, 20, 30, 22, 25); // wider than the posts: no shared edges
                 }),
                 {C::bridge},
                 Traffic::green});
    p.push_back({"box 5 mm in the air",
                 shape([](auto& m) { box(m, 0, 0, 5, 10, 10, 15); }),
                 {C::bridge, C::floating},
                 Traffic::red});
    p.push_back({"box 300 mm long",
                 shape([](auto& m) { box(m, 0, 0, 0, 300, 20, 20); }),
                 {C::tooLargeForBed},
                 Traffic::red});
    p.push_back({"box 3 mm under the bed",
                 shape([](auto& m) { box(m, 0, 0, -3, 20, 20, 10); }),
                 {C::belowBed},
                 Traffic::yellow});
    p.push_back({"cylinder r 10 h 20",
                 fromKernel([](const auto& k) { return k.makeCylinder(10, 20, {0, 0, 0}); }),
                 {},
                 Traffic::green});
    p.push_back({"sphere r 10",
                 fromKernel([](const auto& k) {
                     return k.makePrimitive(fission::geo::SphereSpec{10.0}, {0, 0, 0});
                 }),
                 {C::overhang},
                 Traffic::yellow});
    p.push_back({"tube r 10 wall 0.3",
                 fromKernel([](const auto& k) {
                     return k.makePrimitive(fission::geo::TubeSpec{10.0, 0.3, 20.0}, {0, 0, 0});
                 }),
                 {C::thinWall},
                 Traffic::red});
    p.push_back({"tube r 10 wall 2",
                 fromKernel([](const auto& k) {
                     return k.makePrimitive(fission::geo::TubeSpec{10.0, 2.0, 20.0}, {0, 0, 0});
                 }),
                 {},
                 Traffic::green});
    p.push_back({"cone r 10 h 20 (sharp tip)",
                 fromKernel([](const auto& k) {
                     return k.makePrimitive(fission::geo::ConeSpec{10.0, 0.0, 20.0}, {0, 0, 0});
                 }),
                 {},
                 Traffic::green});
    // Places that begin in mid-air (AP-3.2), and look-alikes that do not.
    using fission::geo::BooleanOp;
    const auto gateWith = [](const auto& k, const fission::geo::NamedSolid& hanging) {
        const auto posts =
            k.boolean(BooleanOp::subtract, k.makeBox(40, 20, 30, {0, 0, 0}, 0.0),
                      {k.makeBox(30, 22, 25, {5, -1, 0}, 0.0)}); // open below: two posts and a roof
        return k.boolean(BooleanOp::merge, posts, {hanging});
    };
    p.push_back({"peg hanging from a roof",
                 fromKernel([&](const auto& k) {
                     return gateWith(k, k.makeBox(6, 6, 16, {17, 7, 10}, 0.0));
                 }),
                 {C::bridge, C::startsInAir},
                 Traffic::yellow});
    p.push_back({"pointed tip hanging from a roof",
                 fromKernel([&](const auto& k) {
                     return gateWith(
                         k, k.makePrimitive(fission::geo::ConeSpec{0.5, 6.0, 16.0}, {20, 10, 10}));
                 }),
                 {C::bridge, C::startsInAir},
                 Traffic::yellow});
    p.push_back({"round ball hanging from a roof",
                 fromKernel([&](const auto& k) {
                     return gateWith(k,
                                     k.makePrimitive(fission::geo::SphereSpec{6.0}, {20, 10, 16}));
                 }),
                 {C::bridge, C::overhang, C::startsInAir},
                 Traffic::yellow});
    p.push_back({"arm sticking out sideways",
                 fromKernel([](const auto& k) {
                     return k.boolean(BooleanOp::merge, k.makeBox(10, 10, 30, {0, 0, 0}, 0.0),
                                      {k.makeBox(20, 10, 5, {5, 0, 15}, 0.0)});
                 }),
                 {C::bridge},
                 Traffic::green});
    const auto lying = [](const auto& k, double y) { // along y, 30 mm long, its middle at `y`
        return k.rotate(k.makeCylinder(4, 30, {15, y, 0}), {15, y, 15},
                        fission::geo::Angles{90, 0, 0});
    };
    p.push_back({"round hole through the side",
                 fromKernel([&](const auto& k) {
                     return k.boolean(BooleanOp::subtract, k.makeBox(30, 20, 30, {0, 0, 0}, 0.0),
                                      {lying(k, 10)});
                 }),
                 {C::overhang},
                 Traffic::yellow});
    p.push_back({"round pin sticking out sideways",
                 fromKernel([&](const auto& k) {
                     return k.boolean(BooleanOp::merge, k.makeBox(30, 20, 30, {0, 0, 0}, 0.0),
                                      {lying(k, 20)});
                 }),
                 {C::overhang},
                 Traffic::yellow});
    // A bracket whose peg stands on another body: nothing hangs.
    TriangleMesh bracket = fromKernel([](const auto& k) {
        return k.boolean(
            BooleanOp::merge, k.makeBox(10, 20, 40, {30, 0, 0}, 0.0),
            {k.makeBox(30, 20, 10, {5, 0, 30}, 0.0), k.makeBox(10, 10, 25, {5, 5, 10}, 0.0)});
    });
    box(bracket, 0, 0, 0, 20, 20, 10);
    p.push_back({"peg that ends on another body", bracket, {C::bridge}, Traffic::green});
    return p;
}

} // namespace

TEST_CASE("printcheck catalogue: known parts get the right findings",
          "[analysis][printcheck][catalogue]") {
    const auto parts = catalogue();
    REQUIRE(parts.size() == 27);
    for (const Part& part : parts) {
        INFO(part.name);
        const auto report = checkPrintability(part.mesh, {});
        REQUIRE(report);
        std::set<FindingCode> got;
        for (const auto& f : report->findings)
            got.insert(f.code);
        CHECK(got == part.expected);
        CHECK(report->traffic == part.traffic);
    }
}
