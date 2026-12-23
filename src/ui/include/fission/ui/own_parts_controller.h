// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QByteArray>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <optional>
#include <utility>
#include <vector>

#include "fission/core/cancel.h"
#include "fission/core/part_from_body.h"
#include "fission/services/part_store.h"
#include "fission/ui/document_model.h"
#include "fission/ui/part_controller.h"

namespace fission::ui {

/// The person's own building blocks (AP-5.3d): saving a body as one, with a card instead of a
/// dialog, and keeping them (rename, delete with a way back, give away as a file, take in from a
/// file). `PartController` shows them and puts them in place like the others.
class OwnPartsController : public QObject {
    Q_OBJECT
    /// A body is about to be saved as a building block: its card is shown.
    Q_PROPERTY(bool open READ isOpen NOTIFY draftChanged)
    /// What the card shows: { body, waiting, problem ("" when it can be saved), step (its position
    /// in the recipe, -1), stepNumber, hole, freeForm, underside (it stands on what is under it),
    /// side (the number of the face it stands on, 0 when that is no single face),
    /// sizes: [{ id, measure, value, type, stepNumber, kind, now, min, max, chosen }] }.
    Q_PROPERTY(QVariantMap draft READ draft NOTIFY draftChanged)
    /// The building block is being calculated.
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    /// The name of the one that was deleted last, until it is too late to take that back.
    Q_PROPERTY(QString removedName READ removedName NOTIFY removedChanged)

public:
    /// Of how many measures a building block can let go at most.
    static constexpr int kMostReleased = 8;

    OwnPartsController(DocumentModel* model, PartController* library, services::PartStore store,
                       QObject* parent = nullptr);
    ~OwnPartsController() override;

    void setLanguage(const QString& language) { m_language = language; }
    /// Reads the folder again (in the browser it is there only a while after the start).
    void reload();

    bool isOpen() const { return !m_body.isEmpty(); }
    QVariantMap draft() const { return m_draft; }
    bool busy() const { return m_busy; }
    QString removedName() const { return m_removedName; }

    /// Shows the card for a body. False when there is no such body.
    Q_INVOKABLE bool begin(const QString& body);
    /// The body the steps of a group of the recipe end in; "" when there is none.
    Q_INVOKABLE QString bodyOfGroup(const QString& group) const;
    Q_INVOKABLE void close();
    /// A click on a face: the building block will stand on it. False when it is not a flat face of
    /// the body.
    Q_INVOKABLE bool chooseSide(const QString& body, int number);
    Q_INVOKABLE void useUnderside();
    /// Makes it in the background and keeps it. `use`: "merge" | "subtract" | "separate";
    /// `released`: the names of the measures to let go, by the ids of `draft.sizes`.
    Q_INVOKABLE bool save(const QString& name, const QString& author, const QString& use,
                          const QVariantMap& released);
    Q_INVOKABLE void cancel();

    Q_INVOKABLE bool rename(const QString& key, const QString& name);
    Q_INVOKABLE bool remove(const QString& key);
    Q_INVOKABLE bool undoRemove();
    /// Writes the building block as a file to give away.
    Q_INVOKABLE bool saveAs(const QString& key, const QUrl& file);
    /// Takes a `.fissionpart` file in. The key of the building block it is here, "" and `problem`
    /// when it cannot be used.
    Q_INVOKABLE QString openFile(const QUrl& file);

    /// Blocks until nothing is calculated (tests).
    void waitIdle();

signals:
    void draftChanged();
    void busyChanged();
    void removedChanged();
    /// Saving ended. `code`: "" (kept) | "cancelled" | a word of the message catalogue. `narrowed`
    /// and `dropped`: the measures whose range had to be smaller, or that could not be let go.
    void finished(const QString& code, const QString& key, int stepNumber,
                  const QStringList& narrowed, const QStringList& dropped);
    /// A file was taken in; its building block is ready to be put in place.
    void taken(const QString& key);
    /// Something about a file did not work; a word of `MessageCatalog.fileNotice`.
    void problem(const QString& code, const QString& path);

private:
    struct Done;
    void refresh();
    int sideNumber() const;
    void ended(std::uint64_t run, Done done);
    /// Keeps a part and gives the key it has then; "" when it cannot be written.
    QString keep(core::Part part);
    const core::Part* own(const QString& key) const;
    QString freeName(const QString& wanted) const;

    QPointer<DocumentModel> m_model;
    QPointer<PartController> m_library;
    services::PartStore m_store;
    QString m_language = QStringLiteral("en");
    std::vector<core::Part> m_parts;

    QString m_body;
    std::string m_side; ///< Empty: what is under the body.
    core::PartOutlook m_outlook;
    QVariantMap m_draft;

    QThreadPool m_pool;
    core::CancelSource m_cancel;
    std::uint64_t m_run = 0;
    bool m_busy = false;

    std::optional<std::pair<QString, QByteArray>> m_removed; ///< Key and file.
    QString m_removedName;
};

} // namespace fission::ui
