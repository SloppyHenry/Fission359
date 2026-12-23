// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Whether a body can be printed in the vase mode of a slicer (AP-5.11).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>

#include "fission/analysis/vase_mode.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission;
using analysis::VaseModeProblem;

namespace {

void add(geo::TriangleMesh& all, const geo::TriangleMesh& more, float x, float y, float z,
         bool insideOut = false) {
    const auto first = static_cast<std::uint32_t>(all.positions.size());
    for (geo::Point3f p : more.positions) {
        all.positions.push_back({p.x + x, p.y + y, p.z + z});
    }
    for (std::size_t t = 0; t < more.triangleCount(); ++t) {
        const std::uint32_t* corner = &more.indices[3 * t];
        all.indices.push_back(first + corner[0]);
        all.indices.push_back(first + corner[insideOut ? 2 : 1]);
        all.indices.push_back(first + corner[insideOut ? 1 : 2]);
        all.faceIds.push_back(more.faceIds[t]);
    }
}

geo::TriangleMesh box(double x, double y, double z) {
    const auto kernel = geo::occt::makeKernel();
    return kernel->tessellate(kernel->makeBox(x, y, z, {0, 0, 0}, 0.0).solid, {0.01, 0.1});
}

} // namespace

TEST_CASE("vase mode: one outline from the foot to the top", "[analysis][vasemode]") {
    CHECK(analysis::checkVaseMode({}).fits());
    CHECK(analysis::checkVaseMode(box(20, 20, 50)).fits());
}

TEST_CASE("vase mode: what stands inside, beside or flat is found", "[analysis][vasemode]") {
    geo::TriangleMesh hollow = box(40, 40, 50);
    add(hollow, box(20, 20, 30), 10, 10, 10, true);
    const auto inside = analysis::checkVaseMode(hollow);
    CHECK(inside.problem == VaseModeProblem::inside);
    CHECK(inside.height == Approx(10.0).margin(1.0));

    geo::TriangleMesh two = box(10, 10, 50);
    add(two, box(10, 10, 50), 20, 0, 0);
    CHECK(analysis::checkVaseMode(two).problem == VaseModeProblem::islands);

    geo::TriangleMesh step = box(40, 40, 20);
    add(step, box(10, 10, 20), 15, 15, 20);
    const auto roof = analysis::checkVaseMode(step);
    CHECK(roof.problem == VaseModeProblem::flatRoof);
    CHECK(roof.height == Approx(20.0).margin(0.01));
}
