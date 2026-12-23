// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Print check core (AP-3.2a): golden tests on small test bodies.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <numbers>

#include "fission/analysis/printcheck.h"

#include "../time_budget.h"

using namespace fission::analysis;
using fission::geo::Point3f;
using fission::geo::TriangleMesh;

namespace {

void addTri(TriangleMesh& m, Point3f a, Point3f b, Point3f c) {
    const auto base = static_cast<std::uint32_t>(m.positions.size());
    m.positions.insert(m.positions.end(), {a, b, c});
    m.normals.resize(m.positions.size());
    for (std::uint32_t k = 0; k < 3; ++k)
        m.indices.push_back(base + k);
    m.faceIds.push_back(1);
}

void addQuad(TriangleMesh& m, Point3f a, Point3f b, Point3f c, Point3f d) {
    addTri(m, a, b, c);
    addTri(m, a, c, d);
}

// A box, counter-clockwise from outside; `skipTop` leaves a hole.
void addBox(TriangleMesh& m, float x0, float y0, float z0, float x1, float y1, float z1,
            bool skipTop = false) {
    const Point3f p000{x0, y0, z0}, p100{x1, y0, z0}, p110{x1, y1, z0}, p010{x0, y1, z0};
    const Point3f p001{x0, y0, z1}, p101{x1, y0, z1}, p111{x1, y1, z1}, p011{x0, y1, z1};
    addQuad(m, p000, p010, p110, p100); // bottom
    if (!skipTop)
        addQuad(m, p001, p101, p111, p011);
    addQuad(m, p000, p100, p101, p001); // front
    addQuad(m, p100, p110, p111, p101); // right
    addQuad(m, p110, p010, p011, p111); // back
    addQuad(m, p010, p000, p001, p011); // left
}

const Finding* find(const PrintReport& r, FindingCode c) {
    for (const auto& f : r.findings)
        if (f.code == c)
            return &f;
    return nullptr;
}

PrintReport run(const TriangleMesh& m, PrintLimits l = {}) {
    auto r = checkPrintability(m, l);
    REQUIRE(r);
    return *r;
}

} // namespace

TEST_CASE("printcheck: a solid cube on the bed is green", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 20);
    const auto r = run(m);
    CHECK(r.traffic == Traffic::green);
    CHECK(r.findings.empty());
    CHECK(r.wallThickness[2] == 20.0F * 1.0F); // a front triangle looks through 20 mm
}

TEST_CASE("printcheck: an open box is red with a gap", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 20, true);
    const auto r = run(m);
    CHECK(r.traffic == Traffic::red);
    const auto* f = find(r, FindingCode::openMesh);
    REQUIRE(f);
    CHECK(f->count == 4);
}

TEST_CASE("printcheck: two bodies that cut through each other", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 20);
    addBox(m, 9, 11, 12, 30, 31, 29);
    const auto r = run(m);
    CHECK(r.traffic == Traffic::red);
    CHECK(find(r, FindingCode::selfIntersect));
    CHECK_FALSE(find(r, FindingCode::openMesh));
}

TEST_CASE("printcheck: bodies that only touch face to face are fine", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 10);
    addBox(m, 20, 0, 0, 40, 20, 10);
    const auto r = run(m);
    CHECK_FALSE(find(r, FindingCode::selfIntersect));
}

TEST_CASE("printcheck: two bodies that meet edge to edge are not manifold",
          "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 10, 10, 10);
    addBox(m, 10, 10, 0, 20, 20, 10);
    const auto r = run(m);
    CHECK(r.traffic == Traffic::red);
    CHECK(find(r, FindingCode::nonManifold));
}

TEST_CASE("printcheck: wall thickness decides the colour", "[analysis][printcheck]") {
    const PrintLimits l; // nozzle 0.4, minWall 0.8
    SECTION("0.3 mm plate: red") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 20, 20, 0.3F);
        const auto r = run(m, l);
        const auto* f = find(r, FindingCode::thinWall);
        REQUIRE(f);
        CHECK(f->value == Catch::Approx(0.3).margin(1e-4));
        CHECK(f->severity == Severity::error);
        CHECK(r.traffic == Traffic::red);
    }
    SECTION("0.6 mm plate: yellow") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 20, 20, 0.6F);
        const auto r = run(m, l);
        const auto* f = find(r, FindingCode::thinWall);
        REQUIRE(f);
        CHECK(f->severity == Severity::warning);
        CHECK(r.traffic == Traffic::yellow);
    }
    SECTION("a wall as thin as the nozzle: red, whatever the last digit says") {
        for (const float wall : {0.3999F, 0.4F, 0.4001F}) {
            TriangleMesh m;
            addBox(m, 0, 0, 0, 20, 20, wall);
            const auto r = run(m, l);
            const auto* f = find(r, FindingCode::thinWall);
            REQUIRE(f);
            CHECK(f->severity == Severity::error);
        }
    }
    SECTION("a wall of the safe thickness: green, whatever the last digit says") {
        for (const float wall : {0.7999F, 0.8F, 0.8001F}) {
            TriangleMesh m;
            addBox(m, 0, 0, 0, 20, 20, wall);
            CHECK(run(m, l).traffic == Traffic::green);
        }
    }
    SECTION("the classes of the heat map have the same limits") {
        using fission::analysis::wallClass;
        using fission::analysis::WallClass;
        CHECK(wallClass(-1.0, l) == WallClass::none);
        CHECK(wallClass(0.3, l) == WallClass::tooThin);
        CHECK(wallClass(0.4, l) == WallClass::tooThin);
        CHECK(wallClass(0.6, l) == WallClass::thin);
        CHECK(wallClass(0.8, l) == WallClass::good);
        CHECK(wallClass(1.6, l) == WallClass::thick);
        PrintLimits fine = l;
        fine.minWall = 0.4; // a printer trusted with one line
        CHECK(wallClass(0.4, fine) == WallClass::good);
        CHECK(wallClass(0.3, fine) == WallClass::tooThin);
    }
    SECTION("1.2 mm plate: green") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 20, 20, 1.2F);
        CHECK(run(m, l).traffic == Traffic::green);
    }
}

TEST_CASE("printcheck: a thin rib is a spike, a tiny nub a small detail",
          "[analysis][printcheck]") {
    const PrintLimits l;
    SECTION("rib 0.3 x 0.3 x 10") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 10, 0.3F, 0.3F);
        const auto r = run(m, l);
        CHECK(find(r, FindingCode::thinSpike));
    }
    SECTION("nub 0.3 x 0.3 x 1") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 1, 0.3F, 0.3F);
        const auto r = run(m, l);
        CHECK(find(r, FindingCode::tooSmallDetail));
    }
}

TEST_CASE("printcheck: overhangs", "[analysis][printcheck]") {
    // A wedge that gets wider upwards: the sides lean out by `lean` mm over 10 mm height.
    auto wedge = [](float lean) {
        TriangleMesh m;
        const float h = 10, w = 20;
        const Point3f a{lean, 0, 0}, b{w + lean, 0, 0}, c{w + lean, 20, 0}, d{lean, 20, 0};
        const Point3f e{0, 0, h}, f{w + 2 * lean, 0, h}, g{w + 2 * lean, 20, h}, i{0, 20, h};
        addQuad(m, a, d, c, b);
        addQuad(m, e, f, g, i);
        addQuad(m, a, b, f, e);
        addQuad(m, b, c, g, f);
        addQuad(m, c, d, i, g);
        addQuad(m, d, a, e, i);
        return m;
    };
    SECTION("leaning 17 mm over 10 mm height (60 degrees): overhang") {
        const auto r = run(wedge(17.0F));
        const auto* f = find(r, FindingCode::overhang);
        REQUIRE(f);
        CHECK(r.traffic == Traffic::yellow);
    }
    SECTION("leaning 5 mm (27 degrees): fine") {
        const auto r = run(wedge(5.0F));
        CHECK_FALSE(find(r, FindingCode::overhang));
        CHECK(r.traffic == Traffic::green);
    }
    SECTION("a flat underside over air is a bridge") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 5, 20, 20);
        addBox(m, 25, 0, 0, 30, 20, 20);
        addBox(m, 0, 0, 20, 30, 20, 25); // lintel, touching the posts
        const auto r = run(m);
        CHECK(find(r, FindingCode::bridge));
    }
}

TEST_CASE("printcheck: floating and bed", "[analysis][printcheck]") {
    SECTION("a box in the air") {
        TriangleMesh m;
        addBox(m, 0, 0, 5, 10, 10, 15);
        const auto r = run(m);
        const auto* f = find(r, FindingCode::floating);
        REQUIRE(f);
        CHECK(f->value == Catch::Approx(5.0));
        CHECK(r.traffic == Traffic::red);
    }
    SECTION("a box resting on another one is not floating") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 10, 10, 10);
        addBox(m, 20, 0, 0, 30, 10, 10);
        addBox(m, 20.0F, 0, 10, 30, 10, 20);
        CHECK_FALSE(find(run(m), FindingCode::floating));
    }
    SECTION("too large for the bed") {
        TriangleMesh m;
        addBox(m, 0, 0, 0, 300, 20, 20);
        const auto r = run(m);
        const auto* f = find(r, FindingCode::tooLargeForBed);
        REQUIRE(f);
        CHECK(f->value == Catch::Approx(44.0));
    }
    SECTION("under the bed") {
        TriangleMesh m;
        addBox(m, 0, 0, -3, 20, 20, 10);
        CHECK(find(run(m), FindingCode::belowBed));
    }
}

TEST_CASE("printcheck: cancelling gives nothing back", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 20);
    fission::core::CancelSource src;
    src.request_stop();
    CHECK_FALSE(checkPrintability(m, {}, src.token()));
}

TEST_CASE("printcheck: an empty mesh is green", "[analysis][printcheck]") {
    CHECK(run(TriangleMesh{}).traffic == Traffic::green);
}

#ifdef NDEBUG
TEST_CASE("printcheck: 500 000 triangles in under 2 seconds", "[analysis][printcheck][perf]") {
    // A sphere shell of 0.0 radius is not needed: a big grid-tessellated cube, 6 faces of n x n
    // x 2.
    const int n = 204; // 6 * 204 * 204 * 2 = 499 392 triangles
    TriangleMesh m;
    const float s = 100.0F / static_cast<float>(n);
    auto grid = [&](auto place) {
        for (int i = 0; i < n; ++i)
            for (int j = 0; j < n; ++j) {
                const auto fi = static_cast<float>(i), fj = static_cast<float>(j);
                addQuad(m, place(fi * s, fj * s), place((fi + 1) * s, fj * s),
                        place((fi + 1) * s, (fj + 1) * s), place(fi * s, (fj + 1) * s));
            }
    };
    grid([](float u, float v) { return Point3f{u, v, 0}; });
    grid([](float u, float v) { return Point3f{u, 100 - v, 100}; });
    grid([](float u, float v) { return Point3f{u, 0, v}; });
    grid([](float u, float v) { return Point3f{100 - u, 100, v}; });
    grid([](float u, float v) { return Point3f{0, 100 - u, v}; });
    grid([](float u, float v) { return Point3f{100, u, v}; });
    const auto t0 = std::chrono::steady_clock::now();
    const auto r = run(m);
    const auto ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    INFO("took " << ms << " ms");
    CHECK(ms < 2000.0 * fission::test::kTimeFactor);
}
#endif

TEST_CASE("printcheck: placement only skips the slow checks", "[analysis][printcheck]") {
    TriangleMesh m;
    addBox(m, 0, 0, 0, 20, 20, 0.3F); // thin plate: would be a thin wall
    addBox(m, 0, 0, 5, 10, 10, 15);   // floating box
    PrintLimits l;
    l.placementOnly = true;
    const auto r = run(m, l);
    CHECK(find(r, FindingCode::floating));
    CHECK_FALSE(find(r, FindingCode::thinWall));
}
