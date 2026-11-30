// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// The naming scenarios with the real steps "fillet" and "chamfer" (AP-2.5): they hold the
// reference themselves, so what is judged is the body they make. The right answer comes from the
// geometry of the body without the step: where the edge between two sides is, and where the new
// face on that edge then has to be. A rounding on any other edge is a silent mistake (rule 6).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

#include "judge.h"

using namespace fission::core;
using namespace fission::test;
using Catch::Approx;
namespace geo = fission::geo;

namespace {

constexpr double kPi = std::numbers::pi;
constexpr double kSize = 2.0;

struct Side {
    const char* role;
    geo::Point3d normal;
};
const std::vector<Side> kSides{{"top", {0, 0, 1}},   {"bottom", {0, 0, -1}}, {"left", {-1, 0, 0}},
                               {"right", {1, 0, 0}}, {"front", {0, -1, 0}},  {"back", {0, 1, 0}}};

geo::Point3d normalOf(const std::string& role) {
    return std::find_if(kSides.begin(), kSides.end(),
                        [&](const Side& side) { return role == side.role; })
        ->normal;
}

std::string edgeName(const std::string& a, const std::string& b) {
    std::string first = "F1/box/" + a;
    std::string second = "F1/box/" + b;
    if (second < first) {
        std::swap(first, second);
    }
    return "edge[" + first + "|" + second + "]";
}

/// A box (or a box with a second body subtracted) with one rounding or bevel on the edge
/// between the sides `a` and `b`.
struct Blended {
    RefWorld world;
    FeatureId plate;
    FeatureId target; ///< The step whose body is blended.
    FeatureId tool;   ///< The second box of a cut.
    FeatureId blend;
    std::string type;
    std::string a;
    std::string b;
    double turn = 0.0;

    Blended(std::string blendType, std::string sideA, std::string sideB, bool withCut = false)
        : type(std::move(blendType)), a(std::move(sideA)), b(std::move(sideB)) {
        plate = world.plate("40", "30", "10");
        target = plate;
        if (withCut) {
            // A tunnel along y in the middle, first clear of the top and the bottom edges.
            tool = world.add(
                "box", {{"width", "10"}, {"depth", "60"}, {"height", "3"}, {"x", "0"}, {"z", "3"}});
            target = world.add("combine", {}, {world.bodyOf(plate), world.bodyOf(tool)},
                               {{"mode", "subtract"}});
        }
        const RecomputeResult first = world.run();
        FeatureDraft draft = defaultDraft(*world.registry.find(type));
        draft.inputs = {world.bodyOf(target)};
        draft.refs["edges"] = {world.pick(first, target, ElementKind::edge, edgeName(a, b))};
        draft.params.at(type == "fillet" ? "radius" : "distance").expression = "2";
        blend = *world.document.addFeature(std::move(draft));
        REQUIRE(world.run().state(blend)->status == FeatureStatus::ok);
    }

    /// Recalculates without the blend, then with it, and says how the blend did.
    Verdict verdict() {
        REQUIRE(world.document.setFeatureSuppressed(blend, true));
        const RecomputeResult without = world.run();
        const BodyLooks before = world.looksOf(without, target);
        const Truth truth =
            edgesBetween(before, turnedAboutZ(normalOf(a), turn), turnedAboutZ(normalOf(b), turn));
        REQUIRE(world.document.setFeatureSuppressed(blend, false));
        const RecomputeResult with = world.run();
        applyHealedRefs(world.document, with);
        const FeatureState* state = with.state(blend);
        REQUIRE(state != nullptr);
        if (state->status == FeatureStatus::warning) {
            REQUIRE(state->issue->code == FeatureIssueCode::referenceNeedsHelp);
            return truth.size() == 1 ? Verdict::helpMinus : Verdict::helpPlus;
        }
        INFO("status " << static_cast<int>(state->status));
        REQUIRE(state->status == FeatureStatus::ok);
        if (truth.size() != 1) {
            return Verdict::silentlyWrong; // there is no one edge, yet something was blended
        }
        const auto edge = std::find_if(before.edges.begin(), before.edges.end(),
                                       [&](const NamedLook& e) { return e.id == truth.front(); });
        // The new face sits on that edge: its middle lies from the middle of the edge towards
        // both sides, by half the size (bevel) or by r (1 - 2 / pi) (quarter circle).
        const double step = type == "fillet" ? kSize * (1.0 - 2.0 / kPi) : kSize / 2.0;
        const geo::Point3d na = turnedAboutZ(normalOf(a), turn);
        const geo::Point3d nb = turnedAboutZ(normalOf(b), turn);
        const geo::Point3d expected{edge->look.centroid.x - step * (na.x + nb.x),
                                    edge->look.centroid.y - step * (na.y + nb.y),
                                    edge->look.centroid.z - step * (na.z + nb.z)};
        const BodyLooks after = world.looksOf(with, blend);
        int onEdge = 0;
        for (const NamedLook& face : after.faces) {
            const geo::Point3d& c = face.look.centroid;
            if (std::hypot(c.x - expected.x, c.y - expected.y, c.z - expected.z) < 1e-4) {
                ++onEdge;
            }
        }
        const bool right = onEdge == 1 && after.faces.size() == before.faces.size() + 1;
        return right ? Verdict::correct : Verdict::silentlyWrong;
    }
};

struct Group {
    Tally tally;
    ~Group() { report("blend-scenarios", tally); }
};

void expectFound(Group& group, Blended& model, const std::string& what) {
    INFO(what);
    const Verdict verdict = model.verdict();
    group.tally.add(verdict);
    CHECK(verdict == Verdict::correct);
}

void expectHelp(Group& group, Blended& model, const std::string& what) {
    INFO(what);
    const Verdict verdict = model.verdict();
    group.tally.add(verdict);
    CHECK(verdict == Verdict::helpPlus);
}

const std::vector<std::pair<const char*, const char*>> kEdges{
    {"top", "right"}, {"top", "front"}, {"bottom", "left"}, {"front", "right"}};

} // namespace

TEST_CASE("naming-product: a rounding stays on its edge when the box changes size",
          "[naming-product][blend]") {
    Group group;
    const std::vector<std::pair<const char*, const char*>> changes{
        {"height", "25"}, {"width", "70"}, {"depth", "12"}, {"height", "5"}};
    for (const char* type : {"fillet", "chamfer"}) {
        for (const auto& [a, b] : kEdges) {
            for (const auto& [what, value] : changes) {
                Blended model(type, a, b);
                REQUIRE(model.world.document.setFeatureValue(model.plate, what, value));
                expectFound(group, model,
                            std::string(type) + " " + a + "/" + b + ", " + what + " " + value);
            }
        }
    }
}

TEST_CASE("naming-product: a rounding follows a box that is moved, turned or preceded",
          "[naming-product][blend]") {
    Group group;
    for (const char* type : {"fillet", "chamfer"}) {
        Blended moved(type, "top", "front");
        REQUIRE(moved.world.document.setFeatureValue(moved.plate, "x", "50"));
        expectFound(group, moved, std::string(type) + " moved");

        for (const double turn : {90.0, 180.0, 37.0}) {
            Blended turned(type, "front", "right");
            turned.turn = turn;
            REQUIRE(
                turned.world.document.setFeatureValue(turned.plate, "rotZ", std::to_string(turn)));
            expectFound(group, turned,
                        std::string(type) + " turned by " + std::to_string(int(turn)));
        }

        Blended preceded(type, "top", "front");
        FeatureDraft draft = defaultDraft(*preceded.world.registry.find("cylinder"));
        REQUIRE(preceded.world.document.addFeature(std::move(draft), 0).has_value());
        expectFound(group, preceded, std::string(type) + " with a step before it");
    }
}

TEST_CASE("naming-product: a rounding whose edge is gone needs help",
          "[naming-product][blend][evil]") {
    Group group;
    for (const char* type : {"fillet", "chamfer"}) {
        // The tunnel grows through the top and cuts the edge in two.
        Blended cut(type, "top", "front", true);
        REQUIRE(cut.world.document.setFeatureValue(cut.tool, "height", "20"));
        expectHelp(group, cut, std::string(type) + ": edge cut in two");

        // The tool takes the whole edge away: it moves to the front and gets as wide as the box.
        Blended gone(type, "top", "front", true);
        for (const auto& [name, value] : std::vector<std::pair<const char*, const char*>>{
                 {"width", "60"}, {"depth", "10"}, {"height", "20"}, {"y", "-15"}, {"z", "5"}}) {
            REQUIRE(gone.world.document.setFeatureValue(gone.tool, name, value));
        }
        // The step where the edge was now has two edges between a face looking up and one looking
        // to the front: neither may be taken without asking.
        expectHelp(group, gone, std::string(type) + ": edge cut away");

        // An edge that was never cut is still found.
        Blended other(type, "bottom", "front", true);
        REQUIRE(other.world.document.setFeatureValue(other.tool, "height", "20"));
        expectFound(group, other, std::string(type) + ": the other edge");
    }
}

// Chains of random changes of the box: after each one the rounding must sit on the same edge or
// ask for help; with these changes there is always one right edge. Fixed seeds (own generator,
// see test_random.cpp).
TEST_CASE("naming-product: random changes under a rounding", "[naming-product][blend][random]") {
    Group group;
    std::uint64_t state = 0x9E3779B97F4A7C15ull;
    const auto between = [&](int low, int high) {
        state ^= state >> 12;
        state ^= state << 25;
        state ^= state >> 27;
        const std::uint64_t drawn = state * 0x2545F4914F6CDD1Dull;
        return low + static_cast<int>(drawn % static_cast<std::uint64_t>(high - low + 1));
    };
    for (const auto& [a, b] : kEdges) {
        Blended model(between(0, 1) == 0 ? "fillet" : "chamfer", a, b);
        for (int step = 0; step < 8; ++step) {
            std::string what;
            std::string value;
            switch (between(0, 4)) {
            case 0:
                what = "width";
                value = std::to_string(between(8, 80));
                break;
            case 1:
                what = "depth";
                value = std::to_string(between(8, 80));
                break;
            case 2:
                what = "height";
                value = std::to_string(between(6, 40));
                break;
            case 3:
                what = "x";
                value = std::to_string(between(-60, 60));
                break;
            default:
                what = "rotZ";
                model.turn = between(0, 11) * 30.0;
                value = std::to_string(model.turn);
                break;
            }
            REQUIRE(model.world.document.setFeatureValue(model.plate, what, value));
            expectFound(group, model,
                        std::string(a) + "/" + b + " step " + std::to_string(step) + ": " + what +
                            " " + value);
        }
    }
}
