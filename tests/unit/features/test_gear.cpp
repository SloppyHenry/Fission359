// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The gear generator (AP-4.8c): pitch circle and tooth shape against the formulas, two gears that
// turn in each other, and the property test of all generators.

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <set>
#include <string>
#include <utility>

#include "fission/core/document.h"
#include "fission/core/generator.h"
#include "fission/core/recompute.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/mesh_body.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/pattern.h"

#include "generator_checks.h"

using Catch::Approx;
using namespace fission;

namespace {

constexpr double kPi = std::numbers::pi;

class Workshop {
public:
    Workshop() { features::registerBuiltinFeatures(registry_); }

    const geo::GeometryKernel& kernel() const { return *kernel_; }
    const geo::MeshKernel& meshes() const { return *meshKernel_; }

    core::BodyResult gear(const std::map<std::string, double>& values) const {
        core::Document document;
        core::FeatureDraft draft = core::defaultDraft(*registry_.find("gear"));
        for (const auto& [name, value] : values) {
            draft.params[name].expression = std::to_string(value);
        }
        document.addFeature(std::move(draft));
        core::RecomputeCache cache;
        const auto result = core::recompute(document, registry_, *kernel_, cache);
        REQUIRE(result);
        const auto& issue = result->features.front().issue;
        INFO((issue ? issue->subject + " " + issue->detail : std::string()));
        REQUIRE_FALSE(issue);
        return result->bodies.begin()->second;
    }

    geo::MeshBody mesh(const core::BodyResult& body) const {
        return meshKernel_->fromTriangles(kernel_->triangles(body.solid, {0.005, 0.2}));
    }

    /// How wide the first tooth (it points along +y) is at the distance `radius`, measured on the
    /// body itself: along the arc.
    double toothAt(const core::BodyResult& body, double radius) const {
        const geo::TriangleSoup soup = kernel_->triangles(body.solid, {0.001, 0.05});
        // The outline: edges of the bottom that only one of its triangles has.
        std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
        const auto low = [&](std::size_t i) {
            return std::abs(soup.positions[soup.indices[i]].z) < 1e-9;
        };
        for (std::size_t t = 0; t + 2 < soup.indices.size(); t += 3) {
            if (low(t) && low(t + 1) && low(t + 2)) {
                for (std::size_t k = 0; k < 3; ++k) {
                    ++edges[std::minmax(std::uint32_t{soup.indices[t + k]},
                                        std::uint32_t{soup.indices[t + (k + 1) % 3]})];
                }
            }
        }
        double best = 0.0;
        for (const auto& [edge, count] : edges) {
            const geo::Point3d& a = soup.positions[edge.first];
            const geo::Point3d& b = soup.positions[edge.second];
            const double ra = std::hypot(a.x, a.y);
            const double rb = std::hypot(b.x, b.y);
            if (count != 1 || a.y <= 0.0 || b.y <= 0.0 || (ra - radius) * (rb - radius) > 0.0 ||
                ra == rb) {
                continue;
            }
            const double part = (radius - ra) / (rb - ra);
            const double angle = std::atan2(a.x + part * (b.x - a.x), a.y + part * (b.y - a.y));
            if (angle > 0.0 && (best == 0.0 || angle < best)) {
                best = angle;
            }
        }
        return 2.0 * best * radius;
    }

private:
    core::FeatureRegistry registry_;
    std::shared_ptr<const geo::GeometryKernel> kernel_ = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshKernel_ = geo::mesh::makeMeshKernel();
};

} // namespace

TEST_CASE("gear: the pitch circle is module times teeth") {
    const Workshop shop;
    core::FeatureRegistry registry;
    features::registerBuiltinFeatures(registry);
    const core::FeatureType& type = *registry.find("gear");
    for (const auto& [module, teeth] :
         {std::pair{1.0, 20}, {2.0, 12}, {0.5, 40}, {1.5, 31}, {3.0, 25}}) {
        CAPTURE(module, teeth);
        core::ResolvedParams params = dynamic_cast<const core::GeneratorType&>(type).defaults();
        params.at("module").value = module;
        params.at("teeth").value = teeth;
        const double pitch = module * teeth;
        CHECK(type.describe(params).values.at(2).value == pitch);

        // On the pitch circle, and only there, tooth and gap are equally wide (without play).
        const auto body = shop.gear({{"module", module}, {"teeth", teeth}, {"clearance", 0}});
        CHECK(shop.toothAt(body, pitch / 2.0) == Approx(kPi * module / 2.0).margin(0.005));
        CHECK(shop.toothAt(body, pitch / 2.0 + 0.3 * module) < 0.95 * kPi * module / 2.0);
        // The involute further out: s = 2 r (pi/(2z) + inv 20 - inv a), cos a = r_base / r.
        const double r = pitch / 2.0 + 0.5 * module;
        const double a20 = 20.0 * kPi / 180.0;
        const double a = std::acos(pitch / 2.0 * std::cos(a20) / r);
        const auto inv = [](double angle) { return std::tan(angle) - angle; };
        CHECK(shop.toothAt(body, r) ==
              Approx(2.0 * r * (kPi / (2.0 * teeth) + inv(a20) - inv(a))).margin(0.005));
        // The tips stand one module above it; only very small ones are cut lower (0.45 mm wide).
        const double top = shop.kernel().measure(body.solid).boxMax.y;
        if (module >= 1.0) {
            CHECK(top == Approx(pitch / 2.0 + module).margin(1e-5));
        } else {
            CHECK(top < pitch / 2.0 + module);
            CHECK(shop.toothAt(body, top - 0.005) == Approx(0.45).margin(0.02));
        }
    }
}

TEST_CASE("gear: faces, bore and hub") {
    const Workshop shop;
    const auto plain = shop.gear({});
    const geo::SolidReport report = shop.kernel().measure(plain.solid);
    CHECK(report.faces == 14 * 20 + 3);
    CHECK(plain.faces.size() == 283);
    const auto solid = shop.gear({{"bore", 0}});
    CHECK(shop.kernel().measure(solid.solid).volume - report.volume ==
          Approx(kPi * 2.5 * 2.5 * 6.0).epsilon(1e-6));
    const auto hub = shop.gear({{"hubHeight", 4}, {"hubDiameter", 10}});
    const geo::SolidReport withHub = shop.kernel().measure(hub.solid);
    CHECK(withHub.volume - report.volume == Approx(kPi * (25.0 - 6.25) * 4.0).epsilon(1e-6));
    CHECK(withHub.boxMax.z == Approx(10.0).margin(1e-6));
    CHECK(withHub.faces == 14 * 20 + 5);
    std::set<std::string> roles;
    for (const core::BodyFace& face : hub.faces) {
        roles.insert(face.name);
    }
    for (const char* role : {"bottom", "top", "bore", "hub", "hubTop", "tooth1Right1", "gap20"}) {
        CAPTURE(role);
        CHECK(std::any_of(roles.begin(), roles.end(), [&](const std::string& name) {
            return name == role || name.ends_with(std::string("/") + role);
        }));
    }
}

TEST_CASE("gear: two gears at the right distance turn in each other without touching") {
    const Workshop shop;
    struct Pair {
        double module;
        int driver;
        int wheel;
    };
    // With few teeth (undercut), with the smallest module and with a large wheel.
    for (const Pair& pair : {Pair{1.0, 20, 20}, Pair{2.0, 8, 30}, Pair{1.5, 8, 8},
                             Pair{0.5, 12, 40}, Pair{1.0, 17, 60}}) {
        CAPTURE(pair.module, pair.driver, pair.wheel);
        const geo::MeshBody driver = shop.mesh(shop.gear(
            {{"module", pair.module}, {"teeth", pair.driver}, {"bore", 0}, {"height", 2}}));
        const geo::MeshBody wheel = shop.mesh(shop.gear(
            {{"module", pair.module}, {"teeth", pair.wheel}, {"bore", 0}, {"height", 2}}));
        const double distance = pair.module * (pair.driver + pair.wheel) / 2.0;
        const auto turned = [&](const geo::MeshBody& body, double angle, double y) {
            geo::Transform3 move;
            move.r[0][0] = move.r[1][1] = std::cos(angle);
            move.r[0][1] = -std::sin(angle);
            move.r[1][0] = std::sin(angle);
            move.t = {0.0, y, 0.0};
            return shop.meshes().transformed(body, move);
        };
        // What both take up at once, with the driver turned by `turn` (part of a tooth) and the
        // wheel turned along, plus `extra` radians.
        const auto overlap = [&](double turn, double extra) {
            const double angle = turn * 2.0 * kPi / pair.driver;
            // A tooth of the driver points at the wheel; there the wheel needs a gap.
            const double facing = kPi + kPi / pair.wheel;
            const geo::MeshBody a = turned(driver, angle, 0.0);
            const geo::MeshBody b =
                turned(wheel, facing - angle * pair.driver / pair.wheel + extra, distance);
            try {
                return shop.meshes()
                    .report(shop.meshes().boolean(geo::BooleanOp::intersect, a, b))
                    .volume;
            } catch (const geo::GeometryError&) {
                return 0.0; // nothing in common
            }
        };
        for (int step = 0; step < 6; ++step) {
            CAPTURE(step);
            CHECK(overlap(step / 6.0, 0.0) < 1e-6);
            // They do reach each other: turned by more than the play they collide, both ways.
            const double play = 0.25 / (pair.module * pair.wheel / 2.0);
            CHECK(overlap(step / 6.0, play) > 1e-6);
            CHECK(overlap(step / 6.0, -play) > 1e-6);
        }
    }
}

// A gear of a hundred teeth has 1400 faces: the hundred gears in four parts, side by side.
TEST_CASE("gear: every gear inside the limits can be printed (1 of 4)", "[property]") {
    tests::checkGenerator("gear", 0, 4);
}

TEST_CASE("gear: every gear inside the limits can be printed (2 of 4)", "[property]") {
    tests::checkGenerator("gear", 1, 4);
}

TEST_CASE("gear: every gear inside the limits can be printed (3 of 4)", "[property]") {
    tests::checkGenerator("gear", 2, 4);
}

TEST_CASE("gear: every gear inside the limits can be printed (4 of 4)", "[property]") {
    tests::checkGenerator("gear", 3, 4);
}
