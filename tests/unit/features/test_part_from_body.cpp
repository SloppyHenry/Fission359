// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Making a part of the library out of a body of a document (AP-5.3d).

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/core/datum_ref.h"
#include "fission/core/part_from_body.h"
#include "fission/core/resolve.h"
#include "fission/features/builtin.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"

using Catch::Approx;
using namespace fission::core;
namespace geo = fission::geo;

namespace {

struct Workshop {
    FeatureRegistry registry;
    std::unique_ptr<geo::GeometryKernel> kernel = geo::occt::makeKernel();
    std::shared_ptr<const geo::MeshKernel> meshes = geo::mesh::makeMeshKernel();
    RecomputeCache cache;
    PartTools tools{registry, *kernel, nullptr, meshes.get()};

    Workshop() { fission::features::registerBuiltinFeatures(registry); }

    RecomputeResult run(const Document& document) {
        auto result = recompute(document, registry, *kernel, cache, {}, nullptr, meshes.get());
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
    BodyId add(History& history, FeatureDraft made) const {
        REQUIRE(history.addFeature(std::move(made)));
        return history.document().features().back().outputs.front();
    }
    PartOutlook outlook(const Document& document, const BodyId& body) {
        return partOutlook(document, registry, *kernel, run(document), body);
    }
    PartWish wish(const BodyId& body, PartUse use = PartUse::merge) const {
        PartWish made;
        made.body = body;
        made.info.key = "own";
        made.info.name = {{"de", "Meins"}};
        made.info.use = use;
        made.language = "de";
        return made;
    }
    PartTarget onFace(const History& history, const BodyId& body, const std::string& face) {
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
        REQUIRE(target.ref.name == face);
        target.frame = dockFrame(*kernel, found.solid, names, ref);
        return target;
    }
    double volume(const RecomputeResult& result, const BodyId& body) const {
        const BodyResult& found = result.bodies.at(body);
        return found.isFree() ? meshes->report(found.mesh).volume
                              : kernel->measure(found.solid).volume;
    }
    geo::Bounds box(const RecomputeResult& result, const BodyId& body) const {
        const BodyResult& found = result.bodies.at(body);
        return found.isFree() ? meshes->bounds(found.mesh) : kernel->exactBounds(found.solid);
    }
};

const PartSize* sizeOf(const PartOutlook& outlook, const std::string& measure,
                       const std::string& value) {
    for (const PartSize& size : outlook.sizes) {
        if (size.measure == measure && size.value == value) {
            return &size;
        }
    }
    return nullptr;
}

} // namespace

TEST_CASE("a body becomes a part and comes out the same where it is put", "[part][ownpart]") {
    Workshop shop;
    History history{Document(1)};
    history.execute(makeAddParameter({"Breite", "30", QuantityKind::length, "Wie breit"}));
    history.execute(makeAddParameter({"Halb", "Breite / 2", QuantityKind::length, ""}));
    history.execute(makeAddParameter({"Fremd", "7", QuantityKind::length, ""}));
    shop.add(history, shop.draft("box", {{"x", "200"}})); // has nothing to do with it
    const BodyId plate = shop.add(
        history,
        shop.draft(
            "box",
            {{"x", "40"}, {"y", "10"}, {"width", "Breite"}, {"depth", "Halb"}, {"height", "4"}}));
    // A hole that goes through, as it lies in the project: it only touches from above.
    const BodyId hole = shop.add(
        history,
        shop.draft("cylinder",
                   {{"x", "40"}, {"y", "10"}, {"z", "3"}, {"radius", "3"}, {"height", "5"}}));
    history.execute(makeSetBodyHole(hole, true));
    RecomputeCache cuts;
    REQUIRE(reconcileCuts(history, shop.registry, *shop.kernel, cuts, shop.meshes.get()));
    const BodyId body = history.document().bodies().back().id;
    const Document before = history.document();

    const PartOutlook outlook = shop.outlook(before, body);
    REQUIRE(outlook.problem == PartProblem::none);
    CHECK_FALSE(outlook.hole);
    CHECK(outlook.underside.find("bottom") != std::string::npos);
    REQUIRE(outlook.sizes.size() >= 3);
    CHECK(outlook.sizes.front().measure == "Breite");
    CHECK(outlook.sizes.front().range == SliderRange{15, 60, 1});
    CHECK(sizeOf(outlook, "Halb", "") == nullptr); // follows from Breite
    CHECK(sizeOf(outlook, "Fremd", "") == nullptr);
    const PartSize* height = sizeOf(outlook, "", "height");
    REQUIRE(height != nullptr);
    CHECK(height->now == Approx(4)); // the plate; the hole is as long as it has to be

    PartWish wish = shop.wish(body);
    wish.side = outlook.underside;
    wish.release = {{outlook.sizes.front(), "Breite"}, {*height, "Dicke"}};
    const PartMaking made = makePart(before, shop.tools, wish);
    REQUIRE(made.problem == PartProblem::none);
    REQUIRE(made.part);
    CHECK(made.dropped.empty());
    CHECK(made.narrowed.empty());
    CHECK(partIsUsable(*made.part));
    CHECK(made.part->document.findParameter("Fremd") == nullptr);
    CHECK(made.part->document.features().size() == 4); // plate, hole, cut, place
    CHECK(made.part->info.measures.size() == 2);
    CHECK(made.part->info.measures[1].name == "Dicke");
    CHECK(history.document().sameContentAs(before));

    const double volume = shop.volume(shop.run(before), body);
    History other{Document(2)};
    // Its length lies along the longest edge of the face, so the plate is not a square one.
    const BodyId target =
        shop.add(other, shop.draft("box", {{"width", "80"}, {"depth", "60"}, {"height", "10"}}));
    PartPlace place;
    place.target = shop.onFace(other, target, "F1/box/top");
    Part part = *made.part;
    part.info.use = PartUse::separate;
    const auto put = insertPart(other, shop.registry, part, place, "de");
    REQUIRE(put);
    // Its hole is an ordinary cut there: nothing else is cut and nothing is taken away again.
    RecomputeCache again;
    CHECK_FALSE(reconcileCuts(other, shop.registry, *shop.kernel, again, shop.meshes.get()));
    RecomputeResult result = shop.run(other.document());
    CHECK(shop.volume(result, put->body) == Approx(volume));
    CHECK(shop.box(result, put->body).min.z == Approx(10));
    CHECK(shop.box(result, put->body).min.x == Approx(-15).margin(0.01));
    // Changed there, it stays on the face and the hole goes through.
    other.execute(makeSetParameterExpression(put->measures[1], "8"));
    result = shop.run(other.document());
    CHECK(shop.box(result, put->body).min.z == Approx(10));
    CHECK(shop.box(result, put->body).max.z == Approx(18));
    CHECK(shop.volume(result, put->body) == Approx(2 * volume));
}

TEST_CASE("a part can stand on any flat side, and stays on it when it grows", "[part][ownpart]") {
    Workshop shop;
    History history{Document(1)};
    const BodyId body = shop.add(history, shop.draft("box", {{"x", "5"},
                                                             {"z", "2"},
                                                             {"width", "10"},
                                                             {"depth", "20"},
                                                             {"height", "30"},
                                                             {"rotY", "20"}}));
    const PartOutlook outlook = shop.outlook(history.document(), body);
    REQUIRE(outlook.problem == PartProblem::none);
    CHECK(outlook.underside.empty()); // it stands on an edge
    for (const char* side : {"F1/box/top", "F1/box/left", "F1/box/right", "F1/box/front"}) {
        INFO(side);
        PartWish wish = shop.wish(body);
        wish.side = side;
        for (const char* value : {"width", "height"}) {
            const PartSize* size = sizeOf(outlook, "", value);
            REQUIRE(size != nullptr);
            wish.release.push_back({*size, value});
        }
        const PartMaking made = makePart(history.document(), shop.tools, wish);
        REQUIRE(made.part);
        CHECK(made.dropped.empty());
        const BodyId own = *bodyOf(made.part->document);
        for (const char* value : {"10", "17"}) {
            Document changed = made.part->document;
            REQUIRE(changed.setParameterExpression("width", value));
            REQUIRE(changed.setParameterExpression("height", value));
            const RecomputeResult result = shop.run(changed);
            const geo::Bounds box = shop.box(result, own);
            CHECK(box.min.z == Approx(0).margin(1e-6));
            CHECK(box.min.x + box.max.x == Approx(0).margin(1e-6));
            CHECK(box.min.y + box.max.y == Approx(0).margin(1e-6));
        }
    }
    PartWish wish = shop.wish(body);
    wish.side = "F1/box/nowhere";
    CHECK(makePart(history.document(), shop.tools, wish).problem == PartProblem::sideNotFlat);
}

TEST_CASE("the ends of a range are made smaller until the part is right there", "[part][ownpart]") {
    Workshop shop;
    History history{Document(1)};
    const BodyId block =
        shop.add(history, shop.draft("box", {{"width", "20"}, {"depth", "20"}, {"height", "10"}}));
    const RecomputeResult result = shop.run(history.document());
    const BodyLooks looks = describeBody(result.bodies.at(block).faces,
                                         shop.kernel->signatures(result.bodies.at(block).solid));
    history.execute(
        makeAddParameter({"Rund", "6", QuantityKind::length, "", SliderRange{1, 14, 0.5}}));
    FeatureDraft round = shop.draft("fillet", {{"radius", "Rund"}}, {block});
    for (const NamedLook& edge : looks.edges) {
        if (std::abs(edge.look.direction.z) > 0.5) {
            round.refs["edges"].push_back({ElementKind::edge, edge.name, edge.look});
        }
    }
    const BodyId body = shop.add(history, std::move(round));
    const PartOutlook outlook = shop.outlook(history.document(), body);
    REQUIRE(outlook.sizes.front().measure == "Rund");
    PartWish wish = shop.wish(body);
    wish.release = {{outlook.sizes.front(), "Rund"}};
    const PartMaking made = makePart(history.document(), shop.tools, wish);
    REQUIRE(made.part);
    CHECK(made.narrowed == std::vector<std::string>{"Rund"});
    const SliderRange range = made.part->info.measures.front().range;
    CHECK(range.min == 1);
    CHECK(range.max >= 9);
    CHECK(range.max <= 10);
    for (const double end : {range.min, range.max}) {
        Document changed = made.part->document;
        changed.setParameterExpression("Rund", std::to_string(end));
        for (const FeatureState& state : shop.run(changed).features) {
            CHECK(state.status == FeatureStatus::ok);
        }
    }
}

TEST_CASE("a body that needs something else of its project is refused", "[part][ownpart]") {
    Workshop shop;
    History history{Document(1)};
    const BodyId plate =
        shop.add(history, shop.draft("box", {{"width", "60"}, {"depth", "60"}, {"height", "5"}}));
    const BodyId peg = shop.add(history, shop.draft("cylinder", {{"x", "100"}}));

    SECTION("put on another body") {
        FeatureDraft dock = shop.draft("dock", {}, {peg, plate});
        dock.refs[std::string(kDockSlot)] = {shop.onFace(history, plate, "F1/box/top").ref};
        const BodyId docked = shop.add(history, std::move(dock));
        const PartOutlook outlook = shop.outlook(history.document(), docked);
        CHECK(outlook.problem == PartProblem::onOtherBody);
        CHECK(outlook.step == history.document().features().back().id);
        CHECK(makePart(history.document(), shop.tools, shop.wish(docked)).problem ==
              PartProblem::onOtherBody);
        // Joined with it, the other body belongs to it.
        const BodyId both = shop.add(history, shop.draft("combine", {}, {plate, docked}));
        CHECK(shop.outlook(history.document(), both).problem == PartProblem::none);
        CHECK(makePart(history.document(), shop.tools, shop.wish(both)).part);
    }
    SECTION("a sketch on another body") {
        FeatureDraft sketch = shop.draft("sketch", {}, {plate});
        sketch.refs["plane"] = {shop.onFace(history, plate, "F1/box/top").ref};
        REQUIRE(history.addFeature(std::move(sketch)));
        FeatureDraft pull = shop.draft("extrude");
        pull.texts["sketch"] = history.document().features().back().id.value;
        const BodyId pulled = shop.add(history, std::move(pull));
        CHECK(shop.outlook(history.document(), pulled).problem == PartProblem::sketchOnOther);
    }
    SECTION("a helper plane") {
        REQUIRE(history.addFeature(shop.draft("helperPlane")));
        const PersistentRef plane = datumRefTo(history.document().features().back());
        FeatureDraft split = shop.draft("split", {}, {peg});
        split.refs[std::string(kDatumSlot)] = {plane};
        const BodyId half = shop.add(history, std::move(split));
        CHECK(shop.outlook(history.document(), half).problem == PartProblem::helperPlane);
    }
    SECTION("one of two halves") {
        const BodyId half = shop.add(history, shop.draft("split", {}, {plate}));
        CHECK(shop.outlook(history.document(), half).problem == PartProblem::severalBodies);
    }
    SECTION("a step that does not work") {
        history.execute(makeSetFeatureValue(history.document().features()[1].id, "radius", "0"));
        CHECK(shop.outlook(history.document(), peg).problem == PartProblem::broken);
        CHECK(makePart(history.document(), shop.tools, shop.wish(peg)).problem ==
              PartProblem::broken);
    }
    CHECK(shop.outlook(history.document(), BodyId{"nobody"}).problem == PartProblem::notABody);
}

TEST_CASE("a free-form body is a part that stands on its underside", "[part][ownpart]") {
    Workshop shop;
    History history{Document(1)};
    const BodyId block = shop.add(
        history,
        shop.draft("box", {{"x", "30"}, {"width", "20"}, {"depth", "20"}, {"height", "30"}}));
    FeatureDraft bend = shop.draft("deform", {}, {block});
    const BodyId body = shop.add(history, std::move(bend));
    const RecomputeResult now = shop.run(history.document());
    REQUIRE(now.bodies.at(body).isFree());
    const PartOutlook outlook = shop.outlook(history.document(), body);
    CHECK(outlook.free);
    CHECK(outlook.underside.empty());
    const PartMaking made = makePart(history.document(), shop.tools, shop.wish(body));
    REQUIRE(made.part);
    for (const PartUse use : {PartUse::separate, PartUse::merge, PartUse::subtract}) {
        History other{Document(2)};
        const BodyId target = shop.add(
            other, shop.draft("box", {{"width", "60"}, {"depth", "60"}, {"height", "40"}}));
        PartPlace place;
        place.target = shop.onFace(other, target, "F1/box/top");
        Part part = *made.part;
        part.info.use = use;
        const auto put = insertPart(other, shop.registry, part, place, "de");
        REQUIRE(put);
        const RecomputeResult result = shop.run(other.document());
        REQUIRE(result.bodies.contains(put->body));
        const double own = shop.volume(now, body);
        CHECK(shop.volume(result, put->body) == Approx(use == PartUse::separate ? own
                                                       : use == PartUse::merge  ? 60 * 60 * 40 + own
                                                                                : 60 * 60 * 40)
                                                    .epsilon(1e-3));
    }
}

TEST_CASE("a body of a project in inches keeps its size as a part", "[part][ownpart]") {
    Workshop shop;
    Document inches(1);
    DocumentSettings settings;
    settings.defaultUnitMillimetres = 25.4;
    inches.setSettings(settings);
    History history{std::move(inches)};
    history.execute(makeAddParameter({"W", "2", QuantityKind::length, ""}));
    const BodyId body = shop.add(
        history, shop.draft("box", {{"width", "W + 1"}, {"depth", "20 mm"}, {"height", "0.5"}}));
    const PartOutlook outlook = shop.outlook(history.document(), body);
    PartWish wish = shop.wish(body);
    wish.release = {{outlook.sizes.front(), "W"}};
    const PartMaking made = makePart(history.document(), shop.tools, wish);
    REQUIRE(made.part);
    CHECK(made.part->document.settings().defaultUnitMillimetres == 1.0);
    CHECK(made.part->document.findParameter("W")->expression == "2 in");
    const RecomputeResult result = shop.run(made.part->document);
    CHECK(shop.volume(result, *bodyOf(made.part->document)) == Approx(76.2 * 20 * 12.7));
}

TEST_CASE("suggested ranges go from half to double in round steps", "[part][ownpart]") {
    CHECK(suggestedRange(20, QuantityKind::length) == SliderRange{10, 40, 1});
    CHECK(suggestedRange(3, QuantityKind::length) == SliderRange{1.5, 6, 0.1});
    CHECK(suggestedRange(5, QuantityKind::plain) == SliderRange{3, 10, 1});
    CHECK(suggestedRange(0.4, QuantityKind::length).valid());
    CHECK(suggestedRange(1, QuantityKind::plain).valid());
}
