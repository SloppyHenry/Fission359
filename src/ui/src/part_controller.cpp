// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/part_controller.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QLineF>
#include <QStringList>

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

#include "fission/io/part_file.h"
#include "fission/render/picking.h"
#include "fission/ui/snap_session.h"

namespace fission::ui {

namespace {

double dot(const geo::Point3d& a, const geo::Point3d& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
geo::Point3d minus(const geo::Point3d& a, const geo::Point3d& b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
geo::Point3d along(const geo::Point3d& from, const geo::Point3d& way, double by) {
    return {from.x + way.x * by, from.y + way.y * by, from.z + way.z * by};
}

/// The distance of `p` from the piece of line a-b.
double distanceTo(QPointF p, QPointF a, QPointF b) {
    const QPointF way = b - a;
    const double length = QPointF::dotProduct(way, way);
    const double t =
        length > 0.0 ? std::clamp(QPointF::dotProduct(p - a, way) / length, 0.0, 1.0) : 0.0;
    return QLineF(p, a + t * way).length();
}

QString wordsIn(const core::LocalText& text, const QString& language) {
    return QString::fromStdString(core::textIn(text, language.toStdString()));
}

// Where a part of the library is listed: what is needed most comes first and is seen without
// scrolling, special ones last. One that is not named here follows after them.
std::size_t rankOf(const std::string& key) {
    constexpr std::array<std::string_view, 13> kOrder{
        "eyelet",        "screwHoles",   "feet",      "hinge",      "cableClip",
        "wallHook",      "magnetPocket", "screwBoss", "gripRecess", "logoPlate",
        "cornerBracket", "snapHook",     "snapCatch"};
    return static_cast<std::size_t>(std::ranges::find(kOrder, key) - kOrder.begin());
}

} // namespace

PartController::PartController(DocumentModel* model, QObject* parent)
    : QObject(parent), m_model(model) {
    const QString folder = QStringLiteral(":/fission/parts");
    for (const QString& name :
         QDir(folder).entryList({QStringLiteral("*.fissionpart")}, QDir::Files, QDir::Name)) {
        QFile file(folder + QLatin1Char('/') + name);
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray bytes = file.readAll();
        auto opened = io::openPart(std::vector<std::uint8_t>(bytes.begin(), bytes.end()));
        if (opened.part) {
            m_entries.push_back({std::move(*opened.part), std::nullopt});
        } else {
            qWarning() << "a part of the library cannot be read:" << name;
        }
    }
    std::ranges::stable_sort(m_entries, {},
                             [](const Entry& entry) { return rankOf(entry.part.info.key); });
    if (m_model != nullptr) {
        // Esc of the view, another shape, another document: the part is no longer in hand.
        connect(m_model, &DocumentModel::placingChanged, this, [this] {
            if (!m_putting && m_key && !m_model->placing()) {
                endDrag();
            }
        });
        connect(m_model, &DocumentModel::documentReplaced, this, [this] {
            wait(std::nullopt);
            endDrag();
        });
        const auto goOn = [this] {
            if (m_waiting && settled()) {
                const Waiting now = *m_waiting;
                dragTo(now.key, now.at.x(), now.at.y());
            }
        };
        connect(m_model, &DocumentModel::calculatingChanged, this, goOn);
        connect(m_model, &DocumentModel::elementsChanged, this, goOn);
    }
}

void PartController::setLanguage(const QString& language) {
    if (m_language != language) {
        m_language = language;
        emit languageChanged();
        emit partsChanged();
    }
}

void PartController::setSearch(const QString& text) {
    if (m_search != text) {
        m_search = text;
        emit partsChanged();
    }
}

void PartController::setOwn(std::vector<core::Part> parts) {
    cancel();
    m_own.clear();
    for (core::Part& part : parts) {
        m_own.push_back({std::move(part), std::nullopt});
    }
    emit languageChanged(); // `all`
    emit partsChanged();
}

QVariantList PartController::parts() const {
    return found(m_entries);
}

QVariantList PartController::own() const {
    return found(m_own);
}

QVariantList PartController::found(const std::vector<Entry>& entries) const {
    QVariantList list;
    const QStringList wanted = m_search.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const Entry& entry : entries) {
        const core::PartInfo& info = entry.part.info;
        QString all;
        for (const core::LocalText* text : {&info.name, &info.description, &info.keywords}) {
            all += wordsIn(*text, m_language) + QLatin1Char(' ');
        }
        if (!std::ranges::all_of(wanted, [&](const QString& word) {
                return all.contains(word, Qt::CaseInsensitive);
            })) {
            continue;
        }
        list.push_back(describe(entry.part));
    }
    return list;
}

QVariantList PartController::all() const {
    QVariantList list;
    for (const std::vector<Entry>* entries : {&m_own, &m_entries}) {
        for (const Entry& entry : *entries) {
            QVariantMap described = describe(entry.part);
            QVariantMap synonyms;
            for (const auto& [language, words] : entry.part.info.keywords) {
                synonyms[QString::fromStdString(language)] =
                    QString::fromStdString(words).toLower().split(QLatin1Char(' '),
                                                                  Qt::SkipEmptyParts);
            }
            described[QStringLiteral("synonyms")] = synonyms;
            list.push_back(described);
        }
    }
    return list;
}

QVariantMap PartController::describe(const core::Part& part) const {
    const QByteArray png(reinterpret_cast<const char*>(part.previewPng.data()),
                         static_cast<qsizetype>(part.previewPng.size()));
    return {{QStringLiteral("key"), QString::fromStdString(part.info.key)},
            {QStringLiteral("name"), wordsIn(part.info.name, m_language)},
            {QStringLiteral("description"), wordsIn(part.info.description, m_language)},
            {QStringLiteral("picture"),
             QStringLiteral("data:image/png;base64,") + QString::fromLatin1(png.toBase64())}};
}

PartController::Entry* PartController::find(const QString& key) {
    for (std::vector<Entry>* entries : {&m_entries, &m_own}) {
        for (Entry& entry : *entries) {
            if (QString::fromStdString(entry.part.info.key) == key) {
                return &entry;
            }
        }
    }
    return nullptr;
}

const core::Part* PartController::part(const QString& key) const {
    for (const std::vector<Entry>* entries : {&m_entries, &m_own}) {
        for (const Entry& entry : *entries) {
            if (QString::fromStdString(entry.part.info.key) == key) {
                return &entry.part;
            }
        }
    }
    return nullptr;
}

double PartController::step() const {
    const double chosen = m_viewport != nullptr ? m_viewport->fixedSnapStep() : 0.0;
    return chosen > 0.0 ? chosen : 1.0;
}

// Faces and edges are looked up in the last result: an older one would put the part on nothing.
bool PartController::settled() const {
    return !m_model->calculating() && m_model->resultIsCurrent();
}

void PartController::wait(std::optional<Waiting> waiting) {
    const bool changed = waiting.has_value() != m_waiting.has_value();
    m_waiting = std::move(waiting);
    if (changed) {
        emit targetChanged();
    }
}

void PartController::beginDrag(const QString& key) {
    m_key = key;
    m_current.reset();
    m_tips.clear();
    m_faces.clear();
    m_edges.clear();
    // Holes are looked through: nothing can be put on what is not there.
    m_scene = std::make_unique<render::RenderScene>();
    if (const auto scene = m_model->scene()) {
        m_scene->bed = scene->bed;
        for (const render::RenderBody& body : scene->bodies) {
            if (!body.tool) {
                m_scene->bodies.push_back(body);
            }
        }
    }
    const Entry* entry = find(key);
    if (entry != nullptr && core::dockFor(entry->part.info, core::PartDock::On::tip) != nullptr) {
        for (const render::RenderBody& body : m_scene->bodies) {
            const auto tips = m_model->tipsOfBody(QString::fromStdString(body.id));
            m_tips.insert(m_tips.end(), tips.begin(), tips.end());
        }
    }
}

void PartController::endDrag() {
    if (!m_key) {
        return;
    }
    m_key.reset();
    m_current.reset();
    m_scene.reset();
    m_tips.clear();
    m_faces.clear();
    m_edges.clear();
    m_target.clear();
    emit targetChanged();
}

std::optional<PartController::Choice> PartController::onFace(const Entry& entry,
                                                             const QString& body, int face,
                                                             const geo::Point3d& point,
                                                             QPointF at) {
    const std::pair<QString, int> place{body, face};
    if (core::dockFor(entry.part.info, core::PartDock::On::edge) != nullptr) {
        auto edges = m_edges.find(place);
        if (edges == m_edges.end()) {
            edges = m_edges.emplace(place, m_model->edgesOfFace(body, face)).first;
        }
        const Spot* nearest = nullptr;
        double best = kEdgeReach;
        for (const Spot& edge : edges->second) {
            const geo::Point3d a = along(edge.frame.at, edge.frame.side, -edge.frame.length / 2);
            const geo::Point3d b = along(edge.frame.at, edge.frame.side, edge.frame.length / 2);
            const double away = distanceTo(at, m_viewport->project(a.x, a.y, a.z),
                                           m_viewport->project(b.x, b.y, b.z));
            if (away < best) {
                best = away;
                nearest = &edge;
            }
        }
        if (nearest != nullptr) {
            Choice choice;
            choice.target = QStringLiteral("edge");
            choice.spot = *nearest;
            choice.along = dot(minus(point, nearest->frame.at), nearest->frame.side);
            return choice;
        }
    }
    if (core::dockFor(entry.part.info, core::PartDock::On::face) == nullptr) {
        return std::nullopt;
    }
    auto known = m_faces.find(place);
    if (known == m_faces.end()) {
        known = m_faces.emplace(place, m_model->dockSpot(body, QStringLiteral("face"), face)).first;
    }
    if (!known->second) {
        return std::nullopt;
    }
    Choice choice;
    choice.target = QStringLiteral("face");
    choice.spot = known->second;
    const core::DockFrame& frame = choice.spot->frame;
    choice.along = dot(minus(point, frame.at), frame.side);
    choice.across = dot(minus(point, frame.at), frame.across);
    return choice;
}

std::optional<PartController::Choice> PartController::choiceAt(const Entry& entry, QPointF at) {
    const Spot* tip = nullptr;
    double best = kTipReach;
    for (const Spot& spot : m_tips) {
        const QPointF seen = m_viewport->project(spot.frame.at.x, spot.frame.at.y, spot.frame.at.z);
        const double away = QLineF(seen, at).length();
        if (away < best) {
            best = away;
            tip = &spot;
        }
    }
    Choice choice;
    if (tip != nullptr) {
        choice.target = QStringLiteral("tip");
        choice.spot = *tip;
        return choice;
    }
    const auto ray = m_viewport->rayAt(at.x(), at.y());
    if (!ray) {
        return std::nullopt;
    }
    const auto hit = render::pickSurface(*m_scene, {ray->origin, ray->direction});
    geo::Point3d point;
    choice.target = QStringLiteral("ground");
    if (hit && hit->bodyIndex >= 0) {
        const QString body =
            QString::fromStdString(m_scene->bodies[static_cast<std::size_t>(hit->bodyIndex)].id);
        point = {hit->point.x(), hit->point.y(), hit->point.z()};
        if (auto docked = onFace(entry, body, static_cast<int>(hit->faceId), point, at)) {
            choice = std::move(*docked);
            if (snappingSuppressed()) {
                return choice;
            }
            // Its middle catches first, then the grid from there.
            const core::DockFrame& frame = choice.spot->frame;
            const double reach =
                kEdgeReach *
                millimetresPerPixelAt(*m_viewport, QVector3D(static_cast<float>(frame.at.x),
                                                             static_cast<float>(frame.at.y),
                                                             static_cast<float>(frame.at.z)));
            const auto caught = [&](double value) {
                return std::abs(value) < reach ? 0.0 : std::round(value / step()) * step();
            };
            choice.along = caught(choice.along);
            choice.across = caught(choice.across);
            return choice;
        }
        choice.target =
            m_model->bodyIsFreeForm(body) ? QStringLiteral("freeForm") : QStringLiteral("round");
    } else {
        const double down = static_cast<double>(ray->direction.z());
        const double t = std::abs(down) > 1e-6 ? -static_cast<double>(ray->origin.z()) / down : -1;
        if (t <= 0.0) {
            return std::nullopt; // the sky
        }
        point = {static_cast<double>(ray->origin.x()) + t * static_cast<double>(ray->direction.x()),
                 static_cast<double>(ray->origin.y()) + t * static_cast<double>(ray->direction.y()),
                 0.0};
    }
    if (!snappingSuppressed()) {
        point.x = std::round(point.x / step()) * step();
        point.y = std::round(point.y / step()) * step();
    }
    choice.at = point;
    return choice;
}

bool PartController::put(Entry& entry, const Choice& choice) {
    const core::PartInfo& info = entry.part.info;
    if (m_current && m_model->placing() && choice.spot.has_value() == m_current->spot.has_value()) {
        // The same place: only the numbers change, the steps stay.
        if (!choice.spot) {
            return m_model->shiftPart({{"x", choice.at.x},
                                       {"y", choice.at.y},
                                       {"z", choice.at.z - entry.lowest.value_or(0.0)}});
        }
        const bool same = choice.spot->body == m_current->spot->body &&
                          choice.spot->ref.kind == m_current->spot->ref.kind &&
                          choice.spot->ref.name == m_current->spot->ref.name;
        if (same && choice.along == m_current->along && choice.across == m_current->across) {
            return true;
        }
        const auto on = choice.target == QLatin1String("edge") ? core::PartDock::On::edge
                                                               : core::PartDock::On::face;
        const core::PartDock* dock = core::dockFor(info, on);
        if (same && dock != nullptr && !dock->values.contains("along") &&
            !dock->values.contains("across")) {
            return m_model->shiftPart({{"along", choice.along}, {"across", choice.across}});
        }
    }
    core::PartPlace place;
    if (choice.spot) {
        core::PartTarget target;
        target.body = core::BodyId{choice.spot->body.toStdString()};
        target.ref = choice.spot->ref;
        target.frame = choice.spot->frame;
        target.along = choice.along;
        target.across = choice.across;
        place.target = std::move(target);
    } else {
        // It stands on the ground whole, whatever its docking point is.
        if (!entry.lowest) {
            entry.lowest = m_model->lowestOf(entry.part);
        }
        place.at = {choice.at.x, choice.at.y, choice.at.z - *entry.lowest};
    }
    m_putting = true;
    const bool done = m_model->putPart(entry.part, place, m_language);
    m_putting = false;
    return done;
}

bool PartController::dragTo(const QString& key, double x, double y) {
    Entry* entry = find(key);
    if (entry == nullptr || m_model == nullptr || m_viewport == nullptr) {
        return false;
    }
    if (m_key != key) {
        cancel();
        if (!settled()) {
            wait(Waiting{key, QPointF(x, y)});
            return false;
        }
        beginDrag(key);
    }
    wait(std::nullopt);
    const auto choice = choiceAt(*entry, {x, y});
    if (!choice) {
        return m_model->placing();
    }
    if (!put(*entry, *choice)) {
        m_current.reset();
        return false;
    }
    m_current = *choice;
    m_target = choice->target;
    emit targetChanged();
    return true;
}

QString PartController::drop() {
    wait(std::nullopt);
    if (!m_key || m_model == nullptr || !m_model->placing()) {
        cancel();
        return {};
    }
    const QString group = m_model->placingGroup();
    m_putting = true;
    m_model->finishPlacing();
    m_putting = false;
    endDrag();
    return group;
}

void PartController::cancel() {
    wait(std::nullopt);
    if (!m_key) {
        return;
    }
    if (m_model != nullptr) {
        m_model->cancelPlacing();
    }
    endDrag();
}

QString PartController::add(const QString& key, const QString& body, const QString& kind,
                            int number) {
    Entry* entry = find(key);
    if (entry == nullptr || m_model == nullptr) {
        return {};
    }
    cancel();
    if (!body.isEmpty() && !m_model->bodyIsUsedUp(body) && !settled()) {
        return {}; // never somewhere else than on the chosen face
    }
    Choice choice;
    choice.target = QStringLiteral("ground");
    if (!body.isEmpty() && !m_model->bodyIsUsedUp(body)) {
        if (auto spot = m_model->dockSpot(body, kind, number)) {
            const auto on = core::tipNumber(spot->ref.name) ? core::PartDock::On::tip
                            : kind == QLatin1String("edge") ? core::PartDock::On::edge
                                                            : core::PartDock::On::face;
            if (core::dockFor(entry->part.info, on) != nullptr) {
                choice.target = on == core::PartDock::On::tip ? QStringLiteral("tip") : kind;
                choice.spot = std::move(*spot);
            }
        }
    }
    if (!choice.spot) {
        const auto [x, y] = m_model->freePlace();
        choice.at = {x, y, 0.0};
    }
    m_key = key;
    if (!put(*entry, choice)) {
        endDrag();
        return {};
    }
    return drop();
}

} // namespace fission::ui
