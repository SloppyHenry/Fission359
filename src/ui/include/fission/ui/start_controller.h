// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QVariantList>
#include <QVariantMap>

#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "fission/ui/kit_previews.h"

namespace fission::ui {

class FileController;
class KitController;

/// The start page "What do you want to build?" (AP-5.4): its tiles (resources/start/tiles.json),
/// the gallery of examples (resources/inspiration), the files opened last and the combinations the
/// person kept. Pictures and files are only looked at when the page asks for them, in the
/// background.
class StartController : public QObject {
    Q_OBJECT
    /// { id, name, text, picture ("qrc:..." or "icon:plus"), targets: [{ type, id, name, text }] }.
    /// Only what the program has; a tile without any target is left out.
    Q_PROPERTY(QVariantList tiles READ tiles NOTIFY tilesChanged)
    /// { id, name, text, picture, kit (true: it opens a kit) }.
    Q_PROPERTY(QVariantList gallery READ gallery NOTIFY tilesChanged)
    /// { path, name, folder }, newest first, also files that are gone; see `look`.
    Q_PROPERTY(QVariantList recent READ recent NOTIFY recentChanged)
    /// { id, name, kit (its name; "" when the program does not have it) }.
    Q_PROPERTY(QVariantList combinations READ combinations NOTIFY combinationsChanged)
    /// Files with combinations that cannot be read.
    Q_PROPERTY(
        QStringList unreadableCombinations READ unreadableCombinations NOTIFY combinationsChanged)

public:
    /// Whether the program has what a target of a tile names: type "kit", "generator", "mission",
    /// "part" or "do" (see `actions`), and its id.
    using Has = std::function<bool(const QString& type, const QString& id)>;

    StartController(FileController* files, KitController* kits, Has has, QObject* parent = nullptr);
    ~StartController() override;

    /// What a target of the type "do" can be: the interface has a way for each.
    static QStringList actions();

    /// The tiles from the text of a file. False, with a line in the log, when it cannot be read.
    bool setTiles(const QByteArray& text);
    /// The kits, parts or missions changed.
    void refresh() { emit tilesChanged(); }
    void setLanguage(const QString& language);

    QVariantList tiles() const;
    QVariantList gallery() const;
    QVariantList recent() const;
    QVariantList combinations() const;
    QStringList unreadableCombinations() const;

    /// "Made like this": an example of the gallery as a new project that is not saved. A kit opens
    /// with exactly the options of the example.
    Q_INVOKABLE bool openExample(const QString& id);

    /// What is known of a file: { state: "waiting", "fine", "missing" or "damaged", picture }.
    /// The first time it is looked at in the background; `looked` tells when that is done.
    Q_INVOKABLE QVariantMap look(const QString& path);
    /// The files may have changed: they are looked at again.
    Q_INVOKABLE void lookAgain();
    /// Takes a file out of the list; the file itself is not touched.
    Q_INVOKABLE void forget(const QString& path);

    /// The picture of a combination: { state: "waiting", "fine" or "none", picture }; worked out in
    /// the background, one after the other; `drawn` tells when it is there.
    Q_INVOKABLE QVariantMap pictureOf(const QString& combination);
    KitPreviews& previews() { return m_previews; }
    /// Blocks (processing events) until every file and picture asked for is there (tests).
    bool waitUntilIdle(int milliseconds);

    static constexpr QSize kPicture{360, 240};

signals:
    void tilesChanged();
    void recentChanged();
    void combinationsChanged();
    void looked(const QString& path);
    void drawn(const QString& combination);

private:
    struct Target {
        QString type;
        QString id;
        QVariantMap name; ///< language -> words
        QVariantMap text;
    };
    struct Tile {
        QString id;
        QString picture;
        QVariantMap name;
        QVariantMap text;
        std::vector<std::vector<Target>> targets; ///< Of each the first one that is there.
    };
    struct Example {
        QString id;
        QVariantMap name;
        QVariantMap text;
        bool kit = false;
    };

    static std::optional<Target> targetOf(const QVariantMap& entry);
    void readGallery();
    QString words(const QVariantMap& text) const;
    void drawNext();

    QPointer<FileController> m_files;
    QPointer<KitController> m_kits;
    Has m_has;
    QString m_language = QStringLiteral("en");
    std::vector<Tile> m_tiles;
    std::vector<Example> m_gallery;

    QThreadPool m_pool;
    std::map<QString, QVariantMap> m_looks;
    int m_round = 0; ///< Goes up when everything is looked at again.
    int m_looking = 0;

    KitPreviews m_previews;
    std::map<QString, QVariantMap> m_pictures;
    QStringList m_toDraw;
    QString m_drawing;
};

} // namespace fission::ui
