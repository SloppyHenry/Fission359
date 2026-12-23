// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <optional>
#include <vector>

#include "fission/core/mission.h"
#include "fission/ui/mission_context.h"

class QQuickItem;

namespace fission::services {
class Settings;
}

namespace fission::ui {

class DocumentModel;
class FileController;
class Preferences;
class SelectionController;

/// The missions (AP-5.1) as QML sees them (singleton "Missions"): the overview, and the one that
/// is being done with what the guide ("Lotse") says now. Missions are files; the program knows
/// none of them by name. This class never changes the document: it only looks.
///
/// A mission belongs to the tab it was started in. Its steps are counted while that tab is shown;
/// in another tab the guide is quiet.
class MissionController : public QObject {
    Q_OBJECT
    /// [{ id, title, description, icon, minutes, steps, step, done, resumable, current }], in the
    /// language of the interface. `step`: how many steps are done; `resumable`: it can go on
    /// where it was left (its tab is open, or its project was saved).
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)
    /// A mission is being done in the tab that is shown.
    Q_PROPERTY(bool active READ active NOTIFY changed)
    /// The guide shows its card (setting). Off: missions go on being counted, only the help is
    /// gone.
    Q_PROPERTY(bool guideShown READ guideShown WRITE setGuideShown NOTIFY guideShownChanged)
    Q_PROPERTY(QString id READ id NOTIFY changed)
    Q_PROPERTY(QString title READ title NOTIFY changed)
    /// 1 for the first step.
    Q_PROPERTY(int step READ step NOTIFY changed)
    Q_PROPERTY(int stepCount READ stepCount NOTIFY changed)
    /// For each step whether it is done (a dot each).
    Q_PROPERTY(QVariantList dots READ dots NOTIFY changed)
    Q_PROPERTY(QString stepTitle READ stepTitle NOTIFY changed)
    /// What to do; at the end what the mission says to finish.
    Q_PROPERTY(QString text READ text NOTIFY changed)
    /// Praise for the step before ("" when there is none).
    Q_PROPERTY(QString reward READ reward NOTIFY changed)
    /// "" | detour | missing | hint, and the sentence (for `missing` the title of the step).
    Q_PROPERTY(QString adviceKind READ adviceKind NOTIFY changed)
    Q_PROPERTY(QString advice READ advice NOTIFY changed)
    Q_PROPERTY(bool finished READ finished NOTIFY changed)
    /// What the guide points at: [{ item } or { step, at }], the first that is there counts.
    Q_PROPERTY(QVariantList highlights READ highlights NOTIFY changed)
    /// Written by the interface: see `MissionContext::setInterfaceState`, and `busy` (a handle is
    /// being pulled: wait), `typing` (a number is being typed: no advice yet).
    Q_PROPERTY(QVariantMap interfaceState READ interfaceState WRITE setInterfaceState NOTIFY
                   interfaceStateChanged)

public:
    /// `folders`: where the mission files are. A file that cannot be read is written to the log
    /// and left out.
    MissionController(const DocumentModel* model, const SelectionController* selection,
                      FileController* files, services::Settings* settings, Preferences* preferences,
                      const QStringList& folders, QObject* parent = nullptr);

    QVariantList list() const;
    bool has(const QString& id) const { return find(id) != nullptr; }
    bool active() const;
    bool guideShown() const;
    void setGuideShown(bool shown);
    QString id() const;
    QString title() const;
    int step() const;
    int stepCount() const;
    QVariantList dots() const;
    QString stepTitle() const;
    QString text() const;
    QString reward() const;
    QString adviceKind() const;
    QString advice() const;
    bool finished() const;
    QVariantList highlights() const;
    QVariantMap interfaceState() const { return m_interface; }
    void setInterfaceState(const QVariantMap& state);

    /// The language the sentences are given in: "de" or "en".
    void setLanguage(const QString& code);

    /// Starts a mission in a new project, or goes on with it: shows its tab, or opens its project
    /// if it was saved. False when there is no such mission or no project could be made.
    Q_INVOKABLE bool start(const QString& id);
    /// Starts it from the beginning in a new project.
    Q_INVOKABLE bool restart(const QString& id);
    /// Ends the mission for now; what was done is kept.
    Q_INVOKABLE void stop();
    /// Where the guide points in the model: { valid, x, y, z, size } (mm).
    Q_INVOKABLE QVariantMap placeOf(const QString& step, const QString& at) const;
    /// Where the seen item with this object name lies in `scope`, for the frame around it; an empty
    /// rectangle when it is not there, not seen or scrolled away.
    Q_INVOKABLE QRectF frameOf(const QQuickItem* scope, const QString& name) const;
    /// How many steps are done, and whether the whole mission is (the overview and the tests).
    Q_INVOKABLE QVariantMap progressOf(const QString& id) const;

    /// Looks at the model now; the timer does this a few times a second. `seconds`: a clock.
    void look(double seconds);
    const MissionContext& context() const noexcept { return m_context; }
    const std::vector<core::Mission>& missions() const noexcept { return m_missions; }

signals:
    void listChanged();
    void changed();
    void guideShownChanged();
    void interfaceStateChanged();
    /// The last step was done just now.
    void missionDone(const QString& id);
    /// The mission has a mistake (it is in the log) and was ended; the model stays as it is.
    void missionBroken(const QString& title);

private:
    struct Progress {
        int step = 0;
        bool done = false;
        QString file; ///< the project it was done in, once that was saved
    };
    void readFolders(const QStringList& folders);
    const core::Mission* find(const QString& id) const;
    QString say(const core::MissionText& text) const;
    Progress progress(const QString& id) const;
    void keepProgress(const QString& id, const Progress& progress);
    void begin(const core::Mission& mission, int firstStep);
    int tabOfRun() const; ///< index of its tab, -1 when it is closed
    void onTabsChanged();
    void onFileChanged();
    const core::MissionStep* currentStep() const;

    const DocumentModel* m_model;
    FileController* m_files;
    services::Settings* m_settings;
    Preferences* m_preferences;
    MissionContext m_context;
    std::vector<core::Mission> m_missions;
    std::optional<core::MissionRun> m_run;
    int m_tab = -1; ///< id of the tab of the run
    bool m_german = false;
    bool m_starting = false; ///< tabs change because a mission starts
    QVariantMap m_interface;
    QTimer m_timer;
    QElapsedTimer m_clock;
};

} // namespace fission::ui
