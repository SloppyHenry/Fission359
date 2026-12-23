// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/mission_controller.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQuickItem>

#include <algorithm>
#include <utility>

#include "fission/services/settings.h"
#include "fission/ui/document_model.h"
#include "fission/ui/file_controller.h"
#include "fission/ui/preferences.h"
#include "fission/ui/selection_controller.h"

namespace fission::ui {

namespace {
constexpr int kLookMilliseconds = 300;

const QQuickItem* seenItem(const QQuickItem* item, const QString& name) {
    if (!item->isVisible() || item->opacity() <= 0.0) {
        return nullptr;
    }
    if (item->objectName() == name) {
        return item;
    }
    for (const QQuickItem* child : item->childItems()) {
        if (const QQuickItem* found = seenItem(child, name)) {
            return found;
        }
    }
    return nullptr;
}
} // namespace

MissionController::MissionController(const DocumentModel* model,
                                     const SelectionController* selection, FileController* files,
                                     services::Settings* settings, Preferences* preferences,
                                     const QStringList& folders, QObject* parent)
    : QObject(parent), m_model(model), m_files(files), m_settings(settings),
      m_preferences(preferences), m_context(model, selection) {
    readFolders(folders);
    m_clock.start();
    m_timer.setInterval(kLookMilliseconds);
    connect(&m_timer, &QTimer::timeout, this,
            [this] { look(static_cast<double>(m_clock.elapsed()) / 1000.0); });
    connect(files, &FileController::tabsChanged, this, &MissionController::onTabsChanged);
    connect(files, &FileController::currentTabChanged, this, &MissionController::onTabsChanged);
    connect(files, &FileController::fileChanged, this, &MissionController::onFileChanged);
    connect(preferences, &Preferences::missionGuideChanged, this, [this] {
        emit guideShownChanged();
        emit listChanged(); // "reset everything" also forgets the progress
    });
}

void MissionController::readFolders(const QStringList& folders) {
    for (const QString& folder : folders) {
        const QDir dir(folder);
        for (const QString& name :
             dir.entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Name)) {
            QFile file(dir.filePath(name));
            if (!file.open(QIODevice::ReadOnly)) {
                qWarning("mission %s cannot be read", qPrintable(name));
                continue;
            }
            auto parsed = core::parseMission(file.readAll().toStdString());
            if (const std::string* problem = std::get_if<std::string>(&parsed)) {
                qWarning("mission %s is broken: %s", qPrintable(name), problem->c_str());
                continue;
            }
            auto& mission = std::get<core::Mission>(parsed);
            if (find(QString::fromStdString(mission.id)) != nullptr) {
                qWarning("mission %s: the id is taken", qPrintable(name));
                continue;
            }
            m_missions.push_back(std::move(mission));
        }
    }
    std::stable_sort(
        m_missions.begin(), m_missions.end(),
        [](const core::Mission& a, const core::Mission& b) { return a.number < b.number; });
}

const core::Mission* MissionController::find(const QString& id) const {
    const std::string wanted = id.toStdString();
    const auto found = std::find_if(m_missions.begin(), m_missions.end(),
                                    [&](const core::Mission& one) { return one.id == wanted; });
    return found == m_missions.end() ? nullptr : &*found;
}

QString MissionController::say(const core::MissionText& text) const {
    return QString::fromStdString(m_german ? text.de : text.en);
}

void MissionController::setLanguage(const QString& code) {
    m_german = code == QLatin1String("de");
    emit changed();
    emit listChanged();
}

// --- progress: one entry of the settings, { "<id>": { step, done, file } } ---

MissionController::Progress MissionController::progress(const QString& id) const {
    const QJsonObject all =
        QJsonDocument::fromJson(m_settings->value(services::keys::missionProgress).toUtf8())
            .object();
    const QJsonObject one = all.value(id).toObject();
    return {std::max(0, one.value(QStringLiteral("step")).toInt()),
            one.value(QStringLiteral("done")).toBool(),
            one.value(QStringLiteral("file")).toString()};
}

void MissionController::keepProgress(const QString& id, const Progress& progress) {
    QJsonObject all =
        QJsonDocument::fromJson(m_settings->value(services::keys::missionProgress).toUtf8())
            .object();
    all.insert(id, QJsonObject{{QStringLiteral("step"), progress.step},
                               {QStringLiteral("done"), progress.done},
                               {QStringLiteral("file"), progress.file}});
    m_settings->set(services::keys::missionProgress,
                    QString::fromUtf8(QJsonDocument(all).toJson(QJsonDocument::Compact)));
    emit listChanged();
}

QVariantMap MissionController::progressOf(const QString& id) const {
    const Progress now = progress(id);
    return {{QStringLiteral("step"), now.step}, {QStringLiteral("done"), now.done}};
}

QVariantList MissionController::list() const {
    QVariantList list;
    for (const core::Mission& mission : m_missions) {
        const QString id = QString::fromStdString(mission.id);
        const Progress now = progress(id);
        const bool running = m_run && m_run->mission().id == mission.id && !m_run->finished();
        const int steps = static_cast<int>(mission.steps.size());
        list.push_back(QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("title"), say(mission.title)},
            {QStringLiteral("description"), say(mission.description)},
            {QStringLiteral("icon"), QString::fromStdString(mission.icon)},
            {QStringLiteral("minutes"), mission.minutes},
            {QStringLiteral("steps"), steps},
            {QStringLiteral("step"), std::min(now.step, steps)},
            {QStringLiteral("done"), now.done},
            {QStringLiteral("resumable"),
             running || (now.step > 0 && now.step < steps && !now.file.isEmpty() &&
                         QFileInfo::exists(now.file))},
            {QStringLiteral("current"), running},
        });
    }
    return list;
}

// --- the run ---

int MissionController::tabOfRun() const {
    return m_run ? m_files->tabWithId(m_tab) : -1;
}

bool MissionController::active() const {
    return m_run && m_files->currentTabId() == m_tab;
}

bool MissionController::start(const QString& id) {
    const core::Mission* mission = find(id);
    if (mission == nullptr) {
        return false;
    }
    if (m_run && m_run->mission().id == mission->id && !m_run->finished() && tabOfRun() >= 0) {
        setGuideShown(true);
        return m_files->switchTab(tabOfRun());
    }
    const Progress before = progress(id);
    if (before.step > 0 && before.step < static_cast<int>(mission->steps.size()) &&
        !before.file.isEmpty() && QFileInfo::exists(before.file)) {
        m_starting = true;
        const bool opened = m_files->openPath(before.file);
        m_starting = false;
        if (opened) {
            begin(*mission, before.step);
            return true;
        }
    }
    return restart(id);
}

bool MissionController::restart(const QString& id) {
    const core::Mission* mission = find(id);
    if (mission == nullptr) {
        return false;
    }
    m_starting = true;
    const bool made = m_files->newDocument();
    m_starting = false;
    if (!made) {
        return false;
    }
    begin(*mission, 0);
    return true;
}

void MissionController::begin(const core::Mission& mission, int firstStep) {
    m_run.emplace(mission, static_cast<std::size_t>(firstStep));
    m_tab = m_files->currentTabId();
    const QString id = QString::fromStdString(mission.id);
    keepProgress(id, {firstStep, progress(id).done, m_files->filePath()});
    setGuideShown(true); // whoever starts a mission wants to be led
    m_timer.start();
    emit changed();
}

void MissionController::stop() {
    if (!m_run) {
        return;
    }
    m_timer.stop();
    m_run.reset();
    m_tab = -1;
    emit changed();
    emit listChanged();
}

void MissionController::onTabsChanged() {
    if (m_starting) {
        return;
    }
    if (m_run && tabOfRun() < 0) {
        stop(); // its tab was closed
        return;
    }
    emit changed();
}

void MissionController::onFileChanged() {
    if (m_starting || !active() || m_files->filePath().isEmpty()) {
        return;
    }
    Progress now = progress(id());
    if (now.file != m_files->filePath()) {
        now.file = m_files->filePath();
        keepProgress(id(), now);
    }
}

void MissionController::setInterfaceState(const QVariantMap& state) {
    if (state == m_interface) {
        return;
    }
    m_interface = state;
    m_context.setInterfaceState(state);
    emit interfaceStateChanged();
}

void MissionController::look(double seconds) {
    if (!active() || m_run->finished() || m_model->calculating() || !m_model->resultIsCurrent() ||
        m_model->placing() || m_interface.value(QStringLiteral("busy")).toBool()) {
        return; // a value on its way is not a result
    }
    const std::size_t before = m_run->current();
    const bool news = m_run->update(m_context.lookup(), seconds,
                                    m_interface.value(QStringLiteral("typing")).toBool());
    if (!m_run->defect().empty()) {
        const QString name = title();
        qWarning("mission %s is broken: %s", m_run->mission().id.c_str(), m_run->defect().c_str());
        stop();
        emit missionBroken(name);
        return;
    }
    if (m_run->current() != before) {
        Progress now = progress(id());
        now.step = static_cast<int>(m_run->current());
        now.done = now.done || m_run->finished();
        keepProgress(id(), now);
    }
    if (news) {
        emit changed();
    }
    if (m_run->finished()) {
        m_timer.stop();
        emit missionDone(id());
    }
}

// --- what the guide says ---

bool MissionController::guideShown() const {
    return m_preferences->missionGuide();
}

void MissionController::setGuideShown(bool shown) {
    m_preferences->setMissionGuide(shown);
}

const core::MissionStep* MissionController::currentStep() const {
    return m_run && !m_run->finished() ? &m_run->mission().steps[m_run->current()] : nullptr;
}

QString MissionController::id() const {
    return m_run ? QString::fromStdString(m_run->mission().id) : QString();
}
QString MissionController::title() const {
    return m_run ? say(m_run->mission().title) : QString();
}
int MissionController::step() const {
    return m_run ? std::min(static_cast<int>(m_run->current()) + 1, stepCount()) : 0;
}
int MissionController::stepCount() const {
    return m_run ? static_cast<int>(m_run->mission().steps.size()) : 0;
}
QVariantList MissionController::dots() const {
    QVariantList dots;
    for (int i = 0; i < stepCount(); ++i) {
        dots.push_back(m_run->done(static_cast<std::size_t>(i)));
    }
    return dots;
}
QString MissionController::stepTitle() const {
    const core::MissionStep* now = currentStep();
    return now != nullptr ? say(now->title) : QString();
}
QString MissionController::text() const {
    const core::MissionStep* now = currentStep();
    return now != nullptr ? say(now->text) : m_run ? say(m_run->mission().finished) : QString();
}
QString MissionController::reward() const {
    return m_run && m_run->rewarded() ? say(m_run->mission().steps[*m_run->rewarded()].reward)
                                      : QString();
}
QString MissionController::adviceKind() const {
    if (m_run) {
        switch (m_run->advice()) {
        case core::MissionRun::Advice::none:
            break;
        case core::MissionRun::Advice::detour:
            return QStringLiteral("detour");
        case core::MissionRun::Advice::missing:
            return QStringLiteral("missing");
        case core::MissionRun::Advice::hint:
            return QStringLiteral("hint");
        }
    }
    return {};
}
QString MissionController::advice() const {
    return m_run ? say(m_run->adviceText()) : QString();
}
bool MissionController::finished() const {
    return m_run && m_run->finished();
}
QVariantList MissionController::highlights() const {
    QVariantList list;
    if (const core::MissionStep* now = currentStep()) {
        for (const core::MissionHighlight& one : now->highlights) {
            if (one.step.empty()) {
                list.push_back(
                    QVariantMap{{QStringLiteral("item"), QString::fromStdString(one.item)}});
            } else {
                list.push_back(
                    QVariantMap{{QStringLiteral("step"), QString::fromStdString(one.step)},
                                {QStringLiteral("at"), QString::fromStdString(one.at)}});
            }
        }
    }
    return list;
}

QRectF MissionController::frameOf(const QQuickItem* scope, const QString& name) const {
    const QQuickItem* item = scope != nullptr ? seenItem(scope, name) : nullptr;
    if (item == nullptr) {
        return {};
    }
    QRectF seen(0.0, 0.0, item->width(), item->height());
    const double whole = seen.height();
    for (const QQuickItem* around = item->parentItem(); around != nullptr;
         around = around->parentItem()) {
        if (around->clip()) { // a list that scrolls
            seen &= around->mapRectToItem(item, QRectF(0, 0, around->width(), around->height()));
        }
    }
    return seen.isEmpty() || seen.height() < whole / 2.0 ? QRectF()
                                                         : item->mapRectToItem(scope, seen);
}

QVariantMap MissionController::placeOf(const QString& step, const QString& at) const {
    const auto place = m_context.place(step.toStdString(), at.toStdString());
    QVariantMap map{{QStringLiteral("valid"), place.has_value()}};
    if (place) {
        map[QStringLiteral("x")] = place->at.x;
        map[QStringLiteral("y")] = place->at.y;
        map[QStringLiteral("z")] = place->at.z;
        map[QStringLiteral("size")] = place->size;
    }
    return map;
}

} // namespace fission::ui
