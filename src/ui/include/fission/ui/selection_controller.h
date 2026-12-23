// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <optional>

#include "fission/core/selection.h"
#include "fission/ui/document_model.h"
#include "fission/ui/viewport_3d.h"

namespace fission::ui {

/// What the person has chosen in the 3D view and in the body list: the selection model of the
/// core (`core::Selection`) connected to the view and to the document.
///
/// The view tells what was clicked; this class decides what the choice becomes, keeps it up to
/// date when the document is recalculated (an element is found again by its name or let go,
/// never replaced by another one) and tells the view what to light up. A chosen body also
/// chooses its step in the recipe and the other way round, so that the panel on the right shows
/// the values of what is chosen. A choice is not a change of the document: it is not part of the
/// history.
class SelectionController : public QObject {
    Q_OBJECT
    /// Number of things chosen.
    Q_PROPERTY(int count READ count NOTIFY changed)
    /// What is chosen, in the order it was chosen: [{ body, bodyIndex, kind, number, name }];
    /// `kind` is body | face | edge | vertex, `bodyIndex` the position in `DocumentModel::bodies`.
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    /// What can be chosen: all | body | face | edge | vertex.
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    /// What is under the pointer: { kind, bodyIndex, number }, or empty.
    Q_PROPERTY(QVariantMap hover READ hover NOTIFY hoverChanged)
    /// True if exactly one face is chosen (the view can look at it squarely).
    Q_PROPERTY(bool singleFaceChosen READ singleFaceChosen NOTIFY changed)
    /// Shift+click may change the edges of the rounding or bevel chosen in the recipe (false
    /// while a click means something else: measuring, choosing again).
    Q_PROPERTY(bool editsEdges MEMBER m_editsEdges NOTIFY editsEdgesChanged)
    /// A tool asks for faces (hollowing, the neutral plane of a draft): only faces can be picked,
    /// a click on one is handed over with `facePicked` and the choice stays as it is.
    Q_PROPERTY(bool picksFaces READ picksFaces WRITE setPicksFaces NOTIFY picksFacesChanged)
    /// With `picksFaces`: a click on a helper plane that nothing of a body hides is handed over
    /// with `helperPlanePicked` (the neutral plane of a draft).
    Q_PROPERTY(bool picksPlanes MEMBER m_picksPlanes NOTIFY picksPlanesChanged)

public:
    explicit SelectionController(DocumentModel* model, QObject* parent = nullptr);

    /// Connects the 3D view: its clicks choose, and it lights up what is chosen.
    void attach(Viewport3D* viewport);

    const core::Selection& selection() const noexcept { return m_selection; }
    int count() const noexcept { return static_cast<int>(m_selection.size()); }
    QVariantList items() const;
    QString filter() const;
    void setFilter(const QString& name);
    QVariantMap hover() const { return m_hover; }
    bool singleFaceChosen() const;
    bool picksFaces() const noexcept { return m_picksFaces; }
    void setPicksFaces(bool picks);

    /// Narrows what the 3D view hands over to `filter`, whatever the person chose to select
    /// (the sketch mode: only faces, or nothing). Without a value the chosen filter is back.
    void overrideViewportFilter(std::optional<core::SelectionFilter> filter);

    /// Nothing chosen any more (Esc).
    Q_INVOKABLE void clear();
    /// Where the last click hit that body (x, y, z in mm); empty when it hit something else.
    Q_INVOKABLE QVariantList clickedPoint(const QString& body) const;
    /// A body of the list was clicked; with `extend` it is added or removed.
    Q_INVOKABLE void chooseBody(int bodyIndex, bool extend);
    /// Chooses every body that is shown (Select all).
    Q_INVOKABLE void chooseAllBodies();
    /// Chooses exactly these bodies (the ones that were just pasted).
    Q_INVOKABLE void chooseBodies(const QStringList& bodyIds);
    /// Turns the 3D view to look squarely at the chosen face.
    Q_INVOKABLE bool lookAtChosenFace();

signals:
    void changed();
    void filterChanged();
    void hoverChanged();
    void editsEdgesChanged();
    void picksFacesChanged();
    /// A face was clicked while `picksFaces` is set; `extend` is Shift+click.
    void facePicked(const QString& bodyId, int faceNumber, bool extend);
    void picksPlanesChanged();
    /// A helper plane was clicked while `picksPlanes` is set; `step` made it.
    void helperPlanePicked(const QString& step);
    /// A Shift+click was about the edges of the chosen rounding or bevel; see
    /// `DocumentModel::editBlendEdges` for `outcome`.
    void blendEdgesEdited(const QString& outcome);
    /// A plain click on nothing (the bed, the background): the view lets go of what is open.
    void emptyClicked();

private:
    void onLeftClicked(double x, double y);
    void onPicked(int intent, bool extend, const QString& body, int kind, int number);
    void onHover(const QString& body, int kind, int number);
    void onRubberBand(const QRectF& area, bool extend);
    void onRegionPicked(const QVariantList& elements, bool extend);
    void onElementsChanged();
    void onBodiesChanged();
    void onStepChanged();
    /// After every change of the choice: light it up, and follow it with the recipe's step.
    void choiceChanged();
    void showInView();
    core::SelectionFilter viewportFilter() const;
    std::optional<core::SelectionItem> itemFor(const QString& body, core::SelectableKind kind,
                                               std::uint32_t number) const;
    static QString kindName(core::SelectableKind kind);

    QPointer<DocumentModel> m_model;
    QPointer<Viewport3D> m_viewport;
    std::optional<core::SelectionFilter> m_filterOverride;
    core::Selection m_selection;
    QVariantMap m_hover;
    bool m_editsEdges = true;
    bool m_picksFaces = false;
    bool m_picksPlanes = false;
    QString m_clickedBody; ///< what the last click hit, and where
    QVector3D m_clickedPoint;
    bool m_planeTaken = false;    ///< the last click was a helper plane: its pick says nothing
    bool m_followingStep = false; ///< the recipe's step is being set from here (no echo)
};

} // namespace fission::ui
