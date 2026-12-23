// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QVariantList>

#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "fission/core/part.h"
#include "fission/render/scene.h"
#include "fission/ui/document_model.h"
#include "fission/ui/viewport_3d.h"

namespace fission::ui {

/// The library of parts (AP-5.3): the list with search, and putting one into the document. A part
/// that is dragged over the view catches on the tips, straight edges and flat faces it can go on;
/// it is in the document while it is dragged, so what one sees is what one gets. Letting go is
/// one step of the history, Esc leaves nothing behind.
class PartController : public QObject {
    Q_OBJECT
    /// { key, name, description, picture (a data URL) } in the language of the program.
    Q_PROPERTY(QVariantList parts READ parts NOTIFY partsChanged)
    /// The person's own (AP-5.3d), the same way.
    Q_PROPERTY(QVariantList own READ own NOTIFY partsChanged)
    /// All of them, whatever is searched for, with `synonyms` { de: [], en: [] } (command search).
    Q_PROPERTY(QVariantList all READ all NOTIFY languageChanged)
    Q_PROPERTY(QString search READ search WRITE setSearch NOTIFY partsChanged)
    /// A part is being dragged over the view.
    Q_PROPERTY(bool active READ active NOTIFY targetChanged)
    /// Where the part in hand is now: "tip", "edge", "face", "ground", "round" (a surface it
    /// cannot go on), "freeForm" (a body without exact faces); "" when none is in hand.
    Q_PROPERTY(QString target READ target NOTIFY targetChanged)
    /// The bodies are still being calculated: where the part goes cannot be told yet. It is shown
    /// as soon as they are there.
    Q_PROPERTY(bool waiting READ waiting NOTIFY targetChanged)

public:
    explicit PartController(DocumentModel* model, QObject* parent = nullptr);

    void attach(Viewport3D* viewport) { m_viewport = viewport; }
    /// "de" or "en": the names of the parts, and of the measures and groups they bring.
    void setLanguage(const QString& language);

    /// A part of the library; null when there is none with this key.
    const core::Part* part(const QString& key) const;

    /// Replaces the person's own parts. One in hand is put back first.
    void setOwn(std::vector<core::Part> parts);

    QVariantList parts() const;
    QVariantList own() const;
    QVariantList all() const;
    QString search() const { return m_search; }
    void setSearch(const QString& text);
    bool active() const { return m_key.has_value(); }
    QString target() const { return m_target; }
    bool waiting() const { return m_waiting.has_value(); }

    /// How near the pointer has to be to catch (pixels of the view).
    static constexpr double kTipReach = 28.0;
    static constexpr double kEdgeReach = 10.0;

    /// The part `key` is at the pointer (pixels of the view), for the first time or again.
    Q_INVOKABLE bool dragTo(const QString& key, double x, double y);
    /// The pointer was let go: the part stays. The id of its group, "" when there is none.
    Q_INVOKABLE QString drop();
    /// Esc, or the pointer left the view.
    Q_INVOKABLE void cancel();
    /// A click on a tile: onto the face or edge given (kind "face" or "edge") when the part goes
    /// there, else to a free place. Returns the group; `target` says where it went.
    Q_INVOKABLE QString add(const QString& key, const QString& body = {}, const QString& kind = {},
                            int number = 0);

signals:
    void partsChanged();
    void languageChanged();
    void targetChanged();

private:
    struct Entry {
        core::Part part;
        std::optional<double> lowest; ///< Below its docking point, worked out once.
    };
    using Spot = DocumentModel::DockSpot;
    struct Choice {
        QString target;
        std::optional<Spot> spot;
        double along = 0.0;
        double across = 0.0;
        geo::Point3d at; ///< Without a spot.
    };

    QVariantMap describe(const core::Part& part) const;
    QVariantList found(const std::vector<Entry>& entries) const;
    Entry* find(const QString& key);
    void beginDrag(const QString& key);
    void endDrag();
    std::optional<Choice> choiceAt(const Entry& entry, QPointF at);
    std::optional<Choice> onFace(const Entry& entry, const QString& body, int face,
                                 const geo::Point3d& point, QPointF at);
    bool put(Entry& entry, const Choice& choice);
    double step() const;

    QPointer<DocumentModel> m_model;
    QPointer<Viewport3D> m_viewport;
    std::vector<Entry> m_entries;
    std::vector<Entry> m_own;
    QString m_language = QStringLiteral("en");
    QString m_search;

    // While a part is dragged: the scene as it was before, and what is known about its places.
    std::optional<QString> m_key;
    QString m_target;
    bool m_putting = false; ///< The model is being changed by this controller.
    std::optional<Choice> m_current;
    struct Waiting {
        QString key;
        QPointF at;
    };
    std::optional<Waiting> m_waiting;
    bool settled() const;
    void wait(std::optional<Waiting> waiting);
    std::unique_ptr<render::RenderScene> m_scene;
    std::vector<Spot> m_tips;
    std::map<std::pair<QString, int>, std::optional<Spot>> m_faces;
    std::map<std::pair<QString, int>, std::vector<Spot>> m_edges;
};

} // namespace fission::ui
