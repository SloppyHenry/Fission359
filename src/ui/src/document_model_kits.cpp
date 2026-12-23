// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Kits in the document (AP-5.8, ADR-0018).

#include "fission/core/kit.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

const core::StepGroup* DocumentModel::stepGroup(const QString& id) const {
    return m_history.document().findGroup(core::GroupId{id.toStdString()});
}

std::set<std::string> DocumentModel::changedKitRoles(const QString& group) const {
    const core::StepGroup* found = stepGroup(group);
    return found != nullptr ? core::changedRoles(m_history.document(), m_registry, *found)
                            : std::set<std::string>{};
}

core::Lettering DocumentModel::letteringOf(const std::string& text, const std::string& font,
                                           const std::string& style) const {
    return core::letteringOf(*m_kernel, text, font, style);
}

core::KitOutcome DocumentModel::applyKit(const core::Kit& kit, const core::KitTools& tools,
                                         const core::KitRequest& request,
                                         core::CommandDescription label) {
    if (m_placing) {
        cancelPlacing();
    }
    m_history.beginTransaction(label);
    core::KitOutcome outcome = core::applyKit(m_history, kit, tools, request, std::move(label));
    if (outcome.state != core::KitOutcome::State::done) {
        m_history.cancelTransaction();
        return outcome;
    }
    finishTransaction(); // a hole that is there cuts the new body too
    rebuildMeasures();
    documentChanged();
    return outcome;
}

} // namespace fission::ui
