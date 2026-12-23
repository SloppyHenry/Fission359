// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/core/cuts.h"

#include <algorithm>
#include <set>
#include <vector>

#include "fission/core/body_edit.h"
#include "fission/core/commands.h"
#include "fission/core/shown_place.h"
#include "fission/geo/error.h"

namespace fission::core {

namespace {

geo::NamedSolid namedSolid(const BodyResult& body) {
    geo::NamedSolid named;
    named.solid = body.solid;
    for (const BodyFace& face : body.faces) {
        named.faces.push_back({face.faceId, face.name});
    }
    return named;
}

bool boxesOverlap(const geo::Bounds& a, const geo::Bounds& b) {
    constexpr double kMargin = 1e-4; // a hole that stands on a face may be a hair off it
    return a.min.x <= b.max.x + kMargin && b.min.x <= a.max.x + kMargin &&
           a.min.y <= b.max.y + kMargin && b.min.y <= a.max.y + kMargin &&
           a.min.z <= b.max.z + kMargin && b.min.z <= a.max.z + kMargin;
}

// Does the hole `hole` reach the body `target`? A hole that goes all the way through also reaches
// what it stands on, so it is tested made long as well, but only if the hole itself touches the
// target's box (a hole floating above does not cut). A kernel that cannot tell says no: no cut is
// made on a guess (rule 6).
struct Knowledge {
    const Document& document;
    const FeatureRegistry& registry;
    const geo::GeometryKernel& kernel;
    const RecomputeResult& result;
    const geo::MeshKernel* meshKernel = nullptr; ///< For free-form bodies; may be null.
};

// A kernel that fails on the pair (not: finds nothing in common) is taken as touching: the cut step
// is made and says what is wrong (rule 5), instead of nothing happening.
bool intersects(const geo::GeometryKernel& kernel, const geo::NamedSolid& a,
                const geo::NamedSolid& b) {
    try {
        kernel.boolean(geo::BooleanOp::intersect, a, {b});
        return true;
    } catch (const geo::GeometryError& error) {
        return error.code() != geo::GeometryErrorCode::emptyResult;
    }
}

// The same for two bodies of which at least one is free-form: compared as meshes.
bool intersects(const geo::MeshKernel& kernel, const geo::MeshBody& a, const geo::MeshBody& b) {
    try {
        kernel.boolean(geo::BooleanOp::intersect, a, b);
        return true;
    } catch (const geo::GeometryError& error) {
        return error.code() != geo::GeometryErrorCode::emptyResult;
    }
}

bool touches(const Knowledge& know, const BodyId& holeId, const BodyResult& hole,
             const BodyResult& target) {
    const bool free = hole.isFree() || target.isFree();
    if (free && know.meshKernel == nullptr) {
        return false; // nobody can tell
    }
    const auto boundsOf = [&know](const BodyResult& body) {
        return body.isFree() ? know.meshKernel->bounds(body.mesh) : know.kernel.bounds(body.solid);
    };
    const auto meshOf = [&know](const geo::Solid& solid) {
        return geo::meshOfSolid(know.kernel, *know.meshKernel, solid);
    };
    try {
        const geo::Bounds holeBox = boundsOf(hole);
        const geo::Bounds targetBox = boundsOf(target);
        if (!boxesOverlap(holeBox, targetBox)) {
            return false;
        }
        const geo::NamedSolid targetSolid = namedSolid(target);
        geo::MeshBody targetMesh;
        if (free) {
            targetMesh = target.isFree() ? target.mesh : meshOf(target.solid);
        }
        if (free ? intersects(*know.meshKernel, hole.isFree() ? hole.mesh : meshOf(hole.solid),
                              targetMesh)
                 : intersects(know.kernel, namedSolid(hole), targetSolid)) {
            return true;
        }
        const Body* body = know.document.findBody(holeId);
        InputStep step;
        step.feature = body != nullptr ? know.document.findFeature(body->createdBy) : nullptr;
        step.type = step.feature != nullptr ? know.registry.find(step.feature->type) : nullptr;
        if (const FeatureState* made =
                step.feature != nullptr ? know.result.state(step.feature->id) : nullptr) {
            step.params = made->params;
        }
        const ExecuteContext context{know.kernel, {}};
        const double reach = targetBox.diagonal() + holeBox.diagonal();
        if (const auto longer = throughTool(step, reach, context)) {
            return free ? intersects(*know.meshKernel, meshOf(longer->solid), targetMesh)
                        : intersects(know.kernel, *longer, targetSolid);
        }
        return false;
    } catch (const geo::GeometryError&) {
        return false;
    }
}

const BodyResult* resultOf(const RecomputeResult& result, const BodyId& id) {
    const auto found = result.bodies.find(id);
    return found != result.bodies.end() && !found->second.stale ? &found->second : nullptr;
}

// A step that turned the body (AP-3.6): the holes cut before it went along, so what a hole touches
// in the turned body says nothing about them. The steps before it are looked through then.
bool turnsBody(const Feature& step) {
    return step.type == "place" &&
           std::any_of(step.params.begin(), step.params.end(), [](const auto& value) {
               return value.first.starts_with("rot") && value.second.expression != "0";
           });
}

// Is `tool` a tool of one of the combine steps that lead to `head`?
bool chainContains(const Document& document, BodyId head, const BodyId& tool) {
    bool turned = false;
    for (;;) {
        const Body* body = document.findBody(head);
        const Feature* step = body != nullptr ? document.findFeature(body->createdBy) : nullptr;
        if (step == nullptr || step->inputs.empty()) {
            return false;
        }
        turned = turned || turnsBody(*step);
        if (step->type != "combine" && !turned) {
            return false;
        }
        if (step->type == "combine" &&
            std::find(step->inputs.begin() + 1, step->inputs.end(), tool) != step->inputs.end()) {
            return true;
        }
        head = step->inputs.front();
    }
}

// The body at the start of a chain of combine steps: the one that was cut or merged into first.
BodyId rootOf(const Document& document, BodyId body) {
    bool turned = false;
    for (;;) {
        const Body* found = document.findBody(body);
        const Feature* step = found != nullptr ? document.findFeature(found->createdBy) : nullptr;
        if (step == nullptr || step->inputs.empty()) {
            return body;
        }
        turned = turned || turnsBody(*step);
        const bool passes = turned && step->inputs.size() == 1 && step->outputs.size() == 1;
        if (step->type != "combine" && !passes) {
            return body;
        }
        body = step->inputs.front();
    }
}

bool isException(const Document& document, const Body& hole, const BodyId& head) {
    const BodyId root = rootOf(document, head);
    return std::find(hole.cutExceptions.begin(), hole.cutExceptions.end(), root) !=
           hole.cutExceptions.end();
}

// The automatic cuts at the end of the recipe: nothing but other such cuts uses their result.
std::set<FeatureId> trailingCuts(const Document& document) {
    std::set<FeatureId> cuts;
    std::set<BodyId> usedElsewhere;
    const auto& steps = document.features();
    for (auto step = steps.rbegin(); step != steps.rend(); ++step) {
        const bool free =
            std::none_of(step->outputs.begin(), step->outputs.end(),
                         [&usedElsewhere](const BodyId& id) { return usedElsewhere.contains(id); });
        if (isAutoCut(*step) && free) {
            cuts.insert(step->id);
        } else {
            usedElsewhere.insert(step->inputs.begin(), step->inputs.end());
        }
    }
    return cuts;
}

// The body itself, or the one that went into the cuts that were not calculated.
BodyId calculatedBase(const Document& document, const std::set<FeatureId>& skipped, BodyId body) {
    for (;;) {
        const Body* found = document.findBody(body);
        if (found == nullptr || !skipped.contains(found->createdBy)) {
            return body;
        }
        body = document.findFeature(found->createdBy)->inputs.front();
    }
}

// Does one of the bodies that go into the chain of cuts ending in `cut` have no exact faces?
bool cutsFreeBodies(const Document& document, const RecomputeResult& result,
                    const std::set<FeatureId>& skipped, const FeatureId& cut) {
    for (const Feature* step = document.findFeature(cut);
         step != nullptr && skipped.contains(step->id);) {
        for (const BodyId& input : step->inputs) {
            const auto made = result.bodies.find(input);
            if (made != result.bodies.end() && made->second.isFree()) {
                return true;
            }
        }
        const Body* target = document.findBody(step->inputs.front());
        step = target != nullptr ? document.findFeature(target->createdBy) : nullptr;
    }
    return false;
}

// A step that works on a hole makes a new body (body_edit.h): that one is in the cut then, not the
// hole from before; the other way round when the step is switched off. Bodies that come later in
// the recipe than the cut stay out of it.
void followEdits(History& history) {
    const Document& document = history.document();
    std::vector<std::pair<FeatureId, std::vector<BodyId>>> changed;
    for (const Feature& cut : document.features()) {
        if (!isAutoCut(cut)) {
            continue;
        }
        const std::size_t at = *document.indexOf(cut.id);
        std::vector<BodyId> inputs{cut.inputs.front()};
        const auto put = [&inputs](const BodyId& id) {
            if (std::find(inputs.begin() + 1, inputs.end(), id) == inputs.end()) {
                inputs.push_back(id);
            }
        };
        for (std::size_t i = 1; i < cut.inputs.size(); ++i) {
            const std::vector<BodyId> now = bodyNow(document, cut.inputs[i]);
            const bool usable = std::all_of(now.begin(), now.end(), [&](const BodyId& id) {
                const Body* body = document.findBody(id);
                const auto maker =
                    body != nullptr ? document.indexOf(body->createdBy) : std::nullopt;
                return body != nullptr && body->hole && maker && *maker < at;
            });
            if (!usable) {
                put(cut.inputs[i]);
                continue;
            }
            for (const BodyId& id : now) {
                put(id);
            }
        }
        if (inputs != cut.inputs) {
            changed.emplace_back(cut.id, std::move(inputs));
        }
    }
    for (auto& [id, inputs] : changed) {
        history.execute(makeSetFeatureInputs(id, std::move(inputs)));
    }
}

// The bodies on show that are not holes, with what a hole is tested against.
struct Head {
    BodyId body;             // the body as it is now (the end of a chain of cuts)
    const BodyResult* shape; // what a hole is tested against
};

std::vector<Head> headsOf(const Document& document, const RecomputeResult& result,
                          const std::set<FeatureId>& skipped = {}) {
    std::vector<Head> heads;
    for (const Body& body : document.bodies()) {
        const BodyResult* shape = resultOf(result, calculatedBase(document, skipped, body.id));
        if (!body.hole && body.visible && shape != nullptr && !document.consumerOf(body.id)) {
            heads.push_back({body.id, shape});
        }
    }
    return heads;
}

// Takes a cut away: whatever used its result uses the body it cut again.
void removeCut(History& history, const FeatureId& cutId) {
    const Document& document = history.document();
    const Feature* cut = document.findFeature(cutId);
    if (cut == nullptr || cut->outputs.empty()) {
        return;
    }
    const BodyId result = cut->outputs.front();
    const BodyId target = cut->inputs.front();
    std::vector<std::pair<FeatureId, std::vector<BodyId>>> rewired;
    for (const Feature& step : document.features()) {
        if (step.id != cutId &&
            std::find(step.inputs.begin(), step.inputs.end(), result) != step.inputs.end()) {
            std::vector<BodyId> inputs = step.inputs;
            std::replace(inputs.begin(), inputs.end(), result, target);
            rewired.emplace_back(step.id, std::move(inputs));
        }
    }
    for (auto& [id, inputs] : rewired) {
        history.execute(makeSetFeatureInputs(id, std::move(inputs)));
    }
    history.execute(makeRemoveFeature(cutId));
}

} // namespace

bool reconcileCuts(History& history, const FeatureRegistry& registry,
                   const geo::GeometryKernel& kernel, RecomputeCache& cache,
                   const geo::MeshKernel* meshKernel, const CutMoment& moment) {
    const Document& document = history.document();
    const bool hasCuttingParts =
        std::any_of(document.bodies().begin(), document.bodies().end(),
                    [](const Body& body) { return body.hole; }) ||
        std::any_of(document.features().begin(), document.features().end(), isAutoCut);
    if (!hasCuttingParts) {
        return false;
    }
    const std::uint64_t revisionBefore = document.revision();
    followEdits(history);
    // What a hole leaves of a large mesh takes long to calculate and is not needed here: a hole is
    // tested against the body before its cuts. (That a hole then keeps a cut although it lies
    // wholly within another one changes nothing in the result.) Exact bodies are tested as they
    // are after the cuts.
    std::set<FeatureId> skipped;
    const auto calculate = [&] {
        return recompute(document, registry, kernel, cache, {}, nullptr, meshKernel, &skipped);
    };
    std::optional<RecomputeResult> calculated;
    if (meshKernel != nullptr && std::any_of(document.features().begin(), document.features().end(),
                                             [](const Feature& step) {
                                                 return step.type == "importMesh" ||
                                                        step.type == "heightmap" ||
                                                        step.type == "deform" ||
                                                        step.type == "texture" ||
                                                        step.type == "smoothCombine";
                                             })) {
        skipped = trailingCuts(document);
        calculated = calculate();
        if (calculated) {
            std::set<FeatureId> freeCuts;
            for (const FeatureId& id : skipped) {
                if (cutsFreeBodies(document, *calculated, skipped, id)) {
                    freeCuts.insert(id);
                }
            }
            if (freeCuts != skipped) {
                skipped = std::move(freeCuts);
                calculated = calculate();
            }
        }
    } else {
        calculated = calculate();
    }
    if (!calculated) {
        return document.revision() != revisionBefore;
    }
    const RecomputeResult& result = *calculated;
    const Knowledge know{document, registry, kernel, result, meshKernel};
    const auto placeOf = [&](const BodyId& hole) {
        return moment.held && moment.held->first == hole
                   ? moment.held->second
                   : shownPlaceOf(document, registry, kernel, result, hole, meshKernel).move;
    };
    const auto cutsWith = [&document](const BodyId& hole) {
        return std::ranges::count_if(document.features(), [&hole](const Feature& step) {
            return step.type == "combine" && !step.suppressed && step.inputs.size() > 1 &&
                   std::find(step.inputs.begin() + 1, step.inputs.end(), hole) != step.inputs.end();
        });
    };
    std::vector<PlacedValue> settled; // holes that left a body that was moved after the cut

    // 1. Holes that left, or are none any more, are taken out of their cuts.
    std::vector<FeatureId> cuts;
    for (const Feature& step : document.features()) {
        if (isAutoCut(step)) {
            cuts.push_back(step.id);
        }
    }
    for (const FeatureId& id : cuts) {
        const Feature* cut = document.findFeature(id);
        if (cut == nullptr) {
            continue;
        }
        const BodyResult* target =
            resultOf(result, calculatedBase(document, skipped, cut->inputs.front()));
        std::vector<BodyId> kept{cut->inputs.front()};
        for (std::size_t i = 1; i < cut->inputs.size(); ++i) {
            const Body* tool = document.findBody(cut->inputs[i]);
            const BodyResult* toolResult = resultOf(result, cut->inputs[i]);
            // Without geometry to judge by, the cut stays as it is.
            const bool wanted =
                tool != nullptr && tool->hole && !isException(document, *tool, cut->inputs.front());
            bool stays = wanted && (target == nullptr || toolResult == nullptr ||
                                    touches(know, cut->inputs[i], *toolResult, *target));
            if (!stays && tool != nullptr && cutsWith(tool->id) == 1) {
                if (const geo::Transform3 place = placeOf(tool->id); !isIdentity(place)) {
                    const auto values = valuesForMove(document, registry, result, tool->id, place);
                    // One that cannot be put where it is shown stays in its cut, which does
                    // nothing then.
                    stays = wanted && (moment.dragging || !values);
                    if (!stays && values) {
                        settled.insert(settled.end(), values->begin(), values->end());
                    }
                }
            }
            if (stays) {
                kept.push_back(cut->inputs[i]);
            }
        }
        if (kept.size() == cut->inputs.size()) {
            continue;
        }
        if (kept.size() == 1) {
            removeCut(history, id);
        } else {
            history.execute(makeSetFeatureInputs(id, std::move(kept)));
        }
    }

    if (!settled.empty()) {
        for (PlacedValue& value : settled) {
            history.execute(
                makeSetFeatureValue(value.feature, value.name, std::move(value.expression)));
        }
        // What they touch now has to be calculated first.
        reconcileCuts(history, registry, kernel, cache, meshKernel);
        return true;
    }

    // 2. Holes that touch a body they do not cut yet get a cut.
    std::vector<Head> heads = headsOf(document, result, skipped);
    std::vector<BodyId> holes;
    for (const Body& body : document.bodies()) {
        if (body.hole && body.visible && resultOf(result, body.id) != nullptr &&
            bodyNow(document, body.id) == std::vector{body.id}) {
            holes.push_back(body.id);
        }
    }
    for (const BodyId& hole : holes) {
        const BodyResult& tool = *resultOf(result, hole);
        if (!isIdentity(placeOf(hole))) {
            continue;
        }
        for (Head& head : heads) {
            if (chainContains(document, head.body, hole) ||
                isException(document, *document.findBody(hole), head.body) ||
                !touches(know, hole, tool, *head.shape)) {
                continue;
            }
            const Body headBody = *document.findBody(head.body);
            FeatureDraft draft = defaultDraft(*registry.find("combine"));
            draft.texts["mode"] = "subtract";
            draft.texts["auto"] = "yes";
            draft.inputs = {head.body, hole};
            draft.newBodies = 1;
            const auto added = history.addFeature(std::move(draft));
            const Feature* step = added ? document.findFeature(*added) : nullptr;
            if (step == nullptr || step->outputs.empty()) {
                continue;
            }
            const BodyId made = step->outputs.front();
            if (!headBody.name.empty()) {
                history.execute(makeSetBodyName(made, headBody.name));
            }
            history.execute(makeSetBodyColor(made, headBody.color));
            head.body = made; // later holes cut the result; they are tested against the same shape
        }
    }
    return document.revision() != revisionBefore;
}

BodyId cutRootOf(const Document& document, const BodyId& body) {
    return rootOf(document, body);
}

std::vector<CutTarget> cutTargetsOf(const Document& document, const RecomputeResult& result,
                                    const FeatureRegistry& registry,
                                    const geo::GeometryKernel& kernel, const BodyId& hole,
                                    const geo::MeshKernel* meshKernel) {
    const Knowledge know{document, registry, kernel, result, meshKernel};
    std::vector<CutTarget> targets;
    const BodyResult* tool = resultOf(result, hole);
    const Body* body = document.findBody(hole);
    if (tool == nullptr || body == nullptr || !body->hole) {
        return targets;
    }
    const bool moved = shownPlaceOf(document, registry, kernel, result, hole, meshKernel).moved();
    for (const Head& head : headsOf(document, result)) {
        const bool cutNow = chainContains(document, head.body, hole);
        if (cutNow || (!moved && touches(know, hole, *tool, *head.shape))) {
            targets.push_back({head.body, rootOf(document, head.body), cutNow});
        }
    }
    return targets;
}

} // namespace fission::core
