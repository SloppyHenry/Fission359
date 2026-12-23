// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/mission_context.h"

#include <QString>
#include <QVariant>

#include <algorithm>
#include <set>

#include "fission/features/builtin.h"
#include "fission/ui/document_model.h"
#include "fission/ui/selection_controller.h"

namespace fission::ui {

namespace {

using core::ConditionValue;

/// Queries of the interface state and the entry each one reads.
constexpr std::pair<const char*, const char*> kWords[] = {{"tool", "tool"},
                                                          {"flyout", "flyout"},
                                                          {"card", "card"},
                                                          {"sketch.tool", "sketchTool"},
                                                          {"printcheck.light", "light"}};
constexpr std::pair<const char*, const char*> kSwitches[] = {
    {"sketch.open", "sketchOpen"}, {"project.saved", "saved"}, {"project.exported", "exported"}};

ConditionValue count(std::size_t number) {
    return static_cast<double>(number);
}

std::string hex(const core::Color& color) {
    constexpr const char* digits = "0123456789abcdef";
    std::string text = "#";
    for (const std::uint8_t part : {color.red, color.green, color.blue}) {
        text += digits[part >> 4U];
        text += digits[part & 15U];
    }
    return text;
}

bool isAutomaticCut(const core::Feature& step) {
    const auto automatic = step.texts.find("auto");
    return step.type == "combine" && automatic != step.texts.end() && automatic->second == "yes";
}

/// left, right ... of a box; nothing for other names.
std::optional<double> sideOf(const geo::Bounds& box, const std::string& name) {
    if (name == "left") {
        return box.min.x;
    }
    if (name == "right") {
        return box.max.x;
    }
    if (name == "front") {
        return box.min.y;
    }
    if (name == "back") {
        return box.max.y;
    }
    if (name == "bottom") {
        return box.min.z;
    }
    if (name == "top") {
        return box.max.z;
    }
    return std::nullopt;
}

bool isSide(const std::string& name) {
    return sideOf(geo::Bounds{}, name).has_value();
}

} // namespace

MissionContext::MissionContext(const DocumentModel* model, const SelectionController* selection)
    : m_model(model), m_selection(selection) {
    features::registerBuiltinFeatures(m_registry);
}

core::ConditionLookup MissionContext::lookup() const {
    return [this](const core::ConditionQuery& query) { return value(query); };
}

std::string MissionContext::word(const char* name) const {
    return m_interface.value(QString::fromLatin1(name)).toString().toStdString();
}

bool MissionContext::knownSelector(const std::string& selector) const {
    return selector == "last" || selector == "chosen" || m_registry.find(selector) != nullptr;
}

const core::Feature* MissionContext::step(const std::string& selector) const {
    const core::Document& document = m_model->document();
    const auto& steps = document.features();
    if (selector == "chosen") {
        const int index = m_model->currentStep();
        return index >= 0 && index < static_cast<int>(steps.size())
                   ? &steps[static_cast<std::size_t>(index)]
                   : nullptr;
    }
    const std::size_t end = std::min(document.rollback().value_or(steps.size()), steps.size());
    for (std::size_t i = end; i > 0; --i) {
        const core::Feature& candidate = steps[i - 1];
        if (candidate.suppressed) {
            continue;
        }
        if (selector == "last" ? !isAutomaticCut(candidate) : candidate.type == selector) {
            return &candidate;
        }
    }
    return nullptr;
}

const core::Body* MissionContext::body(const std::string& selector) const {
    const core::Document& document = m_model->document();
    core::BodyId id;
    if (selector == "chosen") {
        const auto& chosen = m_selection != nullptr ? m_selection->selection().items()
                                                    : std::vector<core::SelectionItem>{};
        if (chosen.empty()) {
            return nullptr;
        }
        id = chosen.front().body;
    } else {
        const core::Feature* maker = step(selector);
        if (maker == nullptr || maker->outputs.empty()) {
            return nullptr;
        }
        id = maker->outputs.front();
    }
    // What became of it: a rounding or a cut makes a new body of the one it works on.
    for (std::size_t round = 0; round < document.features().size(); ++round) {
        const auto next = document.consumerOf(id);
        const core::Feature* user = next ? document.findFeature(*next) : nullptr;
        if (user == nullptr || user->outputs.empty()) {
            break;
        }
        id = user->outputs.front();
    }
    return document.findBody(id);
}

std::optional<geo::Bounds> MissionContext::bounds(const core::BodyId& id) const {
    const auto result = m_model->result();
    if (result != m_boundsOf) {
        m_boundsOf = result;
        m_bounds.clear();
        m_volumes.clear();
    }
    const auto known = m_bounds.find(id.value);
    if (known != m_bounds.end()) {
        return known->second;
    }
    const auto box = m_model->bodyBounds(QString::fromStdString(id.value));
    m_bounds.emplace(id.value, box);
    return box;
}

std::optional<double> MissionContext::volumeOf(const core::BodyId& id) const {
    bounds(id); // forgets what belongs to an older result
    const auto known = m_volumes.find(id.value);
    if (known != m_volumes.end()) {
        return known->second;
    }
    const auto volume = m_model->bodyVolume(QString::fromStdString(id.value));
    m_volumes.emplace(id.value, volume);
    return volume;
}

std::optional<ConditionValue> MissionContext::ofStep(const std::string& selector,
                                                     const std::string& name) const {
    if (!knownSelector(selector)) {
        return std::nullopt;
    }
    const bool general = name == "exists" || name == "type" || name == "hole" || name == "colour" ||
                         name == "broken" || isSide(name);
    const auto knows = [&name](const core::FeatureType& type) {
        const auto values = type.parameters();
        const auto words = type.texts();
        return std::any_of(values.begin(), values.end(),
                           [&](const core::ParamSpec& one) { return one.name == name; }) ||
               std::any_of(words.begin(), words.end(),
                           [&](const core::TextFieldSpec& one) { return one.name == name; });
    };
    if (!general) {
        // A value no step of this type (or none at all) has is a typing mistake.
        const core::FeatureType* type = m_registry.find(selector);
        bool known = type != nullptr && knows(*type);
        if (type == nullptr) {
            for (const std::string& id : m_registry.ids()) {
                known = known || knows(*m_registry.find(id));
            }
        }
        if (!known) {
            return std::nullopt;
        }
    }
    const core::Feature* found = step(selector);
    if (name == "exists") {
        return found != nullptr;
    }
    if (found == nullptr) {
        return ConditionValue{};
    }
    if (const auto value = found->texts.find(name); value != found->texts.end()) {
        return value->second;
    }
    const auto result = m_model->result();
    const core::FeatureState* state = result != nullptr ? result->state(found->id) : nullptr;
    if (found->params.contains(name)) {
        const auto value =
            state != nullptr ? state->params.find(name) : core::ResolvedParams::const_iterator{};
        return state != nullptr && value != state->params.end()
                   ? ConditionValue{value->second.value}
                   : ConditionValue{};
    }
    if (name == "type") {
        return found->type;
    }
    if (name == "broken") {
        return state != nullptr && state->status == core::FeatureStatus::error;
    }
    const core::Body* made =
        found->outputs.empty() ? nullptr : m_model->document().findBody(found->outputs.front());
    if (made == nullptr) {
        return ConditionValue{};
    }
    if (name == "hole") {
        return made->hole;
    }
    if (name == "colour") {
        return hex(made->color);
    }
    if (const auto box = bounds(made->id)) {
        if (const auto side = sideOf(*box, name)) {
            return *side;
        }
    }
    return ConditionValue{};
}

std::optional<ConditionValue> MissionContext::ofBody(const std::string& selector,
                                                     const std::string& name) const {
    const bool size = name == "width" || name == "depth" || name == "height" || isSide(name);
    if (!knownSelector(selector) ||
        !(size || name == "exists" || name == "hole" || name == "colour" || name == "volume")) {
        return std::nullopt;
    }
    const core::Body* found = body(selector);
    if (name == "exists") {
        return found != nullptr;
    }
    if (found == nullptr) {
        return ConditionValue{};
    }
    if (name == "hole") {
        return found->hole;
    }
    if (name == "colour") {
        return hex(found->color);
    }
    if (name == "volume") {
        const auto volume = volumeOf(found->id);
        return volume ? ConditionValue(*volume) : ConditionValue{};
    }
    const auto box = bounds(found->id);
    if (!box) {
        return ConditionValue{};
    }
    if (name == "width") {
        return box->max.x - box->min.x;
    }
    if (name == "depth") {
        return box->max.y - box->min.y;
    }
    if (name == "height") {
        return box->max.z - box->min.z;
    }
    return *sideOf(*box, name);
}

std::optional<ConditionValue> MissionContext::value(const core::ConditionQuery& query) const {
    const auto& parts = query.parts;
    if (parts.size() == 2 && parts[0].argument && !parts[1].argument) {
        const std::string& argument = *parts[0].argument;
        if (parts[0].name == "step") {
            return ofStep(argument, parts[1].name);
        }
        if (parts[0].name == "body") {
            return ofBody(argument, parts[1].name);
        }
        if (parts[0].name == "steps" && parts[1].name == "count" &&
            m_registry.find(argument) != nullptr) {
            const auto& steps = m_model->document().features();
            return count(static_cast<std::size_t>(
                std::count_if(steps.begin(), steps.end(), [&](const core::Feature& one) {
                    return one.type == argument && !one.suppressed;
                })));
        }
        return std::nullopt;
    }
    const std::string name = query.text();
    for (const auto& [known, entry] : kWords) {
        if (name == known) {
            return word(entry);
        }
    }
    for (const auto& [known, entry] : kSwitches) {
        if (name == known) {
            return m_interface.value(QString::fromLatin1(entry)).toBool();
        }
    }
    if (name == "steps.count") {
        const auto& steps = m_model->document().features();
        return count(static_cast<std::size_t>(
            std::count_if(steps.begin(), steps.end(), [](const core::Feature& one) {
                return !one.suppressed && !isAutomaticCut(one);
            })));
    }
    if (name == "measures.count") {
        return count(m_model->document().parameters().size());
    }
    if (name == "selection.count") {
        return count(m_selection != nullptr ? static_cast<std::size_t>(m_selection->count()) : 0);
    }
    if (name == "selection.kind") {
        const QVariantList items = m_selection != nullptr ? m_selection->items() : QVariantList{};
        return items.isEmpty() ? std::string()
                               : items.first().toMap().value("kind").toString().toStdString();
    }
    if (name == "bodies.count" || name == "bodies.holes" || name == "bodies.colours") {
        std::size_t solid = 0;
        std::size_t holes = 0;
        std::set<QString> colours;
        for (const QVariant& entry : m_model->bodies()) {
            const QVariantMap one = entry.toMap();
            if (one.value(QStringLiteral("beyond")).toBool()) {
                continue;
            }
            if (one.value(QStringLiteral("hole")).toBool()) {
                ++holes; // also when it is part of a cut already
            } else if (!one.value(QStringLiteral("consumed")).toBool()) {
                ++solid;
                colours.insert(one.value(QStringLiteral("color")).toString());
            }
        }
        return count(name == "bodies.count"   ? solid
                     : name == "bodies.holes" ? holes
                                              : colours.size());
    }
    return std::nullopt;
}

std::optional<MissionContext::Place> MissionContext::place(const std::string& selector,
                                                           const std::string& where) const {
    const core::Feature* maker = step(selector);
    if (maker == nullptr || maker->outputs.empty()) {
        return std::nullopt;
    }
    const auto box = bounds(maker->outputs.front());
    if (!box) {
        return std::nullopt;
    }
    Place place;
    place.at = {(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                (box->min.z + box->max.z) / 2.0};
    place.size =
        std::max({box->max.x - box->min.x, box->max.y - box->min.y, box->max.z - box->min.z});
    if (where == "left" || where == "right") {
        place.at.x = *sideOf(*box, where);
    } else if (where == "front" || where == "back") {
        place.at.y = *sideOf(*box, where);
    } else if (where == "bottom" || where == "top") {
        place.at.z = *sideOf(*box, where);
    }
    return place;
}

} // namespace fission::ui
