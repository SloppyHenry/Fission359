// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Where holes are shown whose body was laid down after the cut (AP-3.6e): the part of the document
// model that translates between the place as seen and the values of the step.

#include <algorithm>
#include <cmath>

#include "fission/geo/error.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

core::ShownPlace DocumentModel::shownPlace(const core::BodyId& body) const {
    if (!m_result) {
        return {};
    }
    core::ShownPlace place = core::shownPlaceOf(m_history.document(), m_registry, *m_kernel,
                                                *m_result, body, m_meshKernel.get());
    if (m_heldPlace && m_heldPlace->first == body) {
        place.move = m_heldPlace->second;
    }
    return place;
}

void DocumentModel::holdPlace(const core::BodyId& body) {
    m_heldPlace.reset();
    m_heldPlace.emplace(body, shownPlace(body).move);
}

void DocumentModel::holdCurrentPlace() {
    const core::Body* body = findBody(bodyOfStep(m_currentStep));
    if (body != nullptr) {
        holdPlace(body->id);
    }
}

geo::Transform3 DocumentModel::currentShownPlace() const {
    const core::Body* body = findBody(bodyOfStep(m_currentStep));
    return body != nullptr ? shownPlace(body->id).move : geo::Transform3{};
}

std::optional<geo::Bounds> DocumentModel::shownBounds(const core::BodyId& id) const {
    const core::Body* body = m_history.document().findBody(id);
    const core::Feature* feature =
        body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
    if (feature == nullptr) {
        return std::nullopt;
    }
    const auto box = boundsOfFeature(*feature);
    const geo::Transform3 place = box ? shownPlace(id).move : geo::Transform3{};
    if (!box || core::isIdentity(place)) {
        return box;
    }
    // Turned by quarters the box stays a box; otherwise the body itself is asked.
    const bool quarters = std::ranges::all_of(place.r, [](const auto& row) {
        return std::ranges::all_of(
            row, [](double value) { return std::abs(value - std::round(value)) < 1e-12; });
    });
    if (quarters) {
        const geo::Point3d a = geo::apply(place, box->min);
        const geo::Point3d b = geo::apply(place, box->max);
        geo::Bounds out;
        out.min = {std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z)};
        out.max = {std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z)};
        return out;
    }
    const core::BodyResult& made = m_result->bodies.at(feature->outputs.front());
    try {
        return made.isFree()
                   ? m_meshKernel->bounds(m_meshKernel->transformed(made.mesh, place))
                   : m_kernel->exactBounds(
                         m_kernel->transformed(geo::NamedSolid{made.solid, {}}, place).solid);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

std::optional<geo::Bounds> DocumentModel::currentShownBounds() const {
    const core::Body* body = findBody(bodyOfStep(m_currentStep));
    return body != nullptr ? shownBounds(body->id) : std::nullopt;
}

std::optional<geo::Point3d> DocumentModel::currentShownTurnCentre() const {
    const auto centre = currentTurnCentre();
    return centre ? std::optional<geo::Point3d>(geo::apply(currentShownPlace(), *centre))
                  : std::nullopt;
}

std::array<std::optional<double>, 3>
DocumentModel::positionAfterShownMove(const std::array<double, 3>& delta) const {
    std::array<std::optional<double>, 3> target;
    const auto position = currentPosition();
    if (!position) {
        return target;
    }
    const geo::Transform3 place = currentShownPlace();
    std::array<double, 3> own = delta;
    if (!core::isIdentity(place)) {
        const geo::Point3d back =
            geo::applyToDirection(core::inverseOf(place), {delta[0], delta[1], delta[2]});
        own = {back.x, back.y, back.z};
        for (double& along : own) {
            along = std::abs(along) < 1e-9 ? 0.0 : along;
        }
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (own[axis] != 0.0) {
            target[axis] = (*position)[axis] + own[axis];
        }
    }
    return target;
}

bool DocumentModel::isWithinReach(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    const int index = bodyIndexOf(bodyId);
    return body != nullptr && body->visible && index >= 0 && index < m_bodies.size() &&
           !m_bodies[index].toMap().value(QStringLiteral("consumed")).toBool();
}

QVariantList DocumentModel::shownHandles(QVariantList handles) const {
    const geo::Transform3 place = handles.isEmpty() ? geo::Transform3{} : currentShownPlace();
    if (core::isIdentity(place)) {
        return handles;
    }
    const auto put = [](QVariantMap& handle, const QString& x, const QString& y, const QString& z,
                        const auto& moved) {
        const geo::Point3d to =
            moved({handle[x].toDouble(), handle[y].toDouble(), handle[z].toDouble()});
        handle[x] = to.x;
        handle[y] = to.y;
        handle[z] = to.z;
    };
    const auto point = [&place](const geo::Point3d& p) { return geo::apply(place, p); };
    const auto way = [&place](const geo::Point3d& p) { return geo::applyToDirection(place, p); };
    for (QVariant& entry : handles) {
        QVariantMap handle = entry.toMap();
        put(handle, QStringLiteral("x"), QStringLiteral("y"), QStringLiteral("z"), point);
        put(handle, QStringLiteral("dx"), QStringLiteral("dy"), QStringLiteral("dz"), way);
        put(handle, QStringLiteral("riseDx"), QStringLiteral("riseDy"), QStringLiteral("riseDz"),
            way);
        entry = handle;
    }
    return handles;
}

} // namespace fission::ui
