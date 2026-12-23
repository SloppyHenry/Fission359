// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// What all steps that work on a body have in common: the body goes on being the same one for the
// person, and a hole stays a hole (rule 13).

#include <algorithm>

#include "fission/core/body_edit.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

bool DocumentModel::usedUp(const core::BodyId& body) const {
    return core::usedUpBy(m_history.document(), body).has_value();
}

bool DocumentModel::finishBodyEdit(const std::vector<core::BodyId>& edited) {
    const core::Document& document = m_history.document();
    const bool holes = std::ranges::any_of(edited, [&document](const core::BodyId& id) {
        const core::Body* body = document.findBody(id);
        return body != nullptr && body->hole &&
               (core::bodyNow(document, id) != std::vector{id} ||
                std::ranges::any_of(document.features(), [&id](const core::Feature& step) {
                    return core::isAutoCut(step) &&
                           std::ranges::find(step.inputs, id) != step.inputs.end();
                }));
    });
    if (!holes) {
        m_history.commitTransaction(); // as with every step on a solid body
        return true;
    }
    m_liveCutTimer.stop();
    const core::EditRefusal refusal = core::finishBodyEdit(m_history, m_registry, *m_kernel,
                                                           m_cutCache, m_meshKernel.get(), edited);
    if (refusal == core::EditRefusal::none) {
        m_history.commitTransaction();
        return true;
    }
    m_history.cancelTransaction();
    documentChanged();
    emit historyChanged();
    emit bodyEditRefused(refusal == core::EditRefusal::goesThrough
                             ? QStringLiteral("holeGoesThrough")
                             : QStringLiteral("holeCannotCut"));
    return false;
}

bool DocumentModel::carryOntoPlace(const core::BodyId& from,
                                   const std::optional<core::FeatureId>& place) {
    const core::Feature* step = place ? m_history.document().findFeature(*place) : nullptr;
    const core::Body* body = m_history.document().findBody(from);
    if (step == nullptr || step->outputs.empty() || body == nullptr) {
        return false;
    }
    const core::Body before = *body;
    return core::carryBody(m_history, before, core::BodyId(step->outputs.front()));
}

// Material taken out of a hole, or holes put together, are a hole; a hole with material is not.
bool DocumentModel::resultIsHole(const std::vector<core::BodyId>& bodies,
                                 const QString& mode) const {
    const auto isHole = [this](const core::BodyId& id) {
        const core::Body* body = m_history.document().findBody(id);
        return body != nullptr && body->hole;
    };
    return mode == QLatin1String("subtract") ? isHole(bodies.front())
                                             : std::ranges::all_of(bodies, isHole);
}

} // namespace fission::ui
