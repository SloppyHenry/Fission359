// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QVariantMap>

#include <map>
#include <memory>
#include <optional>
#include <string>

#include "fission/core/condition.h"
#include "fission/core/feature_type.h"
#include "fission/core/recompute.h"
#include "fission/geo/kernel.h"

namespace fission::ui {

class DocumentModel;
class SelectionController;

/// The read model of the missions (AP-5.1): answers the queries of their conditions from the
/// document, its last result, the choice and what the interface reports. Only reads. Lengths
/// are millimetres whatever unit is shown.
///
/// The queries (docs: `docs/arbeitspakete/anleitungen/AP-5.1.md`):
///  - `bodies.count`, `bodies.holes`, `bodies.colours`, `steps.count`, `steps(box).count`,
///    `measures.count`, `selection.count`, `selection.kind`
///  - `step(S).exists|type|hole|colour|broken`, its box `left right front back bottom top`, and
///    every value and word of the step (`step(box).width`, `step(text).text`)
///  - `body(S).exists|hole|colour|width|depth|height|volume|left|right|front|back|bottom|top` of
///  the
///    body as it is now, after all later steps
///  - `tool`, `flyout`, `card`, `sketch.open`, `sketch.tool`, `printcheck.light`,
///    `project.saved`, `project.exported`
/// S is `last` (the last step the person made, not the automatic cuts of holes), `chosen`, or a
/// type of step such as `box`: the last step of that type.
class MissionContext {
public:
    explicit MissionContext(const DocumentModel* model, const SelectionController* selection);

    /// What only the interface knows: tool, flyout, card (words), sketchOpen (yes/no),
    /// sketchTool, light, saved, exported. Missing entries are empty words and "no".
    void setInterfaceState(const QVariantMap& state) { m_interface = state; }

    std::optional<core::ConditionValue> value(const core::ConditionQuery& query) const;
    core::ConditionLookup lookup() const;

    /// A place on the body the step `selector` made, for the frame of the guide.
    struct Place {
        geo::Point3d at;
        double size = 0.0; ///< The longest side of the body's box.
    };
    std::optional<Place> place(const std::string& selector, const std::string& where) const;

private:
    const core::Feature* step(const std::string& selector) const;
    const core::Body* body(const std::string& selector) const;
    std::optional<geo::Bounds> bounds(const core::BodyId& id) const;
    std::optional<double> volumeOf(const core::BodyId& id) const;
    std::optional<core::ConditionValue> ofStep(const std::string& selector,
                                               const std::string& name) const;
    std::optional<core::ConditionValue> ofBody(const std::string& selector,
                                               const std::string& name) const;
    bool knownSelector(const std::string& selector) const;
    std::string word(const char* name) const;

    const DocumentModel* m_model;
    const SelectionController* m_selection;
    core::FeatureRegistry m_registry;
    QVariantMap m_interface;
    /// The boxes of the bodies of one result: they are asked for again and again.
    mutable std::shared_ptr<const core::RecomputeResult> m_boundsOf;
    mutable std::map<std::string, std::optional<geo::Bounds>> m_bounds;
    mutable std::map<std::string, std::optional<double>> m_volumes;
};

} // namespace fission::ui
