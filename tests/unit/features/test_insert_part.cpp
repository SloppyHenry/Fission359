// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Putting a part of the library into a document (AP-5.3, ADR-0017).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <map>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/core/part.h"
#include "fission/core/recompute.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

struct World {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    RecomputeCache cache;

    World() { fission::features::registerBuiltinFeatures(registry); }

    RecomputeResult run(const Document& document) {
        auto result = recompute(document, registry, *kernel, cache);
        REQUIRE(result.has_value());
        return std::move(*result);
    }
    FeatureDraft draft(const char* type, const std::map<std::string, std::string>& values = {},
                       std::vector<BodyId> inputs = {}) const {
        FeatureDraft made = defaultDraft(*registry.find(type));
        for (const auto& [name, text] : values) {
            made.params.at(name).expression = text;
        }
        made.inputs = std::move(inputs);
        return made;
    }
    double volume(const RecomputeResult& result, const BodyId& body) const {
        return kernel->measure(result.bodies.at(body).solid).volume;
    }

    // A block with a measure, a formula, a rounded edge and a file: everything that has to be
    // given new names.
    Part part() {
        Part made;
        made.document = Document(99);
        Document& document = made.document;
        document.addParameter({"Size", "10", QuantityKind::length, ""});
        document.addParameter({"Half", "Size / 2", QuantityKind::length, ""});
        document.addFeature(
            draft("box", {{"width", "Size"}, {"depth", "Size"}, {"height", "Half"}}));
        const BodyId box = document.bodies().back().id;
        const RecomputeResult result = run(document);
        const BodyLooks looks = describeBody(result.bodies.at(box).faces,
                                             kernel->signatures(result.bodies.at(box).solid));
        FeatureDraft round = draft("fillet", {{"radius", "1"}}, {box});
        for (const NamedLook& edge : looks.edges) {
            if (std::abs(edge.look.direction.z) > 0.5) {
                round.refs["edges"].push_back({ElementKind::edge, edge.name, edge.look});
            }
        }
        REQUIRE(round.refs["edges"].size() == 4);
        document.addFeature(std::move(round));
        made.info.key = "test";
        made.info.version = 2;
        made.info.name = {{"de", "Klotz"}, {"en", "Block"}};
        made.info.license = "CC0-1.0";
        made.info.measures.push_back({"Size",
                                      {{"de", "Größe"}, {"en", "Size"}},
                                      {{"en", "How big"}},
                                      {4, 20, 0.5},
                                      "along",
                                      1});
        made.info.docks.push_back(
            {{PartDock::On::face, PartDock::On::tip}, {{"away", "0"}}, "middle"});
        return made;
    }
    PartTarget onTop(const History& history, const BodyId& body, const std::string& face) {
        const RecomputeResult result = run(history.document());
        const BodyResult& found = result.bodies.at(body);
        const BodyLooks looks = describeBody(found.faces, kernel->signatures(found.solid));
        std::vector<geo::NamedFace> names;
        PartTarget target;
        target.body = body;
        ResolvedRef ref;
        for (const NamedLook& look : looks.faces) {
            names.push_back({look.id, look.name});
            if (look.name == face) {
                target.ref = {ElementKind::face, look.name, look.look};
                ref = {ElementKind::face, look.name, look.id};
            }
        }
        target.frame = dockFrame(*kernel, found.solid, names, ref);
        return target;
    }
};

} // namespace

TEST_CASE("a part becomes ordinary steps in a group, as one step of the history", "[part]") {
    World world;
    const Part part = world.part();
    REQUIRE(partIsUsable(part));
    History history{Document(1)};
    // Eight other steps before it, so that the numbers of the part reach 9 and 10: the order of
    // the names in "edge[A|B]" is not the same as in the part.
    for (int i = 0; i < 8; ++i) {
        history.addFeature(
            world.draft("box", {{"width", "30"}, {"depth", "30"}, {"height", "10"}}));
    }
    history.execute(makeAddParameter({"größe", "77", QuantityKind::length, ""}));
    const Document before = history.document();
    const std::size_t position = history.position();
    const BodyId target = before.bodies().front().id;

    PartPlace place;
    place.target = world.onTop(history, target, "F1/box/top");
    const auto made = insertPart(history, world.registry, part, place, "de");
    REQUIRE(made);
    CHECK(history.position() == position + 1);
    CHECK(history.nextUndo()->key == "insertPart");

    const Document& document = history.document();
    CHECK(made->steps.size() == 4); // box, fillet, dock, combine
    const StepGroup* group = document.findGroup(made->group);
    REQUIRE(group != nullptr);
    CHECK(group->name == "Klotz");
    CHECK(group->part == "test");
    CHECK(group->partVersion == 2);
    CHECK(group->steps == made->steps);
    // The measure got a free name, its limits, and a size that fits the face (30 − 1, at most 20).
    CHECK(made->measures == std::vector<std::string>{"Größe2"});
    const Parameter* size = document.findParameter("Größe2");
    REQUIRE(size != nullptr);
    CHECK(size->expression == "20");
    CHECK(size->slider == SliderRange{4, 20, 0.5});
    CHECK(document.findParameter("Half")->expression == "Größe2 / 2");

    const RecomputeResult result = world.run(document);
    for (const FeatureState& state : result.features) {
        CHECK(state.status == FeatureStatus::ok);
    }
    const double corners = (4 - std::numbers::pi) * 1 * 1 * 10;
    CHECK(world.volume(result, made->body) == Approx(9000 + 20 * 20 * 10 - corners));

    const Document after = history.document();
    history.undo();
    CHECK(history.document().sameContentAs(before));
    history.redo();
    CHECK(history.document().sameContentAs(after));

    // A second time: names of its own, on the result of the first.
    place.target = world.onTop(history, made->body, "F1/box/bottom");
    const auto second = insertPart(history, world.registry, part, place, "en");
    REQUIRE(second);
    CHECK(second->measures == std::vector<std::string>{"Size"});
    CHECK(history.document().findParameter("Half2")->expression == "Size / 2");
    const RecomputeResult both = world.run(history.document());
    for (const FeatureState& state : both.features) {
        INFO(state.id.value << " " << (state.issue ? static_cast<int>(state.issue->code) : -1)
                            << " "
                            << (state.issue ? state.issue->subject + state.issue->detail
                                            : std::string()));
        CHECK(state.status == FeatureStatus::ok);
    }
}

TEST_CASE("a part without a place stands where it was put", "[part]") {
    World world;
    Part part = world.part();
    History history{Document(1)};
    PartPlace place;
    place.at = {12, -5, 0};
    const auto made = insertPart(history, world.registry, part, place, "de");
    REQUIRE(made);
    CHECK(made->steps.size() == 3);
    CHECK(history.document().findParameter("Größe")->expression == "10");
    const RecomputeResult result = world.run(history.document());
    const geo::Bounds box = world.kernel->exactBounds(result.bodies.at(made->body).solid);
    CHECK(box.min.x == Approx(7));
    CHECK(box.max.y == Approx(0).margin(1e-9));
    CHECK_FALSE(history.document().findBody(made->body)->hole);

    // One that cuts is a hole there.
    part.info.use = PartUse::subtract;
    const auto hole = insertPart(history, world.registry, part, place, "de");
    REQUIRE(hole);
    CHECK(history.document().findBody(hole->body)->hole);
}

TEST_CASE("a part that does not go there changes nothing", "[part]") {
    World world;
    Part part = world.part();
    History history{Document(1)};
    history.addFeature(world.draft("box"));
    const Document before = history.document();
    const BodyId body = before.bodies().front().id;
    PartPlace place;
    place.target = world.onTop(history, body, "F1/box/top");
    place.target->ref.kind = ElementKind::edge; // it has no way to stand on an edge
    CHECK_FALSE(insertPart(history, world.registry, part, place, "de"));
    place.target->ref.kind = ElementKind::face;
    place.target->body = BodyId{"not-there"};
    CHECK_FALSE(insertPart(history, world.registry, part, place, "de"));
    CHECK(history.document().sameContentAs(before));
    CHECK_FALSE(history.inTransaction());

    part.info.measures.front().name = "nobody";
    CHECK_FALSE(partIsUsable(part));
    part = world.part();
    part.info.license.clear(); // a part a person made need not tell one
    CHECK(partIsUsable(part));
    part.info.name.clear();
    CHECK_FALSE(partIsUsable(part));
    part = world.part();
    part.document.addFeature(world.draft("box")); // two bodies
    CHECK_FALSE(partIsUsable(part));
}

TEST_CASE("a part on a hole: the hole stays one, a hole that cuts already is no place",
          "[part][hole]") {
    World world;
    const Part part = world.part();
    History history{Document(1)};
    history.addFeature(world.draft("box", {{"width", "60"}, {"depth", "60"}, {"height", "20"}}));
    history.addFeature(world.draft("box", {{"width", "30"}, {"depth", "30"}, {"height", "30"}}));
    const BodyId plate = history.document().bodies()[0].id;
    const BodyId hole = history.document().bodies()[1].id;
    history.execute(makeSetBodyHole(hole, true));
    history.execute(makeSetBodyCutExceptions(hole, {plate}));
    history.execute(makeSetBodyVisible(hole, false));
    PartPlace place;
    place.target = world.onTop(history, hole, "F2/box/top");

    const auto made = insertPart(history, world.registry, part, place, "de");
    REQUIRE(made);
    const Body* now = history.document().findBody(made->body);
    REQUIRE(now != nullptr);
    CHECK(now->hole);
    CHECK_FALSE(now->visible);
    CHECK(now->cutExceptions == std::vector<BodyId>{plate});
    // Shown and allowed to cut again, it cuts once, with the part on it: neither the hole from
    // before nor the part cuts beside it. (A hidden hole does not cut.)
    history.execute(makeSetBodyVisible(hole, true));
    history.execute(makeSetBodyCutExceptions(hole, {}));
    history.execute(makeSetBodyVisible(made->body, true));
    history.execute(makeSetBodyCutExceptions(made->body, {}));
    RecomputeCache other;
    REQUIRE(reconcileCuts(history, world.registry, *world.kernel, other));
    const Feature& cut = history.document().features().back();
    CHECK(cut.type == "combine");
    CHECK(history.document().features().size() == 2 + made->steps.size() + 1);
    CHECK(cut.inputs == std::vector<BodyId>{plate, made->body});
    CHECK_FALSE(reconcileCuts(history, world.registry, *world.kernel, other));
    // The mark taken off the body with the part: nothing cuts any more.
    history.execute(makeSetBodyHole(made->body, false));
    REQUIRE(reconcileCuts(history, world.registry, *world.kernel, other));
    CHECK(history.document().features().back().id == made->steps.back());
    while (history.document().findBody(made->body) != nullptr) {
        history.undo();
    }

    // It cuts the plate now: the step that cuts uses the hole up.
    history.execute(makeSetBodyVisible(hole, true));
    history.execute(makeSetBodyCutExceptions(hole, {}));
    RecomputeCache cache;
    REQUIRE(reconcileCuts(history, world.registry, *world.kernel, cache));
    const Document before = history.document();
    CHECK_FALSE(insertPart(history, world.registry, part, place, "de"));
    CHECK(history.document().sameContentAs(before));
}

TEST_CASE("a part keeps its size in a document that counts in inches", "[part]") {
    World world;
    Part part = world.part();
    part.document.setFeatureValue(part.document.features().front().id, "height", "2 + Size / 5");
    Document inches(1);
    DocumentSettings settings;
    settings.defaultUnitMillimetres = 25.4;
    inches.setSettings(settings);
    History history{std::move(inches)};
    PartPlace place;
    place.at = {50, 0, 3};
    const auto made = insertPart(history, world.registry, part, place, "en");
    REQUIRE(made);
    CHECK(history.document().findParameter("Size")->expression == "10 mm");
    const RecomputeResult result = world.run(history.document());
    const geo::Bounds box = world.kernel->exactBounds(result.bodies.at(made->body).solid);
    CHECK(box.min.x == Approx(45));
    CHECK(box.max.x == Approx(55));
    CHECK(box.min.z == Approx(3));
    CHECK(box.max.z == Approx(7));
}
