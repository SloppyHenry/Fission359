// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// A random but reproducible sequence of changes of every kind the commands know. Shared by the
// history tests (undo) and the file tests (save and load).

#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "fission/core/commands.h"

namespace fission::core::testing {

inline FeatureDraft boxDraft(std::string width = "20") {
    FeatureDraft draft;
    draft.type = "box";
    draft.params["width"] = {std::move(width), QuantityKind::length};
    draft.params["depth"] = {"10", QuantityKind::length};
    draft.newBodies = 1;
    return draft;
}

// A random but reproducible sequence of changes of every kind the commands know.
class RandomEditor {
public:
    explicit RandomEditor(std::uint64_t seed) : random_(seed) {}

    // Builds a command that makes sense for the current document, or one that is refused.
    std::unique_ptr<Command> next(const Document& document) {
        const auto& features = document.features();
        const auto& bodies = document.bodies();
        const auto& parameters = document.parameters();
        switch (pick(31)) {
        case 0:
        case 1: { // add (sometimes in the middle, sometimes working on an earlier body)
            FeatureDraft draft = boxDraft(std::to_string(pick(50)));
            std::optional<std::size_t> position;
            if (!features.empty() && pick(3) == 0) {
                position = pick(features.size() + 1);
            }
            if (!bodies.empty() && pick(2) == 0) {
                const std::size_t at = position.value_or(features.size());
                for (const Body& body : bodies) {
                    const auto maker = document.indexOf(body.createdBy);
                    if (maker && *maker < at) {
                        draft.inputs.push_back(body.id);
                        break;
                    }
                }
            }
            return std::make_unique<AddFeatureCommand>(std::move(draft), position);
        }
        case 2:
            if (!features.empty()) {
                return makeRemoveFeature(features[pick(features.size())].id);
            }
            break;
        case 3:
        case 4:
            if (!features.empty()) {
                static const char* const values[] = {"1", "2,5", "3 cm", "Breite + 1", "7", "-4"};
                static const char* const names[] = {"width", "depth", "nonsense"};
                return makeSetFeatureValue(features[pick(features.size())].id, names[pick(3)],
                                           values[pick(6)]);
            }
            break;
        case 5:
            if (!features.empty()) {
                return makeSetFeatureLabel(features[pick(features.size())].id,
                                           pick(2) == 0 ? "" : "Name " + std::to_string(pick(5)));
            }
            break;
        case 6:
            if (!features.empty()) {
                return makeSetFeatureSuppressed(features[pick(features.size())].id, pick(2) == 0);
            }
            break;
        case 7:
            if (!bodies.empty()) {
                return makeSetBodyName(bodies[pick(bodies.size())].id,
                                       "Teil " + std::to_string(pick(4)));
            }
            break;
        case 8:
            if (!bodies.empty()) {
                return makeSetBodyColor(bodies[pick(bodies.size())].id,
                                        Color{static_cast<std::uint8_t>(pick(256)), 20,
                                              static_cast<std::uint8_t>(pick(256))});
            }
            break;
        case 9:
            if (!bodies.empty()) {
                return makeSetBodyVisible(bodies[pick(bodies.size())].id, pick(2) == 0);
            }
            break;
        case 10: // names repeat on purpose: mistakes are not refused (document.h)
            return makeAddParameter({"M" + std::to_string(pick(3)), std::to_string(pick(100)),
                                     QuantityKind::length, ""});
        case 11:
            if (!parameters.empty()) {
                const std::string& name = parameters[pick(parameters.size())].name;
                return pick(2) == 0 ? makeRemoveParameter(name)
                                    : makeSetParameterExpression(name, std::to_string(pick(100)));
            }
            break;
        case 12:
            if (!parameters.empty()) {
                return makeRenameParameter(parameters[pick(parameters.size())].name,
                                           "M" + std::to_string(pick(3)));
            }
            break;
        case 22: { // an earlier version comes back: this document, a little different
            Document version = document;
            version.title = "Version " + std::to_string(pick(5));
            version.addFeature(boxDraft());
            DocumentSettings settings = document.settings();
            return makeRestoreVersion(std::move(version), std::move(settings),
                                      "2026-12-01T12:00:00Z");
        }
        case 23: // variants; names repeat now and then and are refused
            return makeAddVariant("V" + std::to_string(pick(6)), "V" + std::to_string(pick(6)));
        case 24:
        case 25:
            return makeActivateVariant(pick(document.variants().size() + 1));
        case 26:
            return makeRemoveVariant(pick(document.variants().size() + 1));
        case 27:
            return makeRenameVariant(pick(document.variants().size() + 1),
                                     "V" + std::to_string(pick(6)));
        case 15: // rename everywhere (formulas follow); a name taken by another is refused
            if (!parameters.empty()) {
                return makeRenameMeasureEverywhere(parameters[pick(parameters.size())].name,
                                                   "N" + std::to_string(pick(4)));
            }
            break;
        case 16: // a slider range, or none
            if (!parameters.empty()) {
                return makeSetParameterSlider(parameters[pick(parameters.size())].name,
                                              pick(3) == 0 ? std::nullopt
                                                           : std::optional<SliderRange>(SliderRange{
                                                                 0.0, 10.0 + pick(90), 1.0}));
            }
            break;
        case 17: { // a sketch step (makes no body)
            FeatureDraft draft;
            draft.type = "sketch";
            draft.sketch = SketchData{};
            return std::make_unique<AddFeatureCommand>(std::move(draft));
        }
        case 18: // a sketch element: any kind, with random numbers, sometimes unusable points
            if (const Feature* sketch = anySketch(document)) {
                static const SketchElementKind kinds[] = {
                    SketchElementKind::point, SketchElementKind::line, SketchElementKind::circle,
                    SketchElementKind::arc, SketchElementKind::spline};
                const SketchElementKind kind = kinds[pick(5)];
                std::vector<SketchPoint> points;
                const std::size_t count = sketchMinPoints(kind) + pick(2);
                for (std::size_t i = 0; i < count; ++i) {
                    points.push_back({static_cast<double>(pick(200)) / 4.0 - 20.0,
                                      static_cast<double>(pick(200)) / 4.0 - 20.0});
                }
                return std::make_unique<AddSketchElementCommand>(sketch->id, kind,
                                                                 std::move(points), pick(4) == 0);
            }
            break;
        case 19: // remove a sketch element
            if (const Feature* sketch = anySketch(document);
                sketch && !sketch->sketch->elements.empty()) {
                const auto& elements = sketch->sketch->elements;
                return makeRemoveSketchElement(sketch->id, elements[pick(elements.size())].id);
            }
            break;
        case 20: // move the points of one or two elements
            if (const Feature* sketch = anySketch(document);
                sketch && !sketch->sketch->elements.empty()) {
                const auto& elements = sketch->sketch->elements;
                std::vector<SketchPointMove> moves;
                const std::size_t first = pick(elements.size());
                for (const std::size_t at : {first, (first + 1) % elements.size()}) {
                    SketchPointMove move{elements[at].id, elements[at].points};
                    for (SketchPoint& point : move.points) {
                        point.u += static_cast<double>(pick(9)) - 4.0;
                        point.v += static_cast<double>(pick(9)) - 4.0;
                    }
                    moves.push_back(std::move(move));
                    if (pick(2) == 0 || elements.size() == 1) {
                        break;
                    }
                }
                return makeMoveSketchPoints(sketch->id, std::move(moves));
            }
            break;
        case 21: // an element becomes an aid or back
            if (const Feature* sketch = anySketch(document);
                sketch && !sketch->sketch->elements.empty()) {
                const auto& elements = sketch->sketch->elements;
                return makeSetSketchConstruction(sketch->id, elements[pick(elements.size())].id,
                                                 pick(2) == 0);
            }
            break;
        case 28: // put one or two steps together (refused when one is in a group already)
            if (!features.empty()) {
                std::vector<FeatureId> steps{features[pick(features.size())].id};
                const FeatureId& other = features[pick(features.size())].id;
                if (other != steps.front()) {
                    steps.push_back(other);
                }
                return makeAddGroup("Group " + std::to_string(pick(9)), std::move(steps));
            }
            break;
        case 29:
            if (!document.groups().empty()) {
                return makeRemoveGroup(document.groups()[pick(document.groups().size())].id);
            }
            break;
        case 30:
            if (!document.groups().empty()) {
                return makeSetGroupName(document.groups()[pick(document.groups().size())].id,
                                        "Name " + std::to_string(pick(9)));
            }
            break;
        default: // the time marker anywhere, or back at the end
            return makeSetRollback(pick(3) == 0
                                       ? std::nullopt
                                       : std::optional<std::size_t>(pick(features.size() + 1)));
        }
        return makeSetFeatureValue(FeatureId{"not-there"}, "width", "1"); // refused
    }

    std::size_t pick(std::size_t count) {
        return std::uniform_int_distribution<std::size_t>(0, count - 1)(random_);
    }

private:
    // A random step that holds a sketch, or nothing.
    const Feature* anySketch(const Document& document) {
        std::vector<const Feature*> sketches;
        for (const Feature& feature : document.features()) {
            if (feature.sketch) {
                sketches.push_back(&feature);
            }
        }
        return sketches.empty() ? nullptr : sketches[pick(sketches.size())];
    }

    std::mt19937_64 random_;
};

} // namespace fission::core::testing
