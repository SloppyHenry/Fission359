// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Distance fields (AP-4.2): the formulas of the basic shapes against the bodies of the exact
// kernel, meshes against the formulas, soft combining against values worked out by hand, and the
// bodies made from fields.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/error.h"
#include "fission/geo/field.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

#include "../time_budget.h"

using Catch::Approx;
using namespace fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;

const GeometryKernel& exact() {
    static const auto kernel = occt::makeKernel();
    return *kernel;
}
const MeshKernel& meshes() {
    static const auto kernel = mesh::makeMeshKernel();
    return *kernel;
}
TriangleSoup soupOf(const NamedSolid& body) {
    return meshes().triangles(meshOfSolid(exact(), meshes(), body.solid));
}

// Places all over a box, the same ones every time.
std::vector<Point3d> places(const Bounds& box, double more, int count) {
    std::vector<Point3d> out;
    double a = 0.5;
    double b = 0.5;
    double c = 0.5;
    for (int i = 0; i < count; ++i) {
        a = std::fmod(a + 0.8191725133961645, 1.0);
        b = std::fmod(b + 0.6710436067037893, 1.0);
        c = std::fmod(c + 0.5497004779019703, 1.0);
        out.push_back({box.min.x - more + a * (box.max.x - box.min.x + 2 * more),
                       box.min.y - more + b * (box.max.y - box.min.y + 2 * more),
                       box.min.z - more + c * (box.max.z - box.min.z + 2 * more)});
    }
    return out;
}

FieldPtr ball(double radius, const Point3d& centre) {
    return primitiveField(SphereSpec{radius}, {centre.x, centre.y, centre.z - radius});
}

// The star of the Christmas star (UX 15 C): 8 points, 70 mm, 35 mm inside, 6 mm high.
const StarSpec kStar{8, 35.0, 17.5, 6.0};

FieldPtr christmasStar(double softness) {
    return smoothUnion({primitiveField(kStar, {}), ball(10.0, {0, 0, 6.0})}, softness);
}

} // namespace

TEST_CASE("field: the formula of every shape is the body of the exact kernel",
          "[geometry][field]") {
    const Point3d base{3.0, -2.0, 1.5};
    struct Shape {
        const char* name;
        FieldPtr field;
        NamedSolid body;
    };
    std::vector<Shape> shapes;
    shapes.push_back({"box", boxField(20, 12, 8, base), exact().makeBox(20, 12, 8, base, 0)});
    shapes.push_back(
        {"round box", boxField(20, 12, 8, base, 3), exact().makeBox(20, 12, 8, base, 3)});
    shapes.push_back({"cylinder", cylinderField(6, 15, base), exact().makeCylinder(6, 15, base)});
    const std::vector<std::pair<const char*, PrimitiveSpec>> specs{
        {"sphere", SphereSpec{7}},        {"hemisphere", HemisphereSpec{7}},
        {"cone", ConeSpec{8, 0, 12}},     {"cut cone", ConeSpec{4, 9, 12}},
        {"torus", TorusSpec{10, 3}},      {"tube", TubeSpec{9, 2, 14}},
        {"prism", PrismSpec{5, 9, 6}},    {"pyramid", PyramidSpec{14, 10, 12}},
        {"wedge", WedgeSpec{14, 10, 12}}, {"star", StarSpec{5, 12, 5, 4}}};
    for (const auto& [name, spec] : specs) {
        shapes.push_back({name, primitiveField(spec, base), exact().makePrimitive(spec, base)});
    }
    for (const Shape& shape : shapes) {
        CAPTURE(shape.name);
        const TriangleSoup soup = soupOf(shape.body);
        double off = 0.0; // the corners of the triangles lie on the exact surface
        for (const Point3d& p : soup.positions) {
            off = std::max(off, std::abs(shape.field->distance(p)));
        }
        CHECK(off < 1e-6);
        // The field of its mesh says the same everywhere, as closely as the mesh follows it.
        const FieldPtr fromMesh = meshField(soup);
        CHECK(fromMesh->steady());
        const auto probe = fromMesh->probe();
        double worst = 0.0;
        for (const Point3d& p : places(shape.field->bounds(), 6.0, 3000)) {
            worst = std::max(worst, std::abs(probe->at(p) - shape.field->distance(p)));
        }
        CHECK(worst < 0.0101); // the export tolerance
        const Bounds a = shape.field->bounds();
        const Bounds b = fromMesh->bounds();
        CHECK(a.min.x <= b.min.x + 1e-6);
        CHECK(a.max.y >= b.max.y - 1e-6);
        CHECK(a.max.z == Approx(b.max.z).margin(0.01));
    }
    CHECK(primitiveField(TextSpec{}, base) == nullptr);
    CHECK(primitiveField(ProfileSpec{}, base) == nullptr);
    CHECK(primitiveField(VesselSpec{}, base) == nullptr);
    CHECK(primitiveField(TurnedSpec{}, base) == nullptr);
}

TEST_CASE("field: a field never changes faster than the way gone", "[geometry][field]") {
    Transform3 turned;
    turned.r[0][0] = turned.r[1][1] = 0.6;
    turned.r[0][1] = -0.8;
    turned.r[1][0] = 0.8;
    turned.t = {5, 1, 0};
    const FieldPtr field = smoothSubtract(
        {christmasStar(4.0), movedField(cylinderField(6, 30, {0, 0, -5}), turned)}, 2.0);
    REQUIRE(field->steady());
    const auto all = places(field->bounds(), 5.0, 4000);
    for (std::size_t i = 1; i < all.size(); ++i) {
        const Point3d& a = all[i - 1];
        // A near and a far neighbour.
        const Point3d b{a.x + 0.01 * all[i].x, a.y + 0.01 * all[i].y, a.z + 0.01 * all[i].z};
        for (const Point3d& other : {b, all[i]}) {
            const double way = std::hypot(a.x - other.x, a.y - other.y, a.z - other.z);
            REQUIRE(std::abs(field->distance(a) - field->distance(other)) <= way + 1e-9);
        }
    }
}

TEST_CASE("field: soft combining against values worked out by hand", "[geometry][field]") {
    // A floor and a wall that meet in a corner: the blend begins `softness` away from it.
    const FieldPtr floor = boxField(200, 200, 100, {-100, -100, -100});
    const FieldPtr wall = boxField(100, 200, 200, {-100, -100, -100});
    const FieldPtr corner = smoothUnion({floor, wall}, 5.0);
    CHECK(corner->distance({5.0, 0, 0}) == Approx(0.0).margin(1e-12));
    CHECK(corner->distance({0, 0, 5.0}) == Approx(0.0).margin(1e-12));
    // On the diagonal the surface lies where a = softness / 4.
    CHECK(corner->distance({1.25, 0, 1.25}) == Approx(0.0).margin(1e-12));
    CHECK(corner->distance({8.0, 0, 1.0}) == Approx(1.0));
    // Subtracting is the mirror image: material left over in the edge of the cut is taken away.
    const FieldPtr cut = smoothSubtract({floor, wall}, 5.0);
    CHECK(cut->distance({1.25, 0, -1.25}) == Approx(0.0).margin(1e-12));
    CHECK(cut->distance({5.0, 0, 0}) == Approx(0.0).margin(1e-12));
    const FieldPtr both = smoothIntersect({floor, wall}, 5.0);
    CHECK(both->distance({-1.25, 0, -1.25}) == Approx(0.0).margin(1e-12));
    // Softness 0 is the sharp combination.
    CHECK(smoothUnion({floor, wall}, 0.0)->distance({1, 0, 2}) == Approx(1.0));
    CHECK(smoothSubtract({floor, wall}, 0.0)->distance({1, 0, -2}) == Approx(-1.0));
    CHECK(offsetField(ball(5, {}), 1.5)->distance({10, 0, 0}) == Approx(3.5));
    CHECK(offsetField(ball(5, {}), 1.5)->bounds().max.x == Approx(6.5));

    CHECK_THROWS_AS(smoothUnion({}, 1.0), GeometryError);
    CHECK_THROWS_AS(smoothUnion({floor, nullptr}, 1.0), GeometryError);
    CHECK_THROWS_AS(smoothUnion({floor, wall}, -1.0), GeometryError);
    CHECK_THROWS_AS(cylinderField(0, 1, {}), GeometryError);
    CHECK_THROWS_AS(meshField({}), GeometryError);
    Transform3 grown;
    grown.r[0][0] = 2.0;
    CHECK_THROWS_AS(movedField(floor, grown), GeometryError);
}

TEST_CASE("field: the size of a cell", "[geometry][field]") {
    const Bounds small{{0, 0, 0}, {20, 10, 10}};
    CHECK(fieldCell(small, {3.0, 0.4}) == Approx(0.2));           // half the nozzle
    CHECK(fieldCell(small, {0.3, 0.4}) == Approx(0.1));           // a third of the softness
    CHECK(fieldCell(small, {0.03, 0.4}) == Approx(20.0 / 256.0)); // never finer than the size
    CHECK(fieldCell(small, {0.0, 0.4}) == Approx(0.2));           // sharp: the nozzle
    CHECK(fieldCell({{0, 0, 0}, {512, 1, 1}}, {3.0, 0.4}) == Approx(2.0));
    CHECK(fieldCell(small, {3.0, 0.4, 0.5}) == Approx(0.1));
    CHECK(fieldCell(small, {3.0, 0.4, 1.0, true}) == Approx(0.8));
    CHECK_THROWS_AS(fieldCell({{0, 0, 0}, {0, 0, 0}}, {}), GeometryError);
}

TEST_CASE("field: bodies made from fields have the volume of the formula", "[geometry][field]") {
    struct Golden {
        const char* name;
        FieldPtr field;
        double volume;
        double part; // how far off it may be
    };
    // Two balls of 10 mm, 12 mm apart, sharp: the lens they share counts once.
    const double lens = kPi * (4 * 10 + 12) * (2 * 10 - 12) * (2 * 10 - 12) / 12.0;
    const double one = 4.0 / 3.0 * kPi * 1000.0;
    const FieldPtr left = ball(10, {-6, 0, 0});
    const FieldPtr right = ball(10, {6, 0, 0});
    const std::vector<Golden> all{
        {"ball", ball(10, {}), one, 0.001},
        {"ball blown up", offsetField(ball(8, {}), 2.0), one, 0.001},
        {"torus", primitiveField(TorusSpec{12, 4}, {}), 2 * kPi * kPi * 12 * 16, 0.002},
        {"box", boxField(20, 14, 10, {}), 2800, 0.003},
        {"both", smoothUnion({left, right}, 0), 2 * one - lens, 0.002},
        {"minus", smoothSubtract({left, right}, 0), one - lens, 0.003},
        {"shared", smoothIntersect({left, right}, 0), lens, 0.003}};
    for (const Golden& golden : all) {
        CAPTURE(golden.name);
        const FieldBody made = meshes().fromField(*golden.field, 0.25);
        const MeshReport report = meshes().report(made.body);
        CHECK(report.manifold);
        CHECK(report.volume == Approx(golden.volume).epsilon(golden.part));
        CHECK(made.cell == Approx(0.25).epsilon(1e-6));
        CHECK_FALSE(made.coarser);
        // Every point of the mesh lies on the surface; at sharp edges a corner is cut off.
        double off = 0.0;
        for (const Point3d& p : meshes().triangles(made.body).positions) {
            off = std::max(off, std::abs(golden.field->distance(p)));
        }
        CHECK(off < 0.25);
    }
    CHECK_THROWS_AS(meshes().fromField(*smoothIntersect({ball(2, {}), ball(2, {9, 0, 0})}, 0), 0.2),
                    GeometryError);
}

TEST_CASE("field: softer means more material in between", "[geometry][field]") {
    double before = 0.0;
    for (const double softness : {0.0, 2.0, 5.0, 10.0}) {
        CAPTURE(softness);
        const FieldPtr field = christmasStar(softness);
        const FieldBody made = meshes().fromField(*field, 0.5);
        const MeshReport report = meshes().report(made.body);
        CHECK(report.manifold);
        CHECK(report.volume > before);
        before = report.volume;
        const Bounds box = field->bounds();
        CHECK(report.boxMin.x >= box.min.x - 1e-6);
        CHECK(report.boxMax.z <= box.max.z + 1e-6);
    }
}

TEST_CASE("field: the same result with one thread and with many", "[geometry][field]") {
    const FieldPtr field = smoothUnion(
        {meshField(soupOf(exact().makePrimitive(kStar, {}))), ball(10, {0, 0, 6})}, 3.0);
    const FieldGrid grid{{-37, -37, -6}, {0.6, 0.6, 0.6}, 126, 126, 44};
    const std::vector<float> alone = sampleField(*field, grid, 1);
    REQUIRE(alone.size() == grid.points());
    CHECK(alone == sampleField(*field, grid, 2));
    CHECK(alone == sampleField(*field, grid, 7));
    const FieldSurface one = fieldSurface(grid, alone, 1'000'000, 1);
    REQUIRE(one.triangles > 1000);
    for (const unsigned threads : {2U, 7U}) {
        const FieldSurface many = fieldSurface(grid, alone, 1'000'000, threads);
        CHECK(many.soup.indices == one.soup.indices);
        CHECK(many.soup.positions == one.soup.positions);
    }
    // More than allowed: only told how many there would be.
    const FieldSurface less = fieldSurface(grid, alone, 1000);
    CHECK(less.soup.indices.empty());
    CHECK(static_cast<double>(less.triangles) ==
          Approx(static_cast<double>(one.triangles)).epsilon(0.01));
    // What was skipped has the right sign, what matters the right value.
    const auto probe = field->probe();
    std::size_t wrong = 0;
    for (std::size_t z = 0; z < grid.nz; z += 3) {
        for (std::size_t y = 0; y < grid.ny; y += 3) {
            for (std::size_t x = 0; x < grid.nx; x += 3) {
                const Point3d p{-37 + 0.6 * static_cast<double>(x),
                                -37 + 0.6 * static_cast<double>(y),
                                -6 + 0.6 * static_cast<double>(z)};
                const double truth = probe->at(p);
                const double found = alone[grid.index(x, y, z, false)];
                const bool same = std::abs(truth) < 0.6 ? std::abs(truth - found) < 1e-5
                                                        : (truth < 0) == (found < 0);
                wrong += same ? 0 : 1;
            }
        }
    }
    CHECK(wrong == 0);
}

TEST_CASE("field: giving up leaves nothing behind", "[geometry][field]") {
    const FieldPtr field = christmasStar(3.0);
    CHECK(sampleField(*field, {{-40, -40, -5}, {0.5, 0.5, 0.5}, 160, 160, 60}, 4, [] {
              return true;
          }).empty());
    int asked = 0;
    CHECK(meshes().fromField(*field, 0.3, [&] { return ++asked > 2; }).body.empty());
    const FieldGrid grid{{-40, -40, -8}, {0.5, 0.5, 0.5}, 160, 160, 60};
    asked = 0;
    const FieldSurface late =
        fieldSurface(grid, sampleField(*field, grid), 1'000'000, 1, [&] { return ++asked > 90; });
    CHECK(late.stopped); // between two layers of the second pass
    CHECK(late.soup.indices.empty());
}

TEST_CASE("field: values of 0 and nearly 0 leave no crack and no empty triangle",
          "[geometry][field]") {
    // Values that lie on the surface, a hair beside it on both sides, or far away, mixed anyhow: as
    // long as the rim is outside, every one of them makes a closed surface.
    const FieldGrid grid{{0, 0, 0}, {1, 1, 1}, 9, 9, 9};
    const std::vector<float> choices{0.0F,   -0.0F, 1e-30F, -1e-30F, 1e-6F,
                                     -1e-6F, 0.5F,  -0.5F,  1.0F,    -1.0F};
    std::uint32_t dice = 12345;
    for (int round = 0; round < 60; ++round) {
        CAPTURE(round);
        std::vector<float> values(grid.points(), 1.0F);
        for (std::size_t z = 2; z + 1 < grid.nz; ++z) {
            for (std::size_t y = 2; y + 1 < grid.ny; ++y) {
                for (std::size_t x = 2; x + 1 < grid.nx; ++x) {
                    for (const bool shifted : {false, true}) {
                        dice = dice * 1664525U + 1013904223U;
                        values[grid.index(x, y, z, shifted)] =
                            round == 0 ? (dice >> 20U) % 2 == 0 ? 0.0F : -1.0F
                                       : choices[(dice >> 16U) % choices.size()];
                    }
                }
            }
        }
        const FieldSurface made = fieldSurface(grid, values, 1'000'000);
        REQUIRE_FALSE(made.soup.indices.empty());
        // Every side of a triangle is met by exactly one that runs the other way.
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> sides;
        double smallest = 1.0;
        for (std::size_t i = 0; i < made.soup.indices.size(); i += 3) {
            const std::uint32_t* t = &made.soup.indices[i];
            for (std::size_t k = 0; k < 3; ++k) {
                ++sides[{t[k], t[(k + 1) % 3]}];
            }
            const Point3d& a = made.soup.positions[t[0]];
            const Point3d& b = made.soup.positions[t[1]];
            const Point3d& c = made.soup.positions[t[2]];
            const Point3d u{b.x - a.x, b.y - a.y, b.z - a.z};
            const Point3d v{c.x - a.x, c.y - a.y, c.z - a.z};
            smallest = std::min(smallest, std::hypot(u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z,
                                                     u.x * v.y - u.y * v.x));
        }
        bool closed = true;
        for (const auto& [side, count] : sides) {
            const auto back = sides.find({side.second, side.first});
            closed = closed && count == 1 && back != sides.end() && back->second == 1;
        }
        CHECK(closed);
        CHECK(smallest > 1e-8);
        // No two corners at the same place, and Manifold takes it as it is.
        std::vector<std::array<double, 3>> corners;
        for (const Point3d& p : made.soup.positions) {
            corners.push_back({p.x, p.y, p.z});
        }
        std::ranges::sort(corners);
        CHECK(std::ranges::adjacent_find(corners) == corners.end());
        CHECK(meshes().report(meshes().fromTriangles(made.soup)).manifold);
    }
}

TEST_CASE("field: the body is never cut off at the rim of the grid", "[geometry][field]") {
    // Shapes that fill their box to the last corner, at sizes that fall on the grid and beside it.
    for (const double cell : {0.25, 0.5, 0.7, 1.0, 3.0}) {
        CAPTURE(cell);
        const MeshReport box =
            meshes().report(meshes().fromField(*boxField(12, 12, 12, {}), cell).body);
        CHECK(box.manifold);
        CHECK(box.boxMin.x == Approx(0.0).margin(0.01 * cell));
        CHECK(box.boxMax.z == Approx(12.0).margin(0.01 * cell));
        const FieldPtr swollen =
            smoothUnion({boxField(12, 12, 12, {}), boxField(12, 12, 12, {})}, 8.0);
        CHECK(meshes().report(meshes().fromField(*swollen, cell).body).boxMin.x ==
              Approx(-2.0).margin(0.01 * cell)); // a quarter of the softness
    }
    // A grid that is too small is an error, not an open or a cut body.
    const FieldPtr shape = ball(5, {});
    const FieldGrid small{{-4, -4, -4}, {0.5, 0.5, 0.5}, 17, 17, 17};
    CHECK_THROWS_AS(fieldSurface(small, sampleField(*shape, small), 1'000'000), GeometryError);
    // Only one point too few, on one side.
    const FieldGrid tight{{-6, -6, -6}, {0.5, 0.5, 0.5}, 25, 25, 22};
    CHECK_THROWS_AS(fieldSurface(tight, sampleField(*shape, tight), 1'000'000), GeometryError);
}

TEST_CASE("field: the grid stays within its memory", "[geometry][field]") {
    // 0.02 mm for 70 mm would be more than ten billion points.
    const FieldBody made = meshes().fromField(*christmasStar(3.0), 0.02);
    CHECK(made.coarser);
    CHECK(made.cell > 0.1);
    CHECK(meshes().report(made.body).manifold);
    // The number of points itself must not wrap round where `std::size_t` has 32 bits.
    const FieldGrid large{{0, 0, 0}, {1, 1, 1}, 2048, 2048, 2048};
    CHECK(large.points() == (std::uint64_t{1} << 34U));
}

TEST_CASE("field: a mesh with a gap still has an inside", "[geometry][field]") {
    TriangleSoup soup = soupOf(exact().makePrimitive(SphereSpec{10}, {0, 0, -10}));
    const std::size_t all = soup.indices.size();
    // Every fiftieth triangle is missing.
    std::vector<std::uint32_t> left;
    for (std::size_t i = 0; i < all; i += 3) {
        if (i / 3 % 50 != 0) {
            left.insert(left.end(), soup.indices.begin() + static_cast<std::ptrdiff_t>(i),
                        soup.indices.begin() + static_cast<std::ptrdiff_t>(i + 3));
        }
    }
    soup.indices = left;
    const FieldPtr field = meshField(soup);
    CHECK_FALSE(field->steady());
    int wrong = 0;
    for (const Point3d& p : places(field->bounds(), 5.0, 4000)) {
        const double truth = std::hypot(p.x, p.y, p.z) - 10.0;
        wrong += std::abs(truth) > 0.5 && (truth < 0) != (field->distance(p) < 0) ? 1 : 0;
    }
    CHECK(wrong == 0);
    const MeshReport report = meshes().report(meshes().fromField(*field, 1.0).body);
    CHECK(report.manifold);
    CHECK(report.volume == Approx(4.0 / 3.0 * kPi * 1000.0).epsilon(0.02));
}

#ifdef NDEBUG
// Flow C (UX 15): ball and star flow into each other. Wanted are 2 s; the limit is generous because
// test machines are shared.
TEST_CASE("field: ball and star in normal quality are quick", "[geometry][field]") {
    const FieldPtr field = christmasStar(4.0);
    const auto start = std::chrono::steady_clock::now();
    const FieldBody made = meshes().fromField(*field, 70.0 / 256.0);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    std::printf("ball and star, 256 cells: %.2f s, %zu triangles\n", took.count(),
                made.body.triangleCount());
    CHECK_FALSE(made.coarser);
    CHECK(took.count() < 5.0 * fission::test::kTimeFactor);
}
#endif

// The measurements of docs/spikes/weich-verschmelzen.md. Not part of a normal run:
//   fission_unit_tests "[.timing]"
TEST_CASE("field: how long it takes", "[.timing]") {
    using Clock = std::chrono::steady_clock;
    const auto since = [](Clock::time_point t) {
        return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
    };
    const auto star = soupOf(exact().makePrimitive(kStar, {}));
    const auto sphere = soupOf(exact().makePrimitive(SphereSpec{10}, {0, 0, -4}));
    // A figure of six parts: body, head, two arms, two legs.
    const std::vector<std::pair<double, Point3d>> parts{{14, {0, 0, 24}},  {10, {0, 0, 45}},
                                                        {6, {-17, 0, 30}}, {6, {17, 0, 30}},
                                                        {7, {-8, 0, 7}},   {7, {8, 0, 7}}};
    std::vector<FieldPtr> figure;
    std::vector<FieldPtr> figureMesh;
    for (const auto& [radius, at] : parts) {
        figure.push_back(ball(radius, at));
        figureMesh.push_back(meshField(
            soupOf(exact().makePrimitive(SphereSpec{radius}, {at.x, at.y, at.z - radius}))));
    }
    // About a million triangles: a ball cut out of a field.
    const TriangleSoup big = meshes().triangles(meshes().fromField(*ball(35, {}), 0.24).body);
    auto start = Clock::now();
    const FieldPtr bigField = meshField(big);
    std::printf("mesh of %zu triangles: tree %.0f ms\n", big.indices.size() / 3, since(start));

    const std::vector<std::pair<std::string, FieldPtr>> cases{
        {"star+ball, formulas", christmasStar(4)},
        {"star+ball, meshes", smoothUnion({meshField(star), meshField(sphere)}, 4)},
        {"figure, formulas", smoothUnion(figure, 4)},
        {"figure, meshes", smoothUnion(figureMesh, 4)},
        {"million triangles+ball", smoothUnion({bigField, ball(15, {0, 0, 35})}, 4)}};
    for (const auto& [name, field] : cases) {
        const Bounds box = field->bounds();
        const double size =
            std::max({box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z});
        for (const double cells : {64.0, 128.0, 256.0}) {
            const double h = size / cells;
            const auto n = [&](double from, double to) {
                return static_cast<std::size_t>(std::ceil((to - from) / h)) + 4;
            };
            const FieldGrid grid{{box.min.x - 1.5 * h, box.min.y - 1.5 * h, box.min.z - 1.5 * h},
                                 {h, h, h},
                                 n(box.min.x, box.max.x),
                                 n(box.min.y, box.max.y),
                                 n(box.min.z, box.max.z)};
            double took[2] = {1e300, 1e300};
            double whole = 1e300;
            FieldBody made;
            for (int round = 0; round < 3; ++round) {
                for (const unsigned threads : {1U, 0U}) {
                    start = Clock::now();
                    const auto values = sampleField(*field, grid, threads);
                    double& best = took[threads == 0 ? 1 : 0];
                    best = std::min(best, since(start));
                }
                start = Clock::now();
                made = meshes().fromField(*field, h);
                whole = std::min(whole, since(start));
            }
            std::printf("%-24s %3.0f cells h=%.3f points=%.1fM | field 1 thread %6.0f ms, all "
                        "%6.0f ms | whole %6.0f ms, %zu triangles%s\n",
                        name.c_str(), cells, h, static_cast<double>(grid.points()) / 1e6, took[0],
                        took[1], whole, made.body.triangleCount(),
                        made.coarser ? " (coarser)" : "");
            std::fflush(stdout);
        }
    }
    // How close the mesh comes to the surface: on a smooth shape and on one with edges.
    for (const auto& [name, field] : {std::pair<std::string, FieldPtr>{"ball", ball(10, {})},
                                      {"box", boxField(20, 20, 20, {})}}) {
        for (const double h : {0.4, 0.2, 0.1}) {
            const TriangleSoup soup = meshes().triangles(meshes().fromField(*field, h).body);
            double corner = 0.0;
            double middle = 0.0;
            for (std::size_t i = 0; i < soup.indices.size(); i += 3) {
                const Point3d& a = soup.positions[soup.indices[i]];
                const Point3d& b = soup.positions[soup.indices[i + 1]];
                const Point3d& c = soup.positions[soup.indices[i + 2]];
                corner = std::max(corner, std::abs(field->distance(a)));
                middle = std::max(
                    middle, std::abs(field->distance({(a.x + b.x + c.x) / 3, (a.y + b.y + c.y) / 3,
                                                      (a.z + b.z + c.z) / 3})));
            }
            std::printf("%s h=%.1f: points %.4f mm, middles of triangles %.4f mm off\n",
                        name.c_str(), h, corner, middle);
        }
    }
}
