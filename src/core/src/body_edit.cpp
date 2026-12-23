// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/body_edit.h"

#include <algorithm>
#include <cmath>
#include <set>

#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/geo/error.h"

namespace fission::core {

namespace {

std::string wordOf(const Feature& step, const char* name) {
    const auto found = step.texts.find(name);
    return found != step.texts.end() ? found->second : std::string();
}

bool isToolOf(const Feature& step, const BodyId& body) {
    return !step.inputs.empty() &&
           std::find(step.inputs.begin() + 1, step.inputs.end(), body) != step.inputs.end();
}

void add(std::vector<BodyId>& list, const BodyId& body) {
    if (std::find(list.begin(), list.end(), body) == list.end()) {
        list.push_back(body);
    }
}

void collectNow(const Document& document, const BodyId& id, std::vector<BodyId>& found) {
    for (const Feature& step : document.features()) {
        if (!continuesBody(step, id)) {
            continue;
        }
        if (step.type == "kaleidoscope" && step.outputs.size() == step.inputs.size()) {
            const auto at = std::find(step.inputs.begin(), step.inputs.end(), id);
            collectNow(document, step.outputs[static_cast<std::size_t>(at - step.inputs.begin())],
                       found);
        } else {
            for (const BodyId& output : step.outputs) {
                collectNow(document, output, found);
            }
        }
        return;
    }
    add(found, id);
}

// Does the hole take more out of the body the cut works on than the shape one sees?
bool cutsDeeper(const Document& document, const FeatureRegistry& registry,
                const geo::GeometryKernel& kernel, const geo::MeshKernel* meshKernel,
                const RecomputeResult& result, const Feature& cut, const BodyId& hole) {
    const auto target = result.bodies.find(cut.inputs.front());
    const auto tool = result.bodies.find(hole);
    const Body* body = document.findBody(hole);
    const Feature* maker = body != nullptr ? document.findFeature(body->createdBy) : nullptr;
    const FeatureState* made = maker != nullptr ? result.state(maker->id) : nullptr;
    if (target == result.bodies.end() || tool == result.bodies.end() || made == nullptr) {
        return false; // nothing to compare; the step itself says what is wrong
    }
    InputStep step;
    step.feature = maker;
    step.type = registry.find(maker->type);
    step.params = made->params;
    const bool free = target->second.isFree() || tool->second.isFree();
    if (free && meshKernel == nullptr) {
        return false;
    }
    const auto named = [](const BodyResult& of) {
        geo::NamedSolid solid;
        solid.solid = of.solid;
        for (const BodyFace& face : of.faces) {
            solid.faces.push_back({face.faceId, face.name});
        }
        return solid;
    };
    const auto mesh = [&](const BodyResult& of) {
        return of.isFree() ? of.mesh : geo::meshOfSolid(kernel, *meshKernel, of.solid);
    };
    const auto boxOf = [&](const BodyResult& of) {
        return of.isFree() ? meshKernel->bounds(of.mesh) : kernel.bounds(of.solid);
    };
    try {
        const double reach = boxOf(target->second).diagonal() + boxOf(tool->second).diagonal();
        const auto longer = throughTool(step, reach, {kernel, {}});
        if (!longer) {
            return false;
        }
        double seen = 0.0;
        double whole = 0.0;
        if (free) {
            const geo::MeshBody from = mesh(target->second);
            const auto left = [&](const geo::MeshBody& with) {
                return meshKernel->report(meshKernel->boolean(geo::BooleanOp::subtract, from, with))
                    .volume;
            };
            seen = left(mesh(tool->second));
            whole = left(geo::meshOfSolid(kernel, *meshKernel, longer->solid));
        } else {
            const geo::NamedSolid from = named(target->second);
            const auto left = [&](const geo::NamedSolid& with) {
                return kernel.measure(kernel.boolean(geo::BooleanOp::subtract, from, {with}).solid)
                    .volume;
            };
            seen = left(named(tool->second));
            whole = left(*longer);
        }
        return std::abs(seen - whole) > 1e-6 * std::max(1.0, std::abs(whole));
    } catch (const geo::GeometryError&) {
        return true; // the hole as one sees it does not cut by itself
    }
}

} // namespace

bool isAutoCut(const Feature& step) {
    return step.type == "combine" && !step.suppressed && step.inputs.size() >= 2 &&
           wordOf(step, "mode") == "subtract" && wordOf(step, "auto") == "yes";
}

bool continuesBody(const Feature& step, const BodyId& body) {
    if (step.suppressed || step.sketch || step.inputs.empty() || step.outputs.empty() ||
        isAutoCut(step)) {
        return false;
    }
    if (step.inputs.front() == body) {
        return true;
    }
    if (!isToolOf(step, body) || step.type == kDockType) {
        return false;
    }
    return wordOf(step, "mode") != "subtract" && wordOf(step, "keepTools") != "yes";
}

std::optional<FeatureId> usedUpBy(const Document& document, const BodyId& body) {
    for (const Feature& step : document.features()) {
        if (step.suppressed || step.sketch ||
            std::find(step.inputs.begin(), step.inputs.end(), body) == step.inputs.end()) {
            continue;
        }
        const bool tool = step.inputs.front() != body;
        if (tool &&
            (isAutoCut(step) || step.type == kDockType || wordOf(step, "keepTools") == "yes")) {
            continue;
        }
        return step.id;
    }
    return std::nullopt;
}

std::vector<BodyId> bodyNow(const Document& document, const BodyId& body) {
    BodyId start = body;
    for (;;) {
        const Body* at = document.findBody(start);
        const Feature* maker = at != nullptr ? document.findFeature(at->createdBy) : nullptr;
        if (maker == nullptr || !maker->suppressed || maker->inputs.empty()) {
            break;
        }
        start = maker->inputs.front();
    }
    std::vector<BodyId> found;
    collectNow(document, start, found);
    return found;
}

bool carryBody(History& history, const Body& before, const BodyId& after, bool asHole) {
    bool ok = before.name.empty() || history.execute(makeSetBodyName(after, before.name));
    ok = ok && history.execute(makeSetBodyColor(after, before.color));
    if (before.hole && asHole) {
        ok = ok && history.execute(makeSetBodyHole(after, true));
        if (!before.cutExceptions.empty()) {
            ok = ok && history.execute(makeSetBodyCutExceptions(after, before.cutExceptions));
        }
    }
    if (!before.visible) {
        ok = ok && history.execute(makeSetBodyVisible(after, false));
    }
    for (const FaceColor& face : before.faceColors) {
        ok = ok && history.execute(makeSetFaceColor(after, face.face, face.color));
    }
    // What a hole leaves out is noted as the body it started as (`CutTarget::root`).
    const BodyId oldRoot = cutRootOf(history.document(), before.id);
    const BodyId newRoot = cutRootOf(history.document(), after);
    if (ok && oldRoot != newRoot) {
        std::vector<std::pair<BodyId, std::vector<BodyId>>> changed;
        for (const Body& hole : history.document().bodies()) {
            const auto& out = hole.cutExceptions;
            if (hole.hole && std::find(out.begin(), out.end(), oldRoot) != out.end() &&
                std::find(out.begin(), out.end(), newRoot) == out.end()) {
                changed.emplace_back(hole.id, out);
                changed.back().second.push_back(newRoot);
            }
        }
        for (auto& [hole, out] : changed) {
            ok = ok && history.execute(makeSetBodyCutExceptions(hole, std::move(out)));
        }
    }
    return ok;
}

EditRefusal finishBodyEdit(History& history, const FeatureRegistry& registry,
                           const geo::GeometryKernel& kernel, RecomputeCache& cache,
                           const geo::MeshKernel* meshKernel, const std::vector<BodyId>& edited) {
    const Document& document = history.document();
    struct Pair {
        FeatureId cut;
        BodyId hole;
        BodyId target; ///< The body it cuts, as it started.
    };
    std::vector<Pair> cuts;
    std::optional<std::size_t> first;
    for (std::size_t i = 0; i < document.features().size(); ++i) {
        const Feature& step = document.features()[i];
        for (const BodyId& body : edited) {
            if (isAutoCut(step) && isToolOf(step, body)) {
                cuts.push_back({step.id, body, cutRootOf(document, step.inputs.front())});
                first = first ? first : i;
            }
        }
    }
    if (cuts.empty()) {
        reconcileCuts(history, registry, kernel, cache, meshKernel);
        return EditRefusal::none;
    }

    if (const auto now = recompute(document, registry, kernel, cache, {}, nullptr, meshKernel)) {
        for (const Pair& pair : cuts) {
            if (cutsDeeper(document, registry, kernel, meshKernel, *now,
                           *document.findFeature(pair.cut), pair.hole)) {
                return EditRefusal::goesThrough;
            }
        }
    }

    // The steps that carry the holes on, in the order of the recipe, go before the first cut.
    std::set<BodyId> made(edited.begin(), edited.end());
    std::vector<FeatureId> steps;
    for (const Feature& step : document.features()) {
        if (std::any_of(made.begin(), made.end(),
                        [&](const BodyId& body) { return continuesBody(step, body); })) {
            steps.push_back(step.id);
            made.insert(step.outputs.begin(), step.outputs.end());
        }
    }
    // So does what they work on, where it comes later in the recipe (the second of two holes that
    // are put together). A step that needs one of the cuts itself is refused by the move.
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const Feature* step = document.findFeature(steps[i]);
        for (const BodyId& input : step->inputs) {
            const Body* body = document.findBody(input);
            const auto maker = body != nullptr ? document.indexOf(body->createdBy) : std::nullopt;
            if (maker && *maker > *first &&
                std::ranges::find(steps, body->createdBy) == steps.end()) {
                steps.push_back(body->createdBy);
            }
        }
    }
    std::ranges::sort(steps, {}, [&](const FeatureId& id) { return *document.indexOf(id); });
    std::size_t to = *first;
    for (const FeatureId& step : steps) {
        const auto at = document.indexOf(step);
        if (at && *at > to) {
            if (!history.execute(makeMoveFeature(step, to))) {
                return EditRefusal::cannotCut;
            }
        }
        ++to;
    }
    reconcileCuts(history, registry, kernel, cache, meshKernel); // puts the results in the cuts

    // Every body that was cut is cut by what the hole is now, by one step: holes that were put
    // together need only one of the cuts they had.
    for (const Pair& pair : cuts) {
        const std::vector<BodyId> now = bodyNow(document, pair.hole);
        const bool cutsNow = std::any_of(
            document.features().begin(), document.features().end(), [&](const Feature& step) {
                return isAutoCut(step) && cutRootOf(document, step.inputs.front()) == pair.target &&
                       std::any_of(now.begin(), now.end(), [&](const BodyId& id) {
                           const Body* hole = document.findBody(id);
                           return id != pair.hole && hole != nullptr && hole->hole &&
                                  isToolOf(step, id);
                       });
            });
        if (!cutsNow) {
            return EditRefusal::cannotCut;
        }
    }
    return EditRefusal::none;
}

} // namespace fission::core
