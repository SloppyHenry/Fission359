// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/start_controller.h"

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <filesystem>
#include <utility>

#include "fission/io/fission_file.h"
#include "fission/services/kit_combinations.h"
#include "fission/ui/file_controller.h"
#include "fission/ui/kit_controller.h"

namespace fission::ui {

namespace {

const QString kGallery = QStringLiteral(":/fission/inspiration/");
const KitPreviews::Id kWhole{"", ""};

QByteArray contentOf(const QString& name) {
    QFile file(name);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

QVariantMap seenAs(const char* state, const QString& picture = {}) {
    return {{QStringLiteral("state"), QString::fromLatin1(state)},
            {QStringLiteral("picture"), picture}};
}

QVariantMap glanceAt(const QString& path) {
    const io::Glance seen = io::glance(std::filesystem::path(path.toStdString()));
    QString picture;
    if (!seen.previewPng.empty()) {
        const QByteArray bytes(reinterpret_cast<const char*>(seen.previewPng.data()),
                               static_cast<qsizetype>(seen.previewPng.size()));
        picture = QStringLiteral("data:image/png;base64,") + QString::fromLatin1(bytes.toBase64());
    }
    switch (seen.state) {
    case io::Glance::State::missing:
        return seenAs("missing");
    case io::Glance::State::damaged:
        return seenAs("damaged", picture);
    case io::Glance::State::fine:
        break;
    }
    return seenAs("fine", picture);
}

} // namespace

StartController::StartController(FileController* files, KitController* kits, Has has,
                                 QObject* parent)
    : QObject(parent), m_files(files), m_kits(kits), m_has(std::move(has)) {
    m_pool.setMaxThreadCount(1);
    m_pool.setThreadPriority(QThread::LowPriority);
    setTiles(contentOf(QStringLiteral(":/fission/start/tiles.json")));
    readGallery();
    if (m_files != nullptr) {
        connect(m_files, &FileController::recentFilesChanged, this, &StartController::lookAgain);
    }
    if (m_kits != nullptr) {
        connect(m_kits, &KitController::combinationsChanged, this, [this] {
            std::erase_if(m_pictures, [this](const auto& entry) {
                return entry.first != m_drawing; // a file of this name may be another one now
            });
            emit combinationsChanged();
        });
        connect(m_kits, &KitController::languageChanged, this, [this] {
            emit tilesChanged();
            emit combinationsChanged();
        });
    }
    connect(&m_previews, &KitPreviews::changed, this, [this] {
        const auto* picture = m_previews.picture(kWhole);
        if (m_drawing.isEmpty() || picture == nullptr) {
            return;
        }
        const QString done = std::exchange(m_drawing, {});
        m_pictures[done] = picture->failed ? seenAs("none") : seenAs("fine", picture->url);
        emit drawn(done);
        drawNext();
    });
}

StartController::~StartController() {
    m_pool.clear();
    m_pool.waitForDone();
}

QStringList StartController::actions() {
    return {QStringLiteral("empty"), QStringLiteral("measureAndDraw"),
            QStringLiteral("cutterFromPicture"), QStringLiteral("cutterFromDrawing")};
}

void StartController::setLanguage(const QString& language) {
    if (m_language != language) {
        m_language = language;
        emit tilesChanged();
    }
}

QString StartController::words(const QVariantMap& text) const {
    const QString own = text.value(m_language).toString();
    return own.isEmpty() ? text.value(QStringLiteral("en")).toString() : own;
}

std::optional<StartController::Target> StartController::targetOf(const QVariantMap& entry) {
    Target target{entry.value(QStringLiteral("type")).toString(),
                  entry.value(QStringLiteral("id")).toString(),
                  entry.value(QStringLiteral("name")).toMap(),
                  entry.value(QStringLiteral("text")).toMap()};
    if (target.type.isEmpty() || target.id.isEmpty() || target.name.isEmpty()) {
        return std::nullopt;
    }
    return target;
}

bool StartController::setTiles(const QByteArray& text) {
    const QVariantMap root = QJsonDocument::fromJson(text).object().toVariantMap();
    if (root.value(QStringLiteral("format")).toInt() != 1) {
        qWarning() << "the tiles of the start page cannot be read";
        return false;
    }
    std::vector<Tile> tiles;
    for (const QVariant& value : root.value(QStringLiteral("tiles")).toList()) {
        const QVariantMap entry = value.toMap();
        Tile tile{entry.value(QStringLiteral("id")).toString(),
                  entry.value(QStringLiteral("picture")).toString(),
                  entry.value(QStringLiteral("name")).toMap(),
                  entry.value(QStringLiteral("text")).toMap(),
                  {}};
        for (const QVariant& one : entry.value(QStringLiteral("targets")).toList()) {
            std::vector<Target> ways;
            for (QVariantMap way = one.toMap(); !way.isEmpty();
                 way = way.value(QStringLiteral("instead")).toMap()) {
                if (auto target = targetOf(way)) {
                    ways.push_back(std::move(*target));
                }
            }
            tile.targets.push_back(std::move(ways));
        }
        if (tile.id.isEmpty() || tile.name.isEmpty()) {
            qWarning() << "a tile of the start page has no id or no name";
            return false;
        }
        tiles.push_back(std::move(tile));
    }
    m_tiles = std::move(tiles);
    emit tilesChanged();
    return true;
}

void StartController::readGallery() {
    const QVariantMap root =
        QJsonDocument::fromJson(contentOf(kGallery + QStringLiteral("index.json")))
            .object()
            .toVariantMap();
    for (const QVariant& value : root.value(QStringLiteral("examples")).toList()) {
        const QVariantMap entry = value.toMap();
        const QString id = entry.value(QStringLiteral("id")).toString();
        const QString folder = kGallery + id;
        const bool kit = QFile::exists(folder + QStringLiteral("/combination.json"));
        if (!kit && !QFile::exists(folder + QStringLiteral("/model.fission"))) {
            qWarning().noquote() << "the example" << id << "has no file";
            continue;
        }
        m_gallery.push_back({id, entry.value(QStringLiteral("name")).toMap(),
                             entry.value(QStringLiteral("text")).toMap(), kit});
    }
}

QVariantList StartController::tiles() const {
    QVariantList list;
    for (const Tile& tile : m_tiles) {
        QVariantList targets;
        for (const std::vector<Target>& ways : tile.targets) {
            const auto there = std::ranges::find_if(ways, [&](const Target& way) {
                return way.type == QLatin1String("do") ? actions().contains(way.id)
                                                       : m_has && m_has(way.type, way.id);
            });
            if (there != ways.end()) {
                targets.push_back(QVariantMap{{QStringLiteral("type"), there->type},
                                              {QStringLiteral("id"), there->id},
                                              {QStringLiteral("name"), words(there->name)},
                                              {QStringLiteral("text"), words(there->text)}});
            }
        }
        if (targets.isEmpty()) {
            continue;
        }
        const QString picture =
            tile.picture.startsWith(QLatin1String("icon:"))
                ? tile.picture
                : QStringLiteral("qrc%1%2/preview.png").arg(kGallery, tile.picture);
        list.push_back(QVariantMap{{QStringLiteral("id"), tile.id},
                                   {QStringLiteral("name"), words(tile.name)},
                                   {QStringLiteral("text"), words(tile.text)},
                                   {QStringLiteral("picture"), picture},
                                   {QStringLiteral("targets"), targets}});
    }
    return list;
}

QVariantList StartController::gallery() const {
    QVariantList list;
    for (const Example& example : m_gallery) {
        list.push_back(
            QVariantMap{{QStringLiteral("id"), example.id},
                        {QStringLiteral("name"), words(example.name)},
                        {QStringLiteral("text"), words(example.text)},
                        {QStringLiteral("kit"), example.kit},
                        {QStringLiteral("picture"),
                         QStringLiteral("qrc%1%2/preview.png").arg(kGallery, example.id)}});
    }
    return list;
}

bool StartController::openExample(const QString& id) {
    const auto example = std::ranges::find(m_gallery, id, &Example::id);
    if (example == m_gallery.end() || m_files == nullptr) {
        return false;
    }
    const QString folder = kGallery + id;
    if (!example->kit) {
        return m_files->openCopy(contentOf(folder + QStringLiteral("/model.fission")),
                                 words(example->name));
    }
    const QByteArray text = contentOf(folder + QStringLiteral("/combination.json"));
    const auto combination =
        services::parseKitCombination({text.constData(), static_cast<std::size_t>(text.size())});
    if (!combination || m_kits == nullptr ||
        !m_kits->knows(QString::fromStdString(combination->kit))) {
        qWarning().noquote() << "the example" << id << "cannot be used";
        return false;
    }
    return m_files->newDocument() && m_kits->startWith(*combination);
}

// --- the files opened last -------------------------------------------------------------------

QVariantList StartController::recent() const {
    QVariantList list;
    if (m_files == nullptr) {
        return list;
    }
    for (const QString& path : m_files->everyRecentFile()) {
        const QFileInfo file(path);
        list.push_back(
            QVariantMap{{QStringLiteral("path"), path},
                        {QStringLiteral("name"), file.completeBaseName()},
                        {QStringLiteral("folder"), QDir::toNativeSeparators(file.path())}});
    }
    return list;
}

QVariantMap StartController::look(const QString& path) {
    if (const auto known = m_looks.find(path); known != m_looks.end()) {
        return known->second;
    }
    m_looks[path] = seenAs("waiting");
    ++m_looking;
    const QPointer<StartController> self(this);
    m_pool.start([self, path, round = m_round] {
        QVariantMap seen = glanceAt(path);
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, path, round, seen = std::move(seen)] {
                if (!self) {
                    return;
                }
                --self->m_looking;
                if (round == self->m_round) {
                    self->m_looks[path] = seen;
                    emit self->looked(path);
                }
            },
            Qt::QueuedConnection);
    });
    return seenAs("waiting");
}

void StartController::lookAgain() {
    ++m_round;
    m_looks.clear();
    emit recentChanged();
}

void StartController::forget(const QString& path) {
    if (m_files != nullptr) {
        m_files->forgetRecent(path);
    }
}

// --- my combinations -------------------------------------------------------------------------

QVariantList StartController::combinations() const {
    return m_kits != nullptr ? m_kits->everyCombination() : QVariantList();
}

QStringList StartController::unreadableCombinations() const {
    return m_kits != nullptr ? m_kits->unreadableCombinations() : QStringList();
}

QVariantMap StartController::pictureOf(const QString& combination) {
    if (const auto known = m_pictures.find(combination); known != m_pictures.end()) {
        return known->second;
    }
    m_pictures[combination] = seenAs("waiting");
    m_toDraw << combination;
    // Not at once: the page is being built, and preparing a picture takes a moment.
    QMetaObject::invokeMethod(this, [this] { drawNext(); }, Qt::QueuedConnection);
    return seenAs("waiting");
}

void StartController::drawNext() {
    while (m_drawing.isEmpty() && !m_toDraw.isEmpty()) {
        const QString next = m_toDraw.takeFirst();
        auto subject = m_kits != nullptr ? m_kits->subjectOf(next) : std::nullopt;
        if (!subject) {
            m_pictures[next] = seenAs("none");
            emit drawn(next);
            continue;
        }
        subject->size = kPicture;
        m_drawing = next;
        m_previews.clear(); // two of them may be alike in everything but the name
        m_previews.want(std::move(*subject), {{kWhole, true}});
    }
}

bool StartController::waitUntilIdle(int milliseconds) {
    const QDeadlineTimer deadline(milliseconds, Qt::PreciseTimer);
    while ((m_looking > 0 || !m_drawing.isEmpty() || !m_toDraw.isEmpty()) &&
           !deadline.hasExpired()) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
    }
    return m_looking == 0 && m_drawing.isEmpty() && m_toDraw.isEmpty();
}

} // namespace fission::ui
