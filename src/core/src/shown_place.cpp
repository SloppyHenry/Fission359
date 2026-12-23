// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/shown_place.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "fission/core/scaling.h"
#include "fission/geo/error.h"
#include "fission/geo/rotation.h"

namespace fission::core {

namespace {

constexpr double kSamePlace = 1e-9;

std::string wordOf(const Feature& step, const char* name) {
    const auto found = step.texts.find(name);
    return found != step.texts.end() ? found->second : std::string();
}

// The body is a tool that this step cuts away.
bool cutsAway(const Feature& step, const BodyId& body) {
    return !step.suppressed && (step.type == "combine" || step.type == "smoothCombine") &&
           wordOf(step, "mode") == "subtract" && wordOf(step, "keepTools") != "yes" &&
           !step.outputs.empty() && !step.inputs.empty() && step.inputs.front() != body &&
           std::find(step.inputs.begin(), step.inputs.end(), body) != step.inputs.end();
}

std::optional<geo::Bounds> boundsOf(const geo::GeometryKernel& kernel,
                                    const geo::MeshKernel* meshKernel,
                                    const RecomputeResult& result, const BodyId& id) {
    const auto body = result.bodies.find(id);
    if (body == result.bodies.end() || (body->second.isFree() && meshKernel == nullptr)) {
        return std::nullopt;
    }
    try {
        return body->second.isFree() ? meshKernel->bounds(body->second.mesh)
                                     : kernel.bounds(body->second.solid);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

geo::Bounds movedBox(const geo::Bounds& box, const geo::Transform3& move) {
    geo::Bounds out;
    for (int corner = 0; corner < 8; ++corner) {
        const geo::Point3d p = geo::apply(move, {(corner & 1) != 0 ? box.max.x : box.min.x,
                                                 (corner & 2) != 0 ? box.max.y : box.min.y,
                                                 (corner & 4) != 0 ? box.max.z : box.min.z});
        if (corner == 0) {
            out.min = out.max = p;
        }
        out.min = {std::min(out.min.x, p.x), std::min(out.min.y, p.y), std::min(out.min.z, p.z)};
        out.max = {std::max(out.max.x, p.x), std::max(out.max.y, p.y), std::max(out.max.z, p.z)};
    }
    return out;
}

// How much of `tool` lies in `part` (mm³ of the boxes), or how far it is away (negative).
double heldBy(const geo::Bounds& part, const geo::Bounds& tool) {
    const double over[3] = {std::min(part.max.x, tool.max.x) - std::max(part.min.x, tool.min.x),
                            std::min(part.max.y, tool.max.y) - std::max(part.min.y, tool.min.y),
                            std::min(part.max.z, tool.max.z) - std::max(part.min.z, tool.min.z)};
    double shared = 1.0;
    double apart = 0.0;
    for (const double along : over) {
        shared *= std::max(0.0, along);
        apart += std::min(0.0, along) * std::min(0.0, along);
    }
    return apart > 0.0 ? -std::sqrt(apart) : shared;
}

// Follows the body `head` to the end of the recipe.
ShownPlace followed(const Document& document, const FeatureRegistry& registry,
                    const geo::GeometryKernel& kernel, const RecomputeResult& result, BodyId head,
                    const BodyId& tool, const geo::MeshKernel* meshKernel) {
    ShownPlace place;
    std::set<FeatureId> seen;
    for (;;) {
        const auto next = document.consumerOf(head);
        const Feature* step = next ? document.findFeature(*next) : nullptr;
        // A step without a result is not on show yet: its input still is.
        if (step == nullptr || step->outputs.empty() || !seen.insert(step->id).second ||
            !result.bodies.contains(step->outputs.front())) {
            return place;
        }
        const FeatureType* type = registry.find(step->type);
        const FeatureState* state = result.state(step->id);
        if (type != nullptr && state != nullptr) {
            const bool known = std::ranges::all_of(type->parameters(), [&](const ParamSpec& spec) {
                return state->params.contains(spec.name);
            });
            if (const auto move = known ? type->movement(state->params) : std::nullopt) {
                place.move = composed(*move, place.move);
                place.steps.push_back(step->id);
            }
        }
        std::size_t output = 0;
        if (step->type == "split" && step->outputs.size() == 2) {
            const auto box = boundsOf(kernel, meshKernel, result, tool);
            const auto a = boundsOf(kernel, meshKernel, result, step->outputs[0]);
            const auto b = boundsOf(kernel, meshKernel, result, step->outputs[1]);
            if (box && a && b) {
                const geo::Bounds there = movedBox(*box, place.move);
                output = heldBy(*b, there) > heldBy(*a, there) + kSamePlace ? 1 : 0;
            }
        }
        head = step->outputs[output];
    }
}

bool collectForms(const Document& document, const Feature& step,
                  std::vector<const Feature*>& forms) {
    if (step.params.contains("x") && step.params.contains("y") && step.params.contains("z")) {
        if (std::find(forms.begin(), forms.end(), &step) == forms.end()) {
            forms.push_back(&step);
        }
        return true;
    }
    if (step.type != "combine" && step.type != "smoothCombine") {
        return false;
    }
    return std::ranges::all_of(step.inputs, [&](const BodyId& input) {
        const Body* body = document.findBody(input);
        const Feature* maker = body != nullptr ? document.findFeature(body->createdBy) : nullptr;
        return maker != nullptr && maker != &step && collectForms(document, *maker, forms);
    });
}

geo::Matrix3 turnOf(const geo::Transform3& move) {
    geo::Matrix3 turn;
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t column = 0; column < 3; ++column) {
            turn.m[row][column] = move.r[row][column];
        }
    }
    return turn;
}

// The noise of sines and cosines is not to reach the numbers the person reads.
double cleaned(double value) {
    const double whole = std::round(value);
    return std::abs(value - whole) < 1e-9 ? whole + 0.0 : value;
}

} // namespace

geo::Transform3 composed(const geo::Transform3& then, const geo::Transform3& first) {
    geo::Transform3 out;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            out.r[row][column] = then.r[row][0] * first.r[0][column] +
                                 then.r[row][1] * first.r[1][column] +
                                 then.r[row][2] * first.r[2][column];
        }
    }
    out.t = geo::apply(then, first.t);
    return out;
}

geo::Transform3 inverseOf(const geo::Transform3& move) {
    geo::Transform3 out;
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            out.r[row][column] = move.r[column][row];
        }
    }
    const geo::Point3d back = geo::applyToDirection(out, move.t);
    out.t = {-back.x, -back.y, -back.z};
    return out;
}

bool isIdentity(const geo::Transform3& move) {
    for (int row = 0; row < 3; ++row) {
        for (int column = 0; column < 3; ++column) {
            if (std::abs(move.r[row][column] - (row == column ? 1.0 : 0.0)) > 1e-12) {
                return false;
            }
        }
    }
    return std::abs(move.t.x) < kSamePlace && std::abs(move.t.y) < kSamePlace &&
           std::abs(move.t.z) < kSamePlace;
}

ShownPlace shownPlaceOf(const Document& document, const FeatureRegistry& registry,
                        const geo::GeometryKernel& kernel, const RecomputeResult& result,
                        const BodyId& body, const geo::MeshKernel* meshKernel) {
    std::optional<ShownPlace> first;
    for (const Feature& step : document.features()) {
        if (!cutsAway(step, body) || !result.bodies.contains(step.outputs.front())) {
            continue;
        }
        ShownPlace place =
            followed(document, registry, kernel, result, step.outputs.front(), body, meshKernel);
        if (!place.moved()) {
            return {};
        }
        if (!first) {
            first = std::move(place);
        }
    }
    return first.value_or(ShownPlace{});
}

std::optional<std::vector<PlacedValue>>
valuesForMove(const Document& document, const FeatureRegistry& registry,
              const RecomputeResult& result, const BodyId& body, const geo::Transform3& move) {
    const Body* known = document.findBody(body);
    const Feature* maker = known != nullptr ? document.findFeature(known->createdBy) : nullptr;
    std::vector<const Feature*> forms;
    if (maker == nullptr || !collectForms(document, *maker, forms) || forms.empty()) {
        return std::nullopt;
    }
    geo::Transform3 onlyTurn = move;
    onlyTurn.t = {};
    const bool turns = !isIdentity(onlyTurn);
    std::vector<PlacedValue> values;
    const auto write = [&values](const Feature& form, const char* name, double now, double was) {
        if (std::abs(now - was) > kSamePlace) { // else it stays as typed, a formula included
            values.push_back({form.id, name, numberText(cleaned(now))});
        }
    };
    for (const Feature* form : forms) {
        const FeatureType* type = registry.find(form->type);
        const FeatureState* state = result.state(form->id);
        if (type == nullptr || state == nullptr || form->outputs.size() != 1) {
            return std::nullopt;
        }
        const ResolvedParams& params = state->params;
        for (const char* name : {"x", "y", "z"}) {
            if (!params.contains(name)) {
                return std::nullopt;
            }
        }
        for (const char* name : {"rotX", "rotY", "rotZ"}) {
            if (turns && (!params.contains(name) || !form->params.contains(name))) {
                return std::nullopt;
            }
        }
        // It turns about its own middle: the middle goes where the move takes it.
        const geo::Point3d from = type->bodyCentre(params);
        const geo::Point3d to = geo::apply(move, from);
        const double x = params.at("x").value;
        const double y = params.at("y").value;
        const double z = params.at("z").value;
        write(*form, "x", x + (to.x - from.x), x);
        write(*form, "y", y + (to.y - from.y), y);
        write(*form, "z", z + (to.z - from.z), z);
        if (turns) {
            const geo::Angles was = FeatureType::turnOf(params);
            const geo::Angles now = geo::anglesOf(turnOf(move) * geo::rotationOf(was), was);
            write(*form, "rotX", now.x, was.x);
            write(*form, "rotY", now.y, was.y);
            write(*form, "rotZ", now.z, was.z);
        }
    }
    return values;
}

} // namespace fission::core
