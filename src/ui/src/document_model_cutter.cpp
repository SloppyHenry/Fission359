// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Cookie cutters (AP-4.5d): from an area of a sketch, or from a picture in one step.

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/commands.h"
#include "fission/core/scaling.h"
#include "fission/features/sketch_regions.h"
#include "fission/geo/error.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

namespace {

constexpr std::size_t kMostCutters = 12; // more separate shapes than this are no cookies

core::FeatureDraft cutterDraft(const core::FeatureType& type, const std::string& sketch,
                               const std::string& region, double nozzle) {
    core::FeatureDraft draft = core::defaultDraft(type);
    draft.texts["sketch"] = sketch;
    draft.texts["region"] = region;
    draft.params.at("nozzle").expression = core::numberText(nozzle);
    draft.params.at("blade").expression = core::numberText(std::max(1.0, 2.0 * nozzle));
    draft.newBodies = 1;
    return draft;
}

bool insidePolygon(const std::vector<geo::Point2d>& loop, const geo::Point2d& p) {
    bool in = false;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        const geo::Point2d& a = loop[i];
        const geo::Point2d& b = loop[i + 1];
        if ((a.y <= p.y) != (b.y <= p.y) && p.x < a.x + (p.y - a.y) / (b.y - a.y) * (b.x - a.x)) {
            in = !in;
        }
    }
    return in;
}

// The areas that lie in no other one, the largest first: a drawing in outlines is a ring, and what
// is drawn inside of it belongs to it.
std::vector<std::string> separateShapes(const geo::GeometryKernel& kernel,
                                        const core::SketchData& sketch) {
    const auto all = features::computeSketchRegions(kernel, sketch).regions;
    std::vector<const features::SketchRegionInfo*> outer;
    for (const features::SketchRegionInfo& one : all) {
        const bool within = std::ranges::any_of(all, [&](const features::SketchRegionInfo& other) {
            return &other != &one && insidePolygon(other.shape.outer.polygon, one.shape.inside) &&
                   !insidePolygon(one.shape.outer.polygon, other.shape.outer.polygon.front());
        });
        if (!within) {
            outer.push_back(&one);
        }
    }
    std::ranges::stable_sort(
        outer, [](const auto* a, const auto* b) { return a->shape.area > b->shape.area; });
    std::vector<std::string> ids;
    for (const features::SketchRegionInfo* one : outer) {
        ids.push_back(one->id);
    }
    return ids;
}

} // namespace

QString DocumentModel::addCookieCutter(const QString& sketchStep, const QString& regionId) {
    const core::FeatureType* type = m_registry.find("cookieCutter");
    if (type == nullptr || !m_result) {
        return {};
    }
    const auto sketch = m_result->sketches.find(core::FeatureId{sketchStep.toStdString()});
    if (sketch == m_result->sketches.end() || !sketch->second.plane) {
        return {};
    }
    m_history.beginTransaction({"cookieCutter", {}});
    const auto id = m_history.addFeature(
        cutterDraft(*type, sketchStep.toStdString(), regionId.toStdString(), nozzle()));
    const core::Feature* step = id ? m_history.document().findFeature(*id) : nullptr;
    if (step == nullptr || step->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const QString body = QString::fromStdString(step->outputs.front().value);
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return body;
}

DocumentModel::ImportedCutters DocumentModel::addImportedCutters(const QString& fileName,
                                                                 std::vector<std::uint8_t> bytes,
                                                                 core::SketchData sketch) {
    ImportedCutters result;
    const core::FeatureType* sketchType = m_registry.find("sketch");
    const core::FeatureType* type = m_registry.find("cookieCutter");
    if (sketchType == nullptr || type == nullptr || sketch.elements.empty() ||
        !sketch.consistent() || m_history.inTransaction()) {
        return result;
    }
    std::vector<std::string> shapes;
    try {
        shapes = separateShapes(*m_kernel, sketch);
    } catch (const geo::GeometryError&) {
        return result;
    }
    if (shapes.empty()) {
        return result;
    }
    result.left = static_cast<int>(shapes.size() - std::min(shapes.size(), kMostCutters));
    shapes.resize(std::min(shapes.size(), kMostCutters));

    core::FeatureDraft draft = core::defaultDraft(*sketchType);
    draft.sketch = std::move(sketch);
    std::vector<core::ImportedPart> parts;
    parts.push_back({std::move(draft), {}, std::nullopt});
    const std::size_t steps = m_history.document().features().size();
    m_history.beginTransaction({"cookieCutter", {}});
    bool good = m_history.execute(
        core::makeImportFile(fileName.toStdString(), std::move(bytes), std::move(parts)));
    good = good && m_history.document().features().size() > steps;
    if (good) {
        const core::Feature& drawing = m_history.document().features()[steps];
        const std::string drawingId = drawing.id.value;
        result.asset = QString::fromStdString(drawing.texts.at("asset"));
        for (const std::string& shape : shapes) {
            const auto id = m_history.addFeature(cutterDraft(*type, drawingId, shape, nozzle()));
            const core::Feature* step = id ? m_history.document().findFeature(*id) : nullptr;
            if (step == nullptr || step->outputs.empty()) {
                good = false;
                break;
            }
            result.made.push_back(QString::fromStdString(step->outputs.front().value));
        }
    }
    if (!good) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return result;
}

bool DocumentModel::fixCookieCutter(int index, const QString& way) {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size()) || !m_result ||
        m_history.inTransaction()) {
        return false;
    }
    const core::Feature& step = steps[static_cast<std::size_t>(index)];
    const core::FeatureState* state = m_result->state(step.id);
    if (step.type != "cookieCutter" || state == nullptr || !state->hint ||
        state->hint->code != core::FeatureIssueCode::cutterNarrow) {
        return false;
    }
    const auto number = [&](const char* name) {
        const auto found = state->hint->numbers.find(name);
        return found != state->hint->numbers.end() ? found->second : 0.0;
    };
    if (way == QLatin1String("thinner")) {
        return number("blade") > 0.0 &&
               setStepValue(index, QStringLiteral("blade"),
                            QString::fromStdString(core::numberText(number("blade"))));
    }
    const double factor = number("factor");
    const core::Feature* drawing =
        m_history.document().findFeature(core::FeatureId{step.texts.at("sketch")});
    if (way != QLatin1String("larger") || !(factor > 1.0) || drawing == nullptr ||
        !drawing->sketch || drawing->sketch->elements.empty()) {
        return false;
    }
    const core::SketchData sketch = *drawing->sketch;
    if (std::ranges::any_of(sketch.elements,
                            [](const core::SketchElement& e) { return e.link.has_value(); })) {
        return false;
    }
    // About its middle, so that it stays where it is; a kaleidoscope about its own centre.
    core::SketchPoint low = sketch.elements.front().points.front();
    core::SketchPoint high = low;
    for (const core::SketchElement& element : sketch.elements) {
        for (const core::SketchPoint& p : element.points) {
            low = {std::min(low.u, p.u), std::min(low.v, p.v)};
            high = {std::max(high.u, p.u), std::max(high.v, p.v)};
        }
    }
    const core::SketchPoint middle =
        sketch.kaleidoscope ? sketch.kaleidoscope->centre
                            : core::SketchPoint{0.5 * (low.u + high.u), 0.5 * (low.v + high.v)};
    const core::FeatureId id = drawing->id;
    m_history.beginTransaction({"scaleSketch", {}});
    bool good = true;
    for (const core::SketchMeasure& measure : sketch.measures) {
        if (measure.kind == core::sketchMeasureKindWord(geo::SketchMeasureKind::angle)) {
            continue;
        }
        const auto text =
            core::scaledExpression(measure.value.expression, core::QuantityKind::length, factor);
        good = good && text && m_sketchSolver != nullptr &&
               m_history.execute(core::makeSetSketchMeasure(
                   id, measure.id, *text, measure.lastValue * factor, *m_sketchSolver));
    }
    std::vector<core::SketchPointMove> moves;
    for (const core::SketchElement& element : sketch.elements) {
        core::SketchPointMove move{element.id, element.points};
        for (core::SketchPoint& p : move.points) {
            p = {middle.u + factor * (p.u - middle.u), middle.v + factor * (p.v - middle.v)};
        }
        moves.push_back(std::move(move));
    }
    good = good && m_history.execute(core::makeMoveSketchPoints(id, std::move(moves)));
    if (!good) {
        m_history.cancelTransaction();
        return false;
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

} // namespace fission::ui
