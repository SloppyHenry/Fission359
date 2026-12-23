// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Parts of the library and groups of the recipe (AP-5.3, ADR-0017).

#include <algorithm>
#include <cmath>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "fission/core/body_looks.h"
#include "fission/core/commands.h"
#include "fission/core/docking.h"
#include "fission/core/part.h"
#include "fission/core/resolve.h"
#include "fission/geo/error.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

namespace {

core::PlacementFn placementsOf(const core::Document& document, const core::FeatureRegistry& types,
                               const core::RecomputeResult& result) {
    return [&](const std::string& name) {
        return core::placementOf(document, types, result.features, name);
    };
}

std::vector<geo::NamedFace> namesOf(const core::BodyResult& body) {
    std::vector<geo::NamedFace> names;
    names.reserve(body.faces.size());
    for (const core::BodyFace& face : body.faces) {
        names.push_back({face.faceId, face.name});
    }
    return names;
}

double distance(const geo::Point3d& a, const geo::Point3d& b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
}

} // namespace

const core::BodyResult* DocumentModel::dockableBody(const QString& body) const {
    if (!m_result) {
        return nullptr;
    }
    const auto found = m_result->bodies.find(core::BodyId{body.toStdString()});
    return found == m_result->bodies.end() || found->second.stale || found->second.isFree()
               ? nullptr
               : &found->second;
}

bool DocumentModel::bodyIsUsedUp(const QString& body) const {
    return m_history.document().consumerOf(core::BodyId{body.toStdString()}).has_value();
}

bool DocumentModel::bodyIsFreeForm(const QString& body) const {
    if (!m_result) {
        return false;
    }
    const auto found = m_result->bodies.find(core::BodyId{body.toStdString()});
    return found != m_result->bodies.end() && found->second.isFree();
}

std::vector<DocumentModel::DockSpot> DocumentModel::tipsOfBody(const QString& body) const {
    std::vector<DockSpot> spots;
    const core::BodyResult* found = dockableBody(body);
    const core::Document& document = m_history.document();
    // Looking at every face of a body takes a moment: only where a step makes tips at all.
    if (found == nullptr ||
        std::ranges::none_of(document.features(), [&](const core::Feature& step) {
            const core::FeatureType* type = m_registry.find(step.type);
            const core::FeatureState* state = m_result->state(step.id);
            return type != nullptr && state != nullptr && !state->params.empty() &&
                   !type->tips(state->params).empty();
        })) {
        return spots;
    }
    try {
        const std::vector<geo::NamedFace> names = namesOf(*found);
        const core::BodyLooks looks =
            core::describeBody(found->faces, m_kernel->signatures(found->solid));
        for (const core::FoundTip& tip : core::tipsOf(document, m_registry, *m_result, looks)) {
            try {
                spots.push_back(
                    {body, tip.ref, core::dockFrame(*m_kernel, found->solid, names, tip.target)});
            } catch (const geo::GeometryError&) { // NOLINT(bugprone-empty-catch)
                // Nothing can be put on this one.
            }
        }
    } catch (const geo::GeometryError&) {
        return {};
    }
    return spots;
}

std::optional<DocumentModel::DockSpot>
DocumentModel::dockSpot(const QString& body, const QString& kind, int number) const {
    const core::BodyResult* found = dockableBody(body);
    const bool edge = kind == QLatin1String("edge");
    if (found == nullptr || number <= 0 || (!edge && kind != QLatin1String("face"))) {
        return std::nullopt;
    }
    const auto wanted = edge ? core::ElementKind::edge : core::ElementKind::face;
    const auto id = static_cast<std::uint32_t>(number);
    try {
        const std::vector<geo::NamedFace> names = namesOf(*found);
        const core::BodyLooks looks =
            core::describeBody(found->faces, m_kernel->signatures(found->solid));
        // The edge or rounding of a tip means the tip.
        for (const core::FoundTip& tip :
             core::tipsOf(m_history.document(), m_registry, *m_result, looks)) {
            if (tip.target.kind == wanted && tip.target.id == id) {
                return DockSpot{body, tip.ref,
                                core::dockFrame(*m_kernel, found->solid, names, tip.target)};
            }
        }
        const auto& list = edge ? looks.edges : looks.faces;
        const auto look = std::ranges::find(list, id, &core::NamedLook::id);
        if (look == list.end()) {
            return std::nullopt;
        }
        const auto placements = placementsOf(m_history.document(), m_registry, *m_result);
        auto ref = core::makeRef(looks, wanted, id, placements(look->name));
        if (!ref) {
            return std::nullopt; // without a name it could not be found again
        }
        core::ResolvedRef target;
        target.kind = wanted;
        target.element = look->name;
        target.id = id;
        return DockSpot{body, std::move(*ref),
                        core::dockFrame(*m_kernel, found->solid, names, target)};
    } catch (const geo::GeometryError&) {
        return std::nullopt; // round, curved: nothing to put a part on
    }
}

std::vector<DocumentModel::DockSpot> DocumentModel::edgesOfFace(const QString& body,
                                                                int face) const {
    std::vector<DockSpot> spots;
    const core::BodyResult* found = dockableBody(body);
    if (found == nullptr) {
        return spots;
    }
    try {
        const std::vector<geo::NamedFace> names = namesOf(*found);
        const auto own =
            std::ranges::find(names, static_cast<std::uint32_t>(face), &geo::NamedFace::faceId);
        if (own == names.end()) {
            return spots;
        }
        const core::BodyLooks looks =
            core::describeBody(found->faces, m_kernel->signatures(found->solid));
        const auto placements = placementsOf(m_history.document(), m_registry, *m_result);
        constexpr std::size_t kMost = 200;
        for (const core::NamedLook& edge : looks.edges) {
            if (edge.look.shape != core::ElementShape::line ||
                std::ranges::find(edge.look.neighbours, own->role) == edge.look.neighbours.end()) {
                continue;
            }
            auto ref =
                core::makeRef(looks, core::ElementKind::edge, edge.id, placements(edge.name));
            if (!ref) {
                continue;
            }
            core::ResolvedRef target;
            target.kind = core::ElementKind::edge;
            target.element = edge.name;
            target.id = edge.id;
            try {
                spots.push_back({body, std::move(*ref),
                                 core::dockFrame(*m_kernel, found->solid, names, target)});
            } catch (const geo::GeometryError&) { // NOLINT(bugprone-empty-catch)
                // Not between two flat faces.
            }
            if (spots.size() >= kMost) {
                break;
            }
        }
    } catch (const geo::GeometryError&) {
        return {};
    }
    return spots;
}

double DocumentModel::lowestOf(const core::Part& part) const {
    try {
        core::RecomputeCache cache;
        const auto result = core::recompute(part.document, m_registry, *m_kernel, cache, {},
                                            m_sketchSolver.get(), m_meshKernel.get());
        const auto body = core::bodyOf(part.document);
        if (result && body && result->bodies.contains(*body)) {
            const core::BodyResult& made = result->bodies.at(*body);
            return made.isFree() ? m_meshKernel->bounds(made.mesh).min.z
                                 : m_kernel->exactBounds(made.solid).min.z;
        }
    } catch (const geo::GeometryError&) {
        return 0.0;
    }
    return 0.0;
}

// Two arrows that push the part along its place and across it, and a ring that turns it (rule 1).
// They stand clear of the part, which would hide them otherwise.
QVariantList DocumentModel::dockHandles(const core::Feature& feature,
                                        const core::FeatureState& state) const {
    const auto target = state.refs.find(std::string(core::kDockSlot));
    if (feature.inputs.size() != 2 || feature.outputs.empty() || target == state.refs.end() ||
        target->second.empty() || target->second.front().id == 0) {
        return {};
    }
    const auto body = m_result->bodies.find(feature.inputs[1]);
    const auto part = m_result->bodies.find(feature.outputs.front());
    if (body == m_result->bodies.end() || body->second.isFree() || part == m_result->bodies.end() ||
        part->second.isFree()) {
        return {};
    }
    const auto number = [&](const char* name) {
        const auto found = state.params.find(name);
        return found == state.params.end() ? 0.0 : found->second.value;
    };
    core::DockFrame frame;
    geo::Bounds box;
    try {
        frame = core::dockFrame(*m_kernel, body->second.solid, namesOf(body->second),
                                target->second.front());
        box = m_kernel->bounds(part->second.solid);
    } catch (const geo::GeometryError&) {
        return {};
    }
    const auto anchor = feature.texts.find("anchor");
    const bool atStart = anchor != feature.texts.end() && anchor->second == "start";
    const auto from = [](const geo::Point3d& p, const geo::Point3d& way, double by) {
        return geo::Point3d{p.x + way.x * by, p.y + way.y * by, p.z + way.z * by};
    };
    geo::Point3d at =
        from(frame.at, frame.side, number("along") - (atStart ? frame.length / 2.0 : 0.0));
    at = from(at, frame.across, number("across"));
    at = from(at, frame.out, number("away"));
    // How far the part reaches from there.
    const auto reach = [&](const geo::Point3d& way) {
        double far = 0.0;
        for (int corner = 0; corner < 8; ++corner) {
            const geo::Point3d p{(corner & 1) != 0 ? box.max.x : box.min.x,
                                 (corner & 2) != 0 ? box.max.y : box.min.y,
                                 (corner & 4) != 0 ? box.max.z : box.min.z};
            far = std::max(far, (p.x - at.x) * way.x + (p.y - at.y) * way.y + (p.z - at.z) * way.z);
        }
        return far;
    };
    const double aside = std::max(3.0, 0.1 * box.diagonal());
    const auto entry = [&](const char* parameter, const char* kind, const geo::Point3d& origin,
                           const geo::Point3d& way, const geo::Point3d& rise) {
        QVariantMap handle;
        handle[QStringLiteral("parameter")] = QLatin1String(parameter);
        handle[QStringLiteral("kind")] = QLatin1String(kind);
        handle[QStringLiteral("role")] = QStringLiteral("size");
        handle[QStringLiteral("x")] = origin.x;
        handle[QStringLiteral("y")] = origin.y;
        handle[QStringLiteral("z")] = origin.z;
        handle[QStringLiteral("dx")] = way.x;
        handle[QStringLiteral("dy")] = way.y;
        handle[QStringLiteral("dz")] = way.z;
        handle[QStringLiteral("sign")] = 1.0;
        handle[QStringLiteral("travel")] = 1.0;
        handle[QStringLiteral("rise")] = 0.0;
        handle[QStringLiteral("riseDx")] = rise.x;
        handle[QStringLiteral("riseDy")] = rise.y;
        handle[QStringLiteral("riseDz")] = rise.z;
        handle[QStringLiteral("extent")] = 0.0;
        handle[QStringLiteral("value")] = number(parameter);
        return handle;
    };
    const double sideways = reach(frame.side) + aside;
    const double crossways = reach(frame.across) + aside;
    QVariantList handles;
    handles.push_back(
        entry("along", "distance", from(at, frame.side, sideways), frame.side, frame.out));
    handles.push_back(
        entry("across", "distance", from(at, frame.across, crossways), frame.across, frame.out));
    // The dot of the ring starts between the two arrows, on the far side of both.
    const double half = std::sqrt(0.5);
    const auto diagonal = [&](double onSide, double onAcross) {
        return geo::Point3d{half * (onSide * frame.side.x + onAcross * frame.across.x),
                            half * (onSide * frame.side.y + onAcross * frame.across.y),
                            half * (onSide * frame.side.z + onAcross * frame.across.z)};
    };
    QVariantMap ring = entry("turn", "angle", at, diagonal(-1.0, -1.0), diagonal(1.0, -1.0));
    ring[QStringLiteral("extent")] = std::max(sideways, crossways) + aside;
    ring[QStringLiteral("turns")] = true;
    ring[QStringLiteral("perValue")] = 1.0;
    handles.push_back(ring);
    return handles;
}

bool DocumentModel::putPart(const core::Part& part, const core::PartPlace& place,
                            const QString& language) {
    const bool already = m_placing;
    if (already) {
        m_liveCutTimer.stop();
        m_history.cancelTransaction();
    }
    const std::string words = language.toStdString();
    m_history.beginTransaction({"insertPart", {{"name", core::textIn(part.info.name, words)}}});
    core::PartPlace here = place;
    here.clearance = printerClearance();
    const auto made = core::insertPart(m_history, m_registry, part, here, words);
    if (!made) {
        m_history.cancelTransaction();
        m_placing = false;
        rebuildMeasures();
        documentChanged();
        if (already) {
            emit placingChanged();
        }
        return false;
    }
    m_placing = true;
    m_placingFeature = made->placed;
    m_placingZ = m_workplaneZ;
    m_placingSurface = m_workplaneBody;
    m_placingOnFace = false;
    m_freshSeat.reset();
    m_currentFeature = made->placed;
    rebuildMeasures();
    documentChanged();
    if (!already) {
        emit placingChanged();
    }
    return true;
}

bool DocumentModel::shiftPart(const std::map<std::string, double>& values) {
    if (!m_placing) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    bool done = true;
    for (const auto& [name, value] : values) {
        done = setValueQuietly(m_placingFeature, name.c_str(), value) && done;
    }
    if (m_history.document().revision() != before) {
        documentChanged();
        scheduleLiveCuts();
    }
    return done;
}

QString DocumentModel::placingGroup() const {
    const core::StepGroup* group =
        m_placing ? m_history.document().groupOf(m_placingFeature) : nullptr;
    return group != nullptr ? QString::fromStdString(group->id.value) : QString();
}

bool DocumentModel::putOnNearestTip(int index) {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size()) || !m_result) {
        return false;
    }
    const core::Feature& step = steps[static_cast<std::size_t>(index)];
    const auto slot = step.refs.find(std::string(core::kDockSlot));
    if (step.type != core::kDockType || step.inputs.size() < 2 || slot == step.refs.end() ||
        slot->second.empty()) {
        return false;
    }
    const core::PersistentRef& old = slot->second.front();
    // Where the tip would be now, seen from the step that made it.
    const core::RefGhost ghost = core::ghostOf(
        old, core::placementOf(m_history.document(), m_registry, m_result->features, old.name));
    if (ghost.points.empty()) {
        return false;
    }
    geo::Point3d was;
    for (const geo::Point3d& point : ghost.points) {
        was.x += point.x / static_cast<double>(ghost.points.size());
        was.y += point.y / static_cast<double>(ghost.points.size());
        was.z += point.z / static_cast<double>(ghost.points.size());
    }
    const auto tips = tipsOfBody(QString::fromStdString(step.inputs[1].value));
    const auto nearest = std::ranges::min_element(
        tips, {}, [&](const DockSpot& tip) { return distance(tip.frame.at, was); });
    if (nearest == tips.end()) {
        return false;
    }
    if (!executeWithCuts(core::makeSetFeatureRefs(step.id, slot->first, {nearest->ref}),
                         {"nextTip", {{"type", step.type}}})) {
        return false;
    }
    documentChanged();
    return true;
}

void DocumentModel::describeDock(const core::Feature& step, QVariantMap& entry) const {
    const auto slot = step.refs.find(std::string(core::kDockSlot));
    if (step.type != core::kDockType || slot == step.refs.end() || slot->second.empty()) {
        return;
    }
    const core::PersistentRef& ref = slot->second.front();
    const bool tip = core::tipNumber(ref.name).has_value();
    entry[QStringLiteral("dockOn")] = tip ? QStringLiteral("tip")
                                      : ref.kind == core::ElementKind::edge
                                          ? QStringLiteral("edge")
                                          : QStringLiteral("face");
    const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
    if (tip && state != nullptr && state->issue &&
        state->issue->code == core::FeatureIssueCode::referenceNeedsHelp &&
        step.inputs.size() > 1) {
        entry[QStringLiteral("otherTip")] =
            !tipsOfBody(QString::fromStdString(step.inputs[1].value)).empty();
    }
}

QVariantList DocumentModel::groups() const {
    QVariantList list;
    const core::Document& document = m_history.document();
    const auto& parameters = document.parameters();
    for (const core::StepGroup& group : document.groups()) {
        QVariantMap entry;
        entry[QStringLiteral("id")] = QString::fromStdString(group.id.value);
        entry[QStringLiteral("name")] = QString::fromStdString(group.name);
        entry[QStringLiteral("part")] = QString::fromStdString(group.part);
        entry[QStringLiteral("kit")] =
            group.kit ? QString::fromStdString(group.kit->kit) : QString();
        std::set<std::size_t> members;
        QVariantList steps;
        for (const core::FeatureId& id : group.steps) {
            if (const auto at = document.indexOf(id)) {
                members.insert(*at);
            }
        }
        for (const std::size_t at : members) {
            steps.push_back(static_cast<int>(at));
        }
        entry[QStringLiteral("steps")] = steps;
        // Its measures: the ones its steps use, also by way of other measures.
        std::set<std::size_t> used;
        for (bool grew = true; grew;) {
            grew = false;
            for (std::size_t i = 0; i < parameters.size(); ++i) {
                if (used.contains(i)) {
                    continue;
                }
                const core::Document::MeasureUse use = document.usesOfParameter(parameters[i].name);
                if (std::ranges::any_of(use.steps,
                                        [&](std::size_t at) { return members.contains(at); }) ||
                    std::ranges::any_of(use.measures,
                                        [&](std::size_t at) { return used.contains(at); })) {
                    used.insert(i);
                    grew = true;
                }
            }
        }
        QStringList measures;
        for (const std::size_t i : used) {
            measures << QString::fromStdString(parameters[i].name);
        }
        entry[QStringLiteral("measures")] = measures;
        list.push_back(entry);
    }
    return list;
}

bool DocumentModel::renameGroup(const QString& id, const QString& name) {
    if (!m_history.execute(core::makeSetGroupName(core::GroupId{id.toStdString()},
                                                  name.trimmed().toStdString()))) {
        return false;
    }
    documentChanged(false);
    return true;
}

bool DocumentModel::dissolveGroup(const QString& id) {
    if (!m_history.execute(core::makeRemoveGroup(core::GroupId{id.toStdString()}))) {
        return false;
    }
    documentChanged(false);
    return true;
}

QVariantMap DocumentModel::deletionOfGroup(const QString& id) const {
    const core::StepGroup* group = m_history.document().findGroup(core::GroupId{id.toStdString()});
    return deletionOf(group != nullptr ? group->steps : std::vector<core::FeatureId>{});
}

} // namespace fission::ui
