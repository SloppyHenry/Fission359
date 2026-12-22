// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The surface made from a distance field (AP-4.2, ADR-0016) against Manifold's LevelSet, which cuts
// the same grid into the same tetrahedra: volume, area, number of parts and number of holes.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

#include "fission/geo/field.h"

#include <manifold/manifold.h>

using Catch::Approx;
using namespace fission::geo;

namespace {

// The tips of the star are thinner than a cell. Both ways may leave gaps between the points of the
// grid there, but not the same ones: LevelSet moves points of the grid onto the surface (ADR-0016).
constexpr int kAnyHoles = -1;

} // namespace

TEST_CASE("the surface of a field is the one LevelSet finds", "[field]") {
    struct Case {
        const char* name;
        FieldPtr field;
        double cell;
        std::size_t parts;
        int holes;
        double share = 0.01; // how much volume and area may differ
    };
    const auto ball = [](double radius, double x, double z) {
        return primitiveField(SphereSpec{radius}, {x, 0, z - radius});
    };
    const std::vector<Case> cases{
        {"ball", ball(10, 0, 0), 0.6, 1, 0},
        {"torus", primitiveField(TorusSpec{12, 4}, {}), 0.6, 1, 1},
        {"ball and star",
         smoothUnion({primitiveField(StarSpec{8, 35, 17.5, 6}, {}), ball(10, 0, 6)}, 4), 0.9, 1,
         kAnyHoles},
        // Hardly thicker than a cell, and not on the grid.
        {"thin plate", boxField(30.1, 20.3, 0.83, {0.17, 0.05, 0.11}), 0.7, 1, 0, 0.02},
        {"two bodies", smoothUnion({ball(5, -8, 0), ball(6, 8, 0)}, 2), 0.5, 2, 0},
        {"cut",
         smoothSubtract({boxField(20, 20, 10, {-10, -10, -5}), cylinderField(4, 30, {0, 0, -15})},
                        2),
         0.5, 1, 1}};
    for (const Case& c : cases) {
        CAPTURE(c.name);
        const Bounds box = c.field->bounds();
        const auto count = [&](double from, double to) {
            return static_cast<std::size_t>(std::ceil((to - from) / c.cell)) + 4;
        };
        const double h = c.cell;
        const FieldGrid grid{{box.min.x - 1.5 * h, box.min.y - 1.5 * h, box.min.z - 1.5 * h},
                             {h, h, h},
                             count(box.min.x, box.max.x),
                             count(box.min.y, box.max.y),
                             count(box.min.z, box.max.z)};
        const FieldSurface made = fieldSurface(grid, sampleField(*c.field, grid), 5'000'000);
        manifold::MeshGL64 mesh;
        mesh.numProp = 3;
        for (const Point3d& p : made.soup.positions) {
            mesh.vertProperties.insert(mesh.vertProperties.end(), {p.x, p.y, p.z});
        }
        mesh.triVerts.assign(made.soup.indices.begin(), made.soup.indices.end());
        const manifold::Manifold ours(mesh); // as it is: nothing is merged or repaired first
        REQUIRE(ours.Status() == manifold::Manifold::Error::NoError);

        const auto end = [h](double from, std::size_t n) {
            return from + h * static_cast<double>(n - 1);
        };
        const auto probe = c.field->probe();
        const auto theirs = manifold::Manifold::LevelSet(
            [&](manifold::vec3 p) { return -probe->at({p.x, p.y, p.z}); },
            {{grid.origin.x, grid.origin.y, grid.origin.z},
             {end(grid.origin.x, grid.nx), end(grid.origin.y, grid.ny),
              end(grid.origin.z, grid.nz)}},
            h * (1.0 - 1e-7), 0, -1, false);
        REQUIRE(theirs.Status() == manifold::Manifold::Error::NoError);
        CHECK(ours.Volume() == Approx(theirs.Volume()).epsilon(c.share));
        CHECK(ours.SurfaceArea() == Approx(theirs.SurfaceArea()).epsilon(c.share));
        const auto parts = ours.Decompose();
        CHECK(parts.size() == c.parts);
        CHECK(theirs.Decompose().size() == c.parts);
        int holes = 0;
        for (const auto& part : parts) {
            holes += part.Genus();
        }
        if (c.holes != kAnyHoles) {
            CHECK(holes == c.holes);
            CHECK(theirs.Genus() == 1 - static_cast<int>(c.parts) + c.holes);
        }
    }
}
