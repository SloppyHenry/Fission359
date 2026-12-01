// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Real metric threads (AP-2.7e): the round face read back, and bolt and nut threads cut with the
// thread tool, checked against the volume formula of the ISO 68-1 profile with clearance.
//
// A helical groove of profile width w(r) removes per unit length 2 pi / P * integral r w(r) dr
// (Pappus, exact for a whole number of turns). The threaded lengths below are whole pitches.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

#include "fission/geo/error.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;
const double kTan30 = std::tan(kPi / 6.0);

double depthOf(double pitch) {
    return 5.0 / 8.0 * std::sqrt(3.0) / 2.0 * pitch;
}

// integral over [a, b] of r * (w0 + k (r - r0)) dr
double moment(double a, double b, double w0, double k, double r0) {
    const auto f = [&](double r) { return (w0 - k * r0) * r * r / 2.0 + k * r * r * r / 3.0; };
    return f(b) - f(a);
}

geo::GeometryErrorCode codeOf(const geo::GeometryKernel& kernel, const geo::ThreadToolSpec& spec) {
    try {
        kernel.makeThreadTool(spec);
    } catch (const geo::GeometryError& error) {
        return error.code();
    }
    return geo::GeometryErrorCode::kernelFailure;
}

} // namespace

TEST_CASE("thread: the round face of a pin and of a hole", "[geometry][thread]") {
    const auto kernel = geo::occt::makeKernel();
    const geo::NamedSolid pin = kernel->makeCylinder(4.0, 20.0, {1.0, 2.0, 3.0});
    std::uint32_t wall = 0;
    for (const geo::NamedFace& face : pin.faces) {
        if (face.role == "side") {
            wall = face.faceId;
        }
    }
    REQUIRE(wall != 0);
    const geo::RoundFace round = kernel->roundFace(pin.solid, wall);
    CHECK(round.radius == Approx(4.0));
    CHECK(round.length == Approx(20.0));
    CHECK(round.outside);
    CHECK(std::abs(round.axis.z) == Approx(1.0));
    CHECK(round.base.x == Approx(1.0));
    CHECK(round.base.y == Approx(2.0));

    const geo::NamedSolid block = kernel->makeBox(20.0, 20.0, 10.0, {-10.0, -10.0, 0.0}, 0.0);
    const geo::NamedSolid hole = kernel->boolean(geo::BooleanOp::subtract, block,
                                                 {kernel->makeCylinder(3.3, 10.0, {})}, 0.0);
    bool found = false;
    for (std::uint32_t id = 1; id <= hole.faces.size(); ++id) {
        try {
            const geo::RoundFace inner = kernel->roundFace(hole.solid, id);
            CHECK(inner.radius == Approx(3.3));
            CHECK_FALSE(inner.outside);
            found = true;
        } catch (const geo::GeometryError& error) {
            CHECK(error.code() == geo::GeometryErrorCode::invalidInput);
        }
    }
    CHECK(found);
}

TEST_CASE("thread: an M8 bolt with 0.2 mm clearance matches the profile formula",
          "[geometry][thread]") {
    const auto kernel = geo::occt::makeKernel();
    const double length = 20.0; // 16 pitches
    const geo::NamedSolid pin = kernel->makeCylinder(4.0, length, {});
    geo::ThreadToolSpec spec;
    spec.base = {0, 0, 0};
    spec.axis = {0, 0, 1};
    spec.radius = 4.0;
    spec.length = length;
    spec.nominal = 8.0;
    spec.pitch = 1.25;
    spec.clearance = 0.2;
    spec.outside = true;
    const geo::NamedSolid tool = kernel->makeThreadTool(spec);
    const geo::NamedSolid bolt = kernel->boolean(geo::BooleanOp::subtract, pin, {tool}, 0.0);
    const geo::SolidReport report = kernel->measure(bolt.solid);

    const double p = spec.pitch;
    const double crest = 4.0 - 0.2;
    const double root = crest - depthOf(p);
    const double groove = 2.0 * kPi / p * length * moment(root, crest, p / 4.0, 2.0 * kTan30, root);
    const double expected = kPi * crest * crest * length - groove;
    CHECK(report.valid);
    CHECK(report.solids == 1);
    CHECK(report.volume == Approx(expected).epsilon(2e-3));
    CHECK(report.volume > kPi * root * root * length);
    CHECK(report.volume < kPi * crest * crest * length);
    CHECK(report.boxMax.x == Approx(crest).margin(1e-3));
    CHECK(report.boxMax.z == Approx(length).margin(1e-6));
}

TEST_CASE("thread: an M8 nut thread in a block matches the profile formula", "[geometry][thread]") {
    const auto kernel = geo::occt::makeKernel();
    const double length = 10.0; // 8 pitches
    const geo::NamedSolid block = kernel->makeBox(20.0, 20.0, length, {-10.0, -10.0, 0.0}, 0.0);
    const geo::NamedSolid drilled = kernel->boolean(geo::BooleanOp::subtract, block,
                                                    {kernel->makeCylinder(3.3, length, {})}, 0.0);
    geo::ThreadToolSpec spec;
    spec.radius = 3.3;
    spec.length = length;
    spec.nominal = 8.0;
    spec.pitch = 1.25;
    spec.clearance = 0.2;
    spec.outside = false;
    const geo::NamedSolid tool = kernel->makeThreadTool(spec);
    const geo::NamedSolid nut = kernel->boolean(geo::BooleanOp::subtract, drilled, {tool}, 0.0);
    const geo::SolidReport report = kernel->measure(nut.solid);

    const double p = spec.pitch;
    const double root = 4.0 + 0.2;
    const double crest = root - depthOf(p);
    // w(r) = P/8 + 2 tan30 (root - r) = (P/8 + 2 tan30 root) - 2 tan30 r
    const double groove =
        2.0 * kPi / p * length * moment(crest, root, p / 8.0, -2.0 * kTan30, root);
    const double expected = 400.0 * length - kPi * crest * crest * length - groove;
    CHECK(report.valid);
    CHECK(report.solids == 1);
    CHECK(report.volume == Approx(expected).epsilon(2e-3));
}

TEST_CASE("thread: sizes that do not fit are refused", "[geometry][thread]") {
    const auto kernel = geo::occt::makeKernel();
    geo::ThreadToolSpec spec;
    spec.pitch = 0.0;
    CHECK(codeOf(*kernel, spec) == geo::GeometryErrorCode::invalidInput);
    spec = {};
    spec.clearance = 1.0; // more than half the pitch
    CHECK(codeOf(*kernel, spec) == geo::GeometryErrorCode::invalidInput);
    spec = {};
    spec.outside = false;
    spec.radius = 5.0; // a hole wider than the thread
    CHECK(codeOf(*kernel, spec) == geo::GeometryErrorCode::invalidInput);
    spec = {};
    spec.axis = {0, 0, 0};
    CHECK(codeOf(*kernel, spec) == geo::GeometryErrorCode::invalidInput);
}

// For every length (also lengths that are no whole number of pitches) and both ways along the
// axis, the thread removes what the profile formula says: never a thread with its groove
// missing. The groove volume is exact for any length (the phase sweeps once round).
TEST_CASE("thread: every length cuts the full groove", "[geometry][thread]") {
    const auto kernel = geo::occt::makeKernel();
    const double p = 1.25;
    for (const double length : {5.0, 6.0, 7.3, 8.0, 9.0, 12.0}) {
        for (const bool outside : {false, true}) {
            for (const bool down : {false, true}) {
                INFO("length " << length << (outside ? " bolt" : " nut") << (down ? " down" : ""));
                geo::ThreadToolSpec spec;
                spec.radius = outside ? 4.0 : 3.4;
                spec.length = length;
                spec.outside = outside;
                if (down) {
                    spec.base = {0, 0, length};
                    spec.axis = {0, 0, -1};
                }
                const geo::NamedSolid stock =
                    outside ? kernel->makeCylinder(4.0, length, {})
                            : kernel->boolean(geo::BooleanOp::subtract,
                                              kernel->makeBox(16, 16, length, {-8, -8, 0}, 0.0),
                                              {kernel->makeCylinder(3.4, length, {})}, 0.0);
                const geo::NamedSolid cut = kernel->boolean(geo::BooleanOp::subtract, stock,
                                                            {kernel->makeThreadTool(spec)}, 0.0);
                const geo::SolidReport report = kernel->measure(cut.solid);
                CHECK(report.valid);
                double expected = 0.0;
                if (outside) {
                    const double crest = 3.8;
                    const double root = crest - depthOf(p);
                    expected =
                        kPi * crest * crest * length -
                        2.0 * kPi / p * length * moment(root, crest, p / 4.0, 2.0 * kTan30, root);
                } else {
                    const double root = 4.2;
                    const double crest = root - depthOf(p);
                    expected =
                        256.0 * length - kPi * crest * crest * length -
                        2.0 * kPi / p * length * moment(crest, root, p / 8.0, -2.0 * kTan30, root);
                }
                CHECK(report.volume == Approx(expected).epsilon(3e-3));
            }
        }
    }
}
