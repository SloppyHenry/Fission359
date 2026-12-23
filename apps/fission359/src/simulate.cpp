// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// Developer option --simulate (docs/arbeitspakete/anleitungen/handbuch.md §9): plays actions
// through the real input path of the program, for the window tests. Moved out of main.cpp
// without a change in behaviour (pflege.md P12).

#include "simulate.h"

#include <QBuffer>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFileOpenEvent>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QImage>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSaveFile>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <unistd.h>
#include <vector>

#include "fission/core/datum_ref.h"
#include "fission/core/version.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/occt/layer.h"
#include "fission/render/benchmark_scene.h"
#include "fission/render/scene.h"
#include "fission/services/autosave.h"
#include "fission/services/log.h"
#include "fission/services/recent_files.h"
#include "fission/services/recovery_store.h"
#include "fission/services/settings.h"
#include "fission/services/startup_clock.h"
#include "fission/ui/align_controller.h"
#include "fission/ui/app_info.h"
#include "fission/ui/app_options.h"
#include "fission/ui/command_search.h"
#include "fission/ui/distance_controller.h"
#include "fission/ui/document_model.h"
#include "fission/ui/export_controller.h"
#include "fission/ui/file_controller.h"
#include "fission/ui/gizmo_controller.h"
#include "fission/ui/handle_controller.h"
#include "fission/ui/import_controller.h"
#include "fission/ui/kit_controller.h"
#include "fission/ui/language.h"
#include "fission/ui/mission_controller.h"
#include "fission/ui/numbers.h"
#include "fission/ui/placement_controller.h"
#include "fission/ui/preferences.h"
#include "fission/ui/rotate_controller.h"
#include "fission/ui/scale_controller.h"
#include "fission/ui/selection_controller.h"
#include "fission/ui/shape_previews.h"
#include "fission/ui/share_controller.h"
#include "fission/ui/sketch_controller.h"
#include "fission/ui/snap_session.h"
#include "fission/ui/theme.h"
#include "fission/ui/viewport_3d.h"

#include <QtQml/qqml.h>
#include <spdlog/spdlog.h>

namespace {

// Why a project did not open, for the log of a test: what the program says (`code`, see
// `FileController::fileProblem`) and what the file looks like from outside.
QString whyNotOpened(const QString& path, const QString& code) {
    const QString said = code.isEmpty() ? QStringLiteral("no reason given") : code;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QStringLiteral("%1; the file cannot be read: %2").arg(said, file.errorString());
    }
    if (file.peek(64).startsWith("version https://git-lfs")) {
        return QStringLiteral("%1; the file is only the placeholder of Git LFS: check out with LFS")
            .arg(said);
    }
    return QStringLiteral("%1; the file has %2 bytes").arg(said).arg(file.size());
}

// Developer option --simulate: plays pointer actions through the real input path of the 3D view
// (graphics card, pick pass, selection), one every 350 ms. Calls `done` when the last one had
// time to show its result.
// Set by --simulate "expect:..." when what was expected did not happen.
int g_simulationFailure = 0;
// Where `expectsection:` last saw the section plane (mm along its axis).
double g_planeSeen = 0.0;

// A mouse event through the window, at a point of the 3D view: as a hand would do it.
void sendMouse(QQuickWindow* window, fission::ui::Viewport3D* viewport, QEvent::Type type,
               const QPointF& inView, Qt::MouseButtons buttons) {
    const QPointF scene = viewport->mapToScene(inView);
    // A move names no button (it is only held); press and release name the left one.
    const Qt::MouseButton changed = type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton;
    QMouseEvent event(type, scene, window->mapToGlobal(scene.toPoint()), changed, buttons,
                      Qt::NoModifier);
    viewport->setPlayedInput(true);
    QCoreApplication::sendEvent(window, &event);
    viewport->setPlayedInput(false);
}

// The queue of steps (see `drainActions`): steps that are due but wait behind a step that waits
// for the model. A check must not run before them, or it sees the document without the steps
// written before it (an undo and the choosing of a step after it, for example).
struct DueStep {
    int planned = 0; // ms after the start of the simulation
    std::function<void()> run;
};
std::deque<DueStep> g_actionQueue;
int g_waitingSteps = 0;

// Pulls that have been started and are not let go yet. A check waits for them, so that it never
// sees the middle of a pull (a loaded machine may fire the timer of a check before the last move).
int g_pullsRunning = 0;

// Press at `start()` (asked when the press happens), pull by `pull` view pixels in `steps`
// moves, let go. Returns the delay after the last event.
// Runs `check` once the model has worked out the last change, so that a check sees the values of
// the document and not those of the change before (what `stepValues` shows until the result is
// there). A window that was busy for a moment fires the timers of an action and of the check
// after it at once; without this the check came too early now and then. While the model
// calculates, it waits as long as that takes (the time limit of the test ends it); otherwise it
// gives up after `patience` milliseconds and checks anyway.
void whenCalculated(QObject* context, fission::ui::DocumentModel* model,
                    std::function<void()> check, int patience = 5000, bool countSteps = true) {
    // Also not while a shape is still being put down: on a slow machine (CI with the memory
    // checker) the check came before the shape was let go, and a hole cuts only then.
    const bool done = g_pullsRunning == 0 &&
                      (!countSteps || (g_waitingSteps == 0 && g_actionQueue.empty())) &&
                      !model->placing() && !model->calculating() && model->result() &&
                      model->result()->revision == model->document().revision();
    if (done || patience <= 0) {
        check();
        return;
    }
    QTimer::singleShot(50, context,
                       [context, model, check = std::move(check), patience, countSteps]() mutable {
                           const int left = model->calculating() ? patience : patience - 50;
                           whenCalculated(context, model, std::move(check), left, countSteps);
                       });
}

// The steps of a simulation run in the order they are written. A step that waits for the model
// (`whenCalculated`) holds back every later step whose timer is already due: they queue up behind
// it and run when it has run, otherwise a later `value:` could meet a shape that a waiting `put:`
// has not made yet, and a check that waits would see what the steps after it have done.
//
// Steps that are late keep a distance, too, the planned one up to `kLeastGap`: when the program was
// busy for a while, all their timers are due at once, and without a pause a button that a click
// has just brought up is not there yet when the next step looks for it.
void drainActions() {
    constexpr int kLeastGap = 100; // ms: some frames, also on a busy machine
    static QElapsedTimer sinceLast;
    static int lastPlanned = 0;
    static bool pausing = false;
    while (g_waitingSteps == 0 && !pausing && !g_actionQueue.empty()) {
        const int planned = g_actionQueue.front().planned;
        if (sinceLast.isValid()) {
            const int gap = std::clamp(planned - lastPlanned, 0, kLeastGap);
            const int left = gap - static_cast<int>(sinceLast.elapsed());
            if (left > 0) {
                pausing = true;
                QTimer::singleShot(left, Qt::PreciseTimer, qApp, [] {
                    pausing = false;
                    drainActions();
                });
                return;
            }
        }
        const auto step = std::move(g_actionQueue.front().run);
        g_actionQueue.pop_front();
        lastPlanned = planned;
        sinceLast.start(); // a check that is done at once comes back here from inside `step`
        step();
        sinceLast.start(); // the step may have taken long itself
    }
}

// Like whenCalculated, but for a step of the simulation: later steps wait for `check`.
void whenCalculatedInOrder(QObject* context, fission::ui::DocumentModel* model,
                           std::function<void()> check) {
    ++g_waitingSteps;
    // countSteps = false: this step is itself counted in `g_waitingSteps`.
    whenCalculated(
        context, model,
        [check = std::move(check)] {
            check();
            --g_waitingSteps;
            drainActions();
        },
        5000, false);
}

void scheduleAction(int delay, QObject* context, std::function<void()> step) {
    QTimer::singleShot(delay, Qt::PreciseTimer, context, [delay, step = std::move(step)] {
        g_actionQueue.push_back({delay, step});
        drainActions();
    });
}

// Waits until `holds`, at most `patience` milliseconds, and then calls `then` with whether it did;
// later steps of the simulation wait too. For what the interface does a moment after the click: a
// double click is only told from two single ones when its time is over.
void waitUntil(QObject* context, std::function<bool()> holds, std::function<void(bool)> then,
               int patience) {
    ++g_waitingSteps;
    const auto look = [context, holds = std::move(holds), then = std::move(then),
                       patience](const auto& again, int waited) -> void {
        const bool there = holds();
        if (!there && waited < patience) {
            QTimer::singleShot(50, context, [again, waited] { again(again, waited + 50); });
            return;
        }
        if (there && waited > 0) {
            qInfo("waited %d ms for the interface", waited);
        }
        then(there);
        --g_waitingSteps;
        drainActions();
    };
    look(look, 0);
}

// The first item of the interface with this object name that is seen, or null.
QQuickItem* seenItem(QQuickItem* item, const QString& name) {
    if (item->objectName() == name && item->isVisible()) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = seenItem(child, name)) {
            return found;
        }
    }
    return nullptr;
}

// Further down in a list that scrolls (the panel on the right): scroll there first, as a hand
// would, or the pointer would land outside of it.
void scrollTo(QQuickItem* item, const QPointF& inItem) {
    for (QQuickItem* list = item->parentItem(); list != nullptr; list = list->parentItem()) {
        if (!list->inherits("QQuickFlickable")) {
            continue;
        }
        const double y = item->mapToItem(list, inItem).y();
        if (y < 0 || y > list->height()) {
            const double end =
                std::max(0.0, list->property("contentHeight").toDouble() - list->height());
            list->setProperty("contentY", std::clamp(list->property("contentY").toDouble() + y -
                                                         list->height() / 2,
                                                     0.0, end));
        }
    }
}

// See the action "expectcard".
void expectTooltipCard(QQuickWindow* window, const QString& name) {
    const auto fail = [&name](const QString& why) {
        qWarning().noquote() << QStringLiteral("the card of %1: %2").arg(name, why);
        g_simulationFailure = 5;
    };
    QQuickItem* item = seenItem(window->contentItem(), name);
    if (item == nullptr) {
        fail(QStringLiteral("there is no such item"));
        return;
    }
    const auto moveTo = [window, item](double x, double y) {
        const QPointF scene = item->mapToScene(QPointF(x, y));
        QMouseEvent event(QEvent::MouseMove, scene, window->mapToGlobal(scene.toPoint()),
                          Qt::NoButton, Qt::NoButton, Qt::NoModifier);
        event.setTimestamp(static_cast<quint64>(QDateTime::currentMSecsSinceEpoch()));
        QCoreApplication::sendEvent(window, &event);
    };
    ++g_waitingSteps; // the steps after it wait
    QObject* card = nullptr;
    QElapsedTimer clock;
    clock.start();
    while (card == nullptr && clock.elapsed() < 8000) {
        // A gallery that has just opened gets its places a moment later.
        scrollTo(item, QPointF(item->width() / 3, item->height() / 2));
        // Again and again: a real pointer elsewhere on the screen may take the hover away.
        moveTo(item->width() / 3, item->height() / 2);
        QEventLoop pause;
        QTimer::singleShot(1000, &pause, &QEventLoop::quit);
        pause.exec();
        for (QObject* child : item->children()) {
            if (child->property("animationSlot").isValid() && child->property("opened").toBool()) {
                card = child;
            }
        }
    }
    --g_waitingSteps;
    if (card == nullptr) {
        fail(QStringLiteral("it does not come"));
        return;
    }
    const auto* content = card->property("contentItem").value<QQuickItem*>();
    const double width = card->property("width").toDouble();
    const double height = card->property("height").toDouble();
    QRectF words;
    for (const QQuickItem* line :
         content != nullptr ? content->childItems() : QList<QQuickItem*>()) {
        if (line->isVisible()) {
            words |= QRectF(line->x(), line->y(), line->width(), line->height());
        }
    }
    if (card->property("title").toString().isEmpty() ||
        card->property("sentence").toString().isEmpty()) {
        fail(QStringLiteral("a title or a sentence is missing"));
    } else if (width < 200.0 || width > 400.0 || height < 40.0 || height > 300.0 ||
               words.width() < 180.0 || words.height() > height || words.width() > width) {
        fail(QStringLiteral("it is %1 x %2 with words of %3 x %4")
                 .arg(width)
                 .arg(height)
                 .arg(words.width())
                 .arg(words.height()));
    }
}

// A check in the order of the steps: it waits for the result of the steps before it, and the steps
// after it wait for the check.
void checkAfter(int delay, QObject* context, fission::ui::DocumentModel* model,
                std::function<void()> check) {
    scheduleAction(delay, context, [context, model, check = std::move(check)] {
        whenCalculatedInOrder(context, model, check);
    });
}

// A check of something that comes a little later than the model: looks again for up to 20 seconds
// after the model has calculated, and the steps after it wait. `problem` says what was found
// instead.
void waitUntil(int delay, QObject* context, fission::ui::DocumentModel* model,
               std::function<bool()> holds, std::function<QString()> problem) {
    scheduleAction(delay, context,
                   [context, model, holds = std::move(holds), problem = std::move(problem)] {
                       ++g_waitingSteps;
                       auto* timer = new QTimer(context);
                       QElapsedTimer since;
                       since.start();
                       QObject::connect(timer, &QTimer::timeout, timer, [=]() mutable {
                           const bool good = holds();
                           if (!good && model->calculating()) {
                               since.restart(); // the time limit of the test ends that
                               return;
                           }
                           if (!good && since.elapsed() < 20000) {
                               return;
                           }
                           if (!good) {
                               qWarning().noquote() << problem();
                               g_simulationFailure = 21;
                           }
                           timer->stop();
                           timer->deleteLater();
                           --g_waitingSteps;
                           drainActions();
                       });
                       timer->start(100);
                   });
}

// Calls `then` after the window has drawn `frames` more frames; after `patience` milliseconds
// anyway (a window that has nothing to draw sends no frame). `then` runs exactly once.
void afterFrames(fission::ui::Viewport3D* viewport, int frames, int patience,
                 std::function<void()> then) {
    struct State {
        int left;
        bool done = false;
        std::function<void()> then;
        QMetaObject::Connection connection;
    };
    auto state = std::make_shared<State>();
    state->left = frames;
    state->then = std::move(then);
    QQuickWindow* window = viewport->window();
    const auto finish = [state, viewport] {
        if (state->done) {
            return;
        }
        state->done = true;
        QObject::disconnect(state->connection);
        // Not from inside the signal of the window: the next event of the loop.
        QTimer::singleShot(0, viewport, state->then);
    };
    if (window != nullptr) {
        // The connection holds `finish` (and `state`), not the other way round: `state` keeps
        // only the handle of the connection, so there is no ring that is never freed.
        state->connection =
            QObject::connect(window, &QQuickWindow::frameSwapped, viewport, [state, finish] {
                if (--state->left <= 0) {
                    finish();
                }
            });
    }
    QTimer::singleShot(patience, viewport, finish);
    if (window != nullptr) {
        window->update();
    }
}

// The row named `name` is being renamed (checked again every 100 ms for `patience` ms); otherwise
// the program ends with an error. Each step schedules the next one with copies: nothing refers
// to itself.
void waitForRowEditing(QObject* context, std::function<QQuickItem*()> findRow, QString name,
                       int patience) {
    const QQuickItem* row = findRow();
    if (row != nullptr && row->property("editing").toBool()) {
        return;
    }
    if (patience > 0) {
        QTimer::singleShot(
            100, context,
            [context, findRow = std::move(findRow), name = std::move(name), patience] {
                waitForRowEditing(context, findRow, name, patience - 100);
            });
        return;
    }
    qWarning().noquote() << QStringLiteral("expected %1 to be renamed now").arg(name);
    g_simulationFailure = 5;
}

// Holds back the later steps until the view has answered the click that was just asked for (it
// answers with the next drawn frame, which comes late on a busy machine), at most two seconds.
void waitForAnswer(fission::ui::Viewport3D* viewport) {
    ++g_waitingSteps;
    auto* answered = new QObject(viewport); // lives until the answer is here
    const auto done = [answered] {
        if (answered->property("done").toBool()) {
            return;
        }
        answered->setProperty("done", true);
        answered->deleteLater();
        --g_waitingSteps;
        drainActions();
    };
    QObject::connect(
        viewport, &fission::ui::Viewport3D::picked, answered,
        [done](int intent) {
            if (intent != static_cast<int>(fission::ui::Viewport3D::PickIntent::hover)) {
                done();
            }
        },
        Qt::QueuedConnection); // after the program has dealt with it
    QObject::connect(viewport, &fission::ui::Viewport3D::regionPicked, answered, done,
                     Qt::QueuedConnection);
    QTimer::singleShot(2000, answered, done);
}

// One pull of the pointer. Every timer holds the pull, so it lives until its last move.
struct Pull : std::enable_shared_from_this<Pull> {
    QQuickWindow* window = nullptr;
    fission::ui::Viewport3D* viewport = nullptr;
    std::function<QPointF()> start;
    QPointF pull;
    int steps = 1;
    bool hold = false;
    QPointF from;

    // The press waits for what it presses on: `start()` finds nothing (a null point) while the
    // shape that carries the handle is not calculated yet, which a loaded machine makes likely.
    // The moves follow the press, whenever it happens, so the pull is never begun on nothing.
    void press(int patience) {
        from = start();
        if (from.isNull() && patience > 0) {
            QTimer::singleShot(50, viewport, [self = shared_from_this(), patience] {
                self->press(patience - 50);
            });
            return;
        }
        sendMouse(window, viewport, QEvent::MouseButtonPress, from, Qt::LeftButton);
        next(1);
    }

    void next(int step) {
        QTimer::singleShot(90, viewport, [self = shared_from_this(), step] {
            if (step > self->steps) {
                if (!self->hold) {
                    sendMouse(self->window, self->viewport, QEvent::MouseButtonRelease,
                              self->from + self->pull, Qt::NoButton);
                }
                --g_pullsRunning;
                --g_waitingSteps;
                drainActions();
                return;
            }
            sendMouse(self->window, self->viewport, QEvent::MouseMove,
                      self->from + self->pull * step / self->steps, Qt::LeftButton);
            self->next(step + 1);
        });
    }
};

// "name=value, ..." of the chosen step, for the message of a check that failed.
QString stepValueList(fission::ui::DocumentModel* model) {
    QStringList parts;
    for (const QVariant& entry : model->stepValues()) {
        const QVariantMap map = entry.toMap();
        parts << QStringLiteral("%1=%2").arg(map["name"].toString()).arg(map["value"].toDouble());
    }
    return parts.join(QStringLiteral(", "));
}

int pressAndPull(QQuickWindow* window, fission::ui::Viewport3D* viewport, int delay,
                 std::function<QPointF()> start, QPointF pull, int steps, bool hold,
                 fission::ui::DocumentModel* waitFor) {
    auto action = std::make_shared<Pull>();
    action->window = window;
    action->viewport = viewport;
    action->start = std::move(start);
    action->pull = pull;
    action->steps = steps;
    action->hold = hold;
    delay += 350;
    scheduleAction(delay, viewport, [action, viewport, waitFor] {
        // A step like the others: those after it wait until the pull is let go (`Pull::next`).
        ++g_waitingSteps;
        const auto begin = [action] {
            ++g_pullsRunning;
            action->press(5000);
        };
        // The press comes once the model has worked out the steps before it and the view has drawn
        // the result, as when a person looks and then takes the handle (the handles and the parts
        // of a gizmo are where they were before while a result is on its way, and the dot a mouse
        // press must hit is only moved when the view is drawn).
        // countSteps = false: this pull is itself counted in `g_waitingSteps`.
        whenCalculated(
            viewport, waitFor, [viewport, begin] { afterFrames(viewport, 2, 400, begin); }, 5000,
            false);
    });
    // The planned end of the pull; the steps after it wait for the real one.
    delay += 90 * steps;
    return hold ? delay : delay + 90;
}

} // namespace

int simulationFailure() {
    return g_simulationFailure;
}

void playActions(QQuickWindow* window, fission::ui::Viewport3D* viewport,
                 fission::ui::PlacementController* placement, fission::ui::DocumentModel* model,
                 fission::ui::HandleController* handles, fission::ui::GizmoController* gizmo,
                 fission::ui::RotateController* rotate, fission::ui::ScaleController* scale,
                 fission::ui::DistanceController* distances, fission::ui::AlignController* align,
                 fission::ui::SelectionController* selection, fission::ui::SketchController* sketch,
                 fission::ui::FileController* files, fission::ui::ExportController* exporter,
                 fission::ui::ShareController* share, fission::ui::ImportController* importer,
                 fission::ui::Preferences* preferences, fission::ui::MissionController* missions,
                 fission::ui::KitController* kits, const QString& actions,
                 std::function<void()> done) {
    // All steps are timers counted from now. They are precise timers: a coarse one (Qt's
    // default above 2 s) may fire up to 5 % late, so a key could come after the check that
    // follows it.
    // The camera distance stored by "markcamera"; "expectcamera:closer/farther" compare with it.
    auto markedCameraDistance = std::make_shared<double>(0.0);
    int delay = 0;
    for (const QString& action : actions.split(QLatin1Char(';'), Qt::SkipEmptyParts)) {
        const int colon = action.indexOf(QLatin1Char(':'));
        const QString kind = action.left(colon).trimmed();
        QList<double> numbers;
        QString shape; // drop:sphere,x,y and put:sphere start with the name of a shape
        if (kind == QLatin1String("wait")) {
            // wait:3000 - nothing happens for so many milliseconds (a file chosen from outside,
            // e.g. by a browser test, needs that time).
            delay += std::clamp(action.mid(colon + 1).trimmed().toInt(), 0, 60000);
            continue;
        }
        if (kind == QLatin1String("expect")) {
            // expect:width,40 - the chosen step has at least this value, and no drag is left
            // hanging. Otherwise the program ends with an error (for the tests).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            checkAfter(delay, viewport, model, [model, handles, spec] {
                double value = -1.0;
                for (const QVariant& entry : model->stepValues()) {
                    if (entry.toMap()["name"].toString() == spec.value(0)) {
                        value = entry.toMap()["value"].toDouble();
                    }
                }
                if (value < spec.value(1).toDouble() || handles->editing() ||
                    handles->handles().isEmpty()) {
                    qWarning().noquote()
                        << QStringLiteral(
                               "expected %1 >= %2, nothing being dragged and the handles "
                               "still there; found %3 (editing: %4, handles: %5)")
                               .arg(spec.value(0), spec.value(1))
                               .arg(value)
                               .arg(handles->editing())
                               .arg(handles->handles().size());
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("recipe")) {
            // recipe:box,cylinder,combine - the steps of the recipe are exactly these types, in
            // this order (a step "group" must never appear: holes cut without it). Otherwise the
            // program ends with an error (for the tests).
            QStringList wanted = action.mid(colon + 1).split(QLatin1Char(','));
            if (wanted == QStringList{QString()}) {
                wanted.clear(); // "recipe:" - no steps at all
            }
            delay += 350;
            checkAfter(delay, viewport, model, [model, wanted] {
                QStringList found;
                for (const QVariant& step : model->recipe()) {
                    found << step.toMap()["type"].toString();
                }
                if (found != wanted) {
                    qWarning().noquote()
                        << QStringLiteral("expected the recipe %1; found %2")
                               .arg(wanted.join(QLatin1Char(',')), found.join(QLatin1Char(',')));
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("point")) {
            // point:cornerRadius - the pointer goes onto the handle of that value and stays there
            // (a real mouse move through the window): what it shows then can be photographed.
            const QString parameter = action.mid(colon + 1);
            delay += 350;
            scheduleAction(delay, viewport, [window, viewport, handles, parameter] {
                for (const QVariant& entry : handles->handles()) {
                    if (entry.toMap()["parameter"].toString() != parameter) {
                        continue;
                    }
                    const QPointF scene = viewport->mapToScene(
                        QPointF(entry.toMap()["x"].toDouble(), entry.toMap()["y"].toDouble()));
                    QMouseEvent event(QEvent::MouseMove, scene,
                                      window->mapToGlobal(scene.toPoint()), Qt::NoButton,
                                      Qt::NoButton, Qt::NoModifier);
                    viewport->setPlayedInput(true);
                    QCoreApplication::sendEvent(window, &event);
                    viewport->setPlayedInput(false);
                }
            });
            continue;
        }
        if (kind == QLatin1String("grab")) {
            // grab:width,40,0,8 - press on the handle of "width", pull it 40 x 0 view pixels in
            // 8 small moves, let go: real mouse events through the window, as a hand would do. With
            // ",hold" at the end the button stays down.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 4 ? std::max(1, spec[3].toInt()) : 8;
            const QString parameter = spec.value(0);
            delay = pressAndPull(
                window, viewport, delay,
                [handles, parameter] {
                    for (const QVariant& entry : handles->handles()) {
                        if (entry.toMap()["parameter"].toString() == parameter) {
                            return QPointF(entry.toMap()["x"].toDouble(),
                                           entry.toMap()["y"].toDouble());
                        }
                    }
                    return QPointF();
                },
                QPointF(spec.value(1).toDouble(), spec.value(2).toDouble()), steps,
                spec.value(4) == QLatin1String("hold"), model);
            continue;
        }
        if (kind == QLatin1String("gizmo")) {
            // gizmo:x,40,0,8 - press on a part of the gizmo, pull, let go (as for grab).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 4 ? std::max(1, spec[3].toInt()) : 8;
            const QString part = spec.value(0);
            delay = pressAndPull(
                window, viewport, delay,
                [gizmo, part] {
                    for (const QVariant& entry : gizmo->parts()) {
                        if (entry.toMap()["part"].toString() == part) {
                            return QPointF(entry.toMap()["x"].toDouble(),
                                           entry.toMap()["y"].toDouble());
                        }
                    }
                    return QPointF();
                },
                QPointF(spec.value(1).toDouble(), spec.value(2).toDouble()), steps,
                spec.value(4) == QLatin1String("hold"), model);
            continue;
        }
        if (kind == QLatin1String("ring")) {
            // ring:z,60,8 - press the ring where it is easiest to take, go 60 degrees round it
            // in 8 small moves, let go (real mouse events, as for grab).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const QString part = spec.value(0).trimmed();
            const double degrees = spec.value(1).toDouble();
            const int steps = spec.size() >= 3 ? std::max(1, spec[2].toInt()) : 8;
            const bool hold = spec.value(3).trimmed() == QLatin1String("hold");
            auto from = std::make_shared<double>(0.0);
            delay += 350;
            scheduleAction(delay, viewport, [window, viewport, rotate, part, from] {
                *from = rotate->grabAngle(part);
                sendMouse(window, viewport, QEvent::MouseButtonPress,
                          rotate->ringPoint(part, *from), Qt::LeftButton);
            });
            for (int step = 1; step <= steps; ++step) {
                delay += 90;
                scheduleAction(
                    delay, viewport, [window, viewport, rotate, part, from, degrees, step, steps] {
                        sendMouse(window, viewport, QEvent::MouseMove,
                                  rotate->ringPoint(part, *from + degrees * step / steps),
                                  Qt::LeftButton);
                    });
            }
            if (!hold) {
                delay += 90;
                scheduleAction(delay, viewport, [window, viewport, rotate, part, from, degrees] {
                    sendMouse(window, viewport, QEvent::MouseButtonRelease,
                              rotate->ringPoint(part, *from + degrees), Qt::NoButton);
                });
            }
            continue;
        }
        if (kind == QLatin1String("corner")) {
            // corner:1,40,-20,8 - press a corner square of the tool Size, pull, let go.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 4 ? std::max(1, spec[3].toInt()) : 8;
            const int corner = spec.value(0).toInt();
            delay = pressAndPull(
                window, viewport, delay,
                [scale, corner] {
                    const QVariantMap entry = scale->corners().value(corner).toMap();
                    return QPointF(entry["x"].toDouble(), entry["y"].toDouble());
                },
                QPointF(spec.value(1).toDouble(), spec.value(2).toDouble()), steps,
                spec.value(4).trimmed() == QLatin1String("hold"), model);
            continue;
        }
        if (kind == QLatin1String("drag")) {
            // drag:500,300,40,0,8 - press at (500, 300) in the 3D view, pull, let go.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 5 ? std::max(1, spec[4].toInt()) : 8;
            const QPointF at(spec.value(0).toDouble(), spec.value(1).toDouble());
            delay = pressAndPull(
                window, viewport, delay, [at] { return at; },
                QPointF(spec.value(2).toDouble(), spec.value(3).toDouble()), steps, false, model);
            continue;
        }
        if (action.trimmed() == QLatin1String("filtermenu")) { // opens "Choose: ..."
            delay += 350;
            scheduleAction(delay, viewport,
                           [window] { window->setProperty("filterMenuOpen", true); });
            continue;
        }
        if (kind == QLatin1String("flyout")) { // flyout:combine - opens that group of the palette
            const QString group = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport,
                           [window, group] { window->setProperty("flyout", group); });
            continue;
        }
        if (kind == QLatin1String("expectflyout")) {
            // expectflyout:shapes - that group of the palette is open; expectflyout: (empty) -
            // none.
            const QString group = action.mid(colon + 1).trimmed();
            delay += 400;
            scheduleAction(delay, viewport, [window, group] {
                const QString open = window->property("flyout").toString();
                if (open != group) {
                    qWarning().noquote()
                        << QStringLiteral("the open group is \"%1\", expected \"%2\"")
                               .arg(open, group);
                    g_simulationFailure = 11;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsketch")) {
            // expectsketch:active - the sketch mode is in this state: idle | picking | active.
            const QString state = action.mid(colon + 1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [window, state] {
                const QString now = window->property("sketchState").toString();
                if (now != state) {
                    qWarning().noquote()
                        << QStringLiteral("the sketch mode is \"%1\", expected \"%2\"")
                               .arg(now, state);
                    g_simulationFailure = 12;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchplane")) {
            // expectsketchplane:face - the last sketch step of the recipe lies on a face of a
            // body (it reads the body and points at the face); expectsketchplane:ground - on a
            // plane of the bed; expectsketchplane:helper - on a helper plane (AP-2.12c).
            const QString where = action.mid(colon + 1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [model, where] {
                bool found = false;
                bool onFace = false;
                bool onHelper = false;
                for (const fission::core::Feature& step : model->document().features()) {
                    if (step.type == "sketch") {
                        found = true;
                        onHelper = fission::core::datumRefOf(step) != nullptr;
                        onFace = !onHelper && step.refs.contains("plane") && !step.inputs.empty();
                    }
                }
                const QString actual = onHelper ? QStringLiteral("helper")
                                       : onFace ? QStringLiteral("face")
                                                : QStringLiteral("ground");
                if (!found || actual != where) {
                    qWarning().noquote()
                        << QStringLiteral("expected a sketch on the %1; found %2")
                               .arg(where, found ? (onHelper ? QStringLiteral("a helper plane")
                                                    : onFace ? QStringLiteral("a face")
                                                             : QStringLiteral("the ground"))
                                                 : QStringLiteral("no sketch"));
                    g_simulationFailure = 13;
                }
            });
            continue;
        }
        if (kind == QLatin1String("sketchmove") || kind == QLatin1String("sketchclick") ||
            kind == QLatin1String("sketchdouble") || kind == QLatin1String("sketchmovemm") ||
            kind == QLatin1String("sketchclickmm")) {
            // sketchclick:600,400 - the pointer goes there and clicks on the sketch plane (the
            // drawing tools of the sketch mode; the plain click only asks what is under the
            // pointer). sketchdouble: a click and then the double click that follows it.
            // sketchmovemm:40,25 / sketchclickmm:40,25 - the same at a place of the GROUND plane
            // given in millimetres (u, v), wherever the view puts it on the screen.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const double x = spec.value(0).toDouble();
            const double y = spec.value(1).toDouble();
            const bool millimetres = kind.endsWith(QLatin1String("mm"));
            const bool click =
                kind != QLatin1String("sketchmove") && kind != QLatin1String("sketchmovemm");
            delay += 350;
            scheduleAction(delay, viewport, [viewport, kind, x, y, millimetres, click] {
                const QPointF at = millimetres ? viewport->project(x, y, 0.0) : QPointF(x, y);
                viewport->hoverAt(at.x(), at.y());
                if (click) {
                    emit viewport->leftClicked(at.x(), at.y());
                }
                if (kind == QLatin1String("sketchdouble")) {
                    emit viewport->leftDoubleClicked(at.x(), at.y());
                }
            });
            continue;
        }
        if (kind == QLatin1String("sketchdrag") || kind == QLatin1String("sketchdragmm")) {
            // sketchdrag:600,300,700,200 - the left button goes down at the first point, is pulled
            // to the second and let go (in the sketch mode: an arc from the end of the last
            // line; with the tool "trim" a stroke over pieces, as in `sketchdragmm:u1,v1,u2,v2`
            // which takes places of the ground plane in millimetres). A fifth word "hold" leaves
            // the button down, so that numbers can be typed (type:12,enter) before the element is
            // set.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const double x1 = spec.value(0).toDouble();
            const double y1 = spec.value(1).toDouble();
            const double x2 = spec.value(2).toDouble();
            const double y2 = spec.value(3).toDouble();
            const bool hold = spec.value(4).trimmed() == QLatin1String("hold");
            const bool millimetres = kind.endsWith(QLatin1String("mm"));
            delay += 350;
            scheduleAction(delay, viewport, [viewport, x1, y1, x2, y2, hold, millimetres] {
                const QPointF from = millimetres ? viewport->project(x1, y1, 0.0) : QPointF(x1, y1);
                const QPointF to = millimetres ? viewport->project(x2, y2, 0.0) : QPointF(x2, y2);
                viewport->hoverAt(from.x(), from.y());
                emit viewport->leftPressed(from.x(), from.y());
                emit viewport->leftDragged(to.x(), to.y());
                if (!hold) {
                    emit viewport->leftReleased(to.x(), to.y(), true);
                }
            });
            continue;
        }
        if (kind == QLatin1String("sketchpick")) {
            // sketchpick:F1/box/right - while a flat face or the ground is being asked for, the
            // face with this name is chosen, through the same path as a click on it.
            const QString name = action.mid(colon + 1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [model, sketch, name] {
                if (const auto result = model->result(); sketch != nullptr && result) {
                    for (const auto& [id, body] : result->bodies) {
                        for (const auto& face : body.faces) {
                            if (QString::fromStdString(face.name).endsWith(name) &&
                                sketch->pickFace(QString::fromStdString(id.value),
                                                 static_cast<int>(face.faceId))) {
                                return;
                            }
                        }
                    }
                }
                qWarning().noquote()
                    << QStringLiteral("sketchpick: no flat face is named \"%1\"").arg(name);
                g_simulationFailure = 17;
            });
            continue;
        }
        if (kind == QLatin1String("sketchpickplane")) {
            // sketchpickplane:2 - while a plane is being asked for, the helper plane at that
            // place of the recipe (from 1) is chosen, through the same path as a click on it
            // (AP-2.12c). Fails when that step is no helper plane that can be used.
            const int place = action.mid(colon + 1).trimmed().toInt();
            delay += 500;
            scheduleAction(delay, viewport, [model, sketch, place] {
                const auto& features = model->document().features();
                if (sketch != nullptr && place >= 1 && place <= static_cast<int>(features.size()) &&
                    sketch->pickHelperPlane(QString::fromStdString(
                        features[static_cast<std::size_t>(place - 1)].id.value))) {
                    return;
                }
                qWarning().noquote()
                    << QStringLiteral("sketchpickplane: step %1 is no helper plane").arg(place);
                g_simulationFailure = 17;
            });
            continue;
        }
        if (kind == QLatin1String("sketchtake")) {
            // sketchtake:F1/box/top - the tool "take over edge" takes over the face or edge with
            // this name (a face gives its whole border, an edge gives itself), through the same
            // path as a click on it. Fails when nothing was taken over.
            const QString name = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [sketch, name] {
                if (sketch == nullptr || !sketch->takeOverNamed(name)) {
                    qWarning().noquote()
                        << QStringLiteral("sketchtake: nothing was taken over from \"%1\"")
                               .arg(name);
                    g_simulationFailure = 17;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchregions")) {
            // expectsketchregions:3 - the sketch shows exactly that many closed areas;
            // expectsketchregions:3,selected - and one of them is chosen (",none": none is).
            // The areas are worked out in the background: this looks every 100 ms until they are
            // as expected, for at most 5 seconds, instead of guessing a moment.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int wanted = spec.value(0).trimmed().toInt();
            const QString choice = spec.value(1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [viewport, sketch, wanted, choice] {
                const auto right = [sketch, wanted, choice] {
                    if (sketch == nullptr || sketch->regionCount() != wanted ||
                        sketch->regionsBusy()) {
                        return false;
                    }
                    const bool chosen = !sketch->selectedRegion().isEmpty();
                    return choice.isEmpty() ||
                           (choice == QLatin1String("selected") ? chosen : !chosen);
                };
                auto* look = new QTimer(viewport);
                look->setInterval(100);
                look->setTimerType(Qt::PreciseTimer);
                QObject::connect(
                    look, &QTimer::timeout, look,
                    [look, right, sketch, wanted, choice, tries = 0]() mutable {
                        if (!right() && ++tries < 50) {
                            return;
                        }
                        look->stop();
                        look->deleteLater();
                        if (!right()) {
                            qWarning().noquote()
                                << QStringLiteral("the sketch shows %1 areas (chosen: \"%2\"), "
                                                  "expected %3 (%4)")
                                       .arg(sketch != nullptr ? sketch->regionCount() : -1)
                                       .arg(sketch != nullptr ? sketch->selectedRegion()
                                                              : QString())
                                       .arg(wanted)
                                       .arg(choice.isEmpty() ? QStringLiteral("any choice")
                                                             : choice);
                            g_simulationFailure = 19;
                        }
                    });
                look->start();
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchlinked") ||
            kind == QLatin1String("expectsketchfollow")) {
            // expectsketchlinked:4 - the sketches of the recipe hold exactly that many elements
            // that follow an edge of a body; expectsketchfollow:30,20 - the box round those
            // elements is that wide and high (mm), once the calculation that follows a change of
            // the body has finished (it waits for it, up to four seconds).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const bool follow = kind == QLatin1String("expectsketchfollow");
            delay += 500;
            const auto measure = [model] {
                struct Found {
                    int linked = 0;
                    double width = 0.0;
                    double height = 0.0;
                };
                Found found;
                double low[2] = {1e300, 1e300};
                double high[2] = {-1e300, -1e300};
                for (const fission::core::Feature& step : model->document().features()) {
                    if (!step.sketch) {
                        continue;
                    }
                    for (const fission::core::SketchElement& element : step.sketch->elements) {
                        if (!element.link) {
                            continue;
                        }
                        ++found.linked;
                        for (const fission::core::SketchPoint& point : element.points) {
                            low[0] = std::min(low[0], point.u);
                            low[1] = std::min(low[1], point.v);
                            high[0] = std::max(high[0], point.u);
                            high[1] = std::max(high[1], point.v);
                        }
                    }
                }
                if (found.linked > 0) {
                    found.width = high[0] - low[0];
                    found.height = high[1] - low[1];
                }
                return found;
            };
            const auto right = [measure, spec, follow] {
                const auto found = measure();
                return follow ? std::abs(found.width - spec.value(0).toDouble()) < 1e-6 &&
                                    std::abs(found.height - spec.value(1).toDouble()) < 1e-6
                              : found.linked == spec.value(0).toInt();
            };
            scheduleAction(delay, viewport, [viewport, model, right, measure, spec, follow] {
                whenCalculated(viewport, model, [viewport, right, measure, spec, follow] {
                    // The followed points are written after the calculation and calculated
                    // once more: look every 100 ms, at most 40 times. The timer belongs to the
                    // view and deletes itself when done.
                    auto* look = new QTimer(viewport);
                    look->setInterval(100);
                    look->setTimerType(Qt::PreciseTimer);
                    QObject::connect(look, &QTimer::timeout, look,
                                     [look, right, measure, spec, follow, tries = 0]() mutable {
                                         if (!right() && ++tries < 40) {
                                             return;
                                         }
                                         look->stop();
                                         look->deleteLater();
                                         if (!right()) {
                                             const auto found = measure();
                                             qWarning().noquote()
                                                 << QStringLiteral(
                                                        "linked sketch elements: %1, box "
                                                        "%2 x %3; expected %4 (%5)")
                                                        .arg(found.linked)
                                                        .arg(found.width)
                                                        .arg(found.height)
                                                        .arg(spec.join(QLatin1Char(',')),
                                                             follow ? QStringLiteral("box")
                                                                    : QStringLiteral("count"));
                                             g_simulationFailure = 18;
                                         }
                                     });
                    look->start();
                });
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchtool")) {
            // expectsketchtool:line - the drawing tool in use (empty: none).
            const QString tool = action.mid(colon + 1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [window, tool] {
                const QString now = window->property("sketchToolName").toString();
                if (now != tool) {
                    qWarning().noquote()
                        << QStringLiteral("the sketch tool is \"%1\", expected \"%2\"")
                               .arg(now, tool);
                    g_simulationFailure = 14;
                }
            });
            continue;
        }
        if (kind == QLatin1String("markcamera")) {
            // markcamera - the camera distance is stored now; expectcamera:closer /
            // expectcamera:farther compare the distance with it.
            delay += 350;
            scheduleAction(delay, viewport, [viewport, markedCameraDistance] {
                *markedCameraDistance = viewport->cameraDistance();
            });
            continue;
        }
        if (kind == QLatin1String("expectextent")) {
            // expectextent:maxy,45 - so far do the bodies in the view reach (minx, maxx, miny ...
            // maxz, in mm, within 0.1); otherwise the program ends with an error (for the tests).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const QString side = spec.value(0).trimmed();
            const double wanted = spec.value(1).toDouble();
            delay += 500;
            scheduleAction(delay, viewport, [viewport, model, side, wanted] {
                whenCalculatedInOrder(viewport, model, [model, side, wanted] {
                    const int axis = side.right(1).at(0).unicode() - 'x';
                    const bool least = side.startsWith(QLatin1String("min"));
                    double found = least ? 1e9 : -1e9;
                    if (const auto scene = model->scene()) {
                        for (const auto& body : scene->bodies) {
                            for (const auto& p : body.geometry().positions) {
                                const double at = static_cast<double>(axis == 0   ? p.x
                                                                      : axis == 1 ? p.y
                                                                                  : p.z);
                                found = least ? std::min(found, at) : std::max(found, at);
                            }
                        }
                    }
                    if (std::abs(found - wanted) > 0.1) {
                        qWarning().noquote() << QStringLiteral("the bodies reach to %1 = %2, "
                                                               "expected %3")
                                                    .arg(side)
                                                    .arg(found)
                                                    .arg(wanted);
                        g_simulationFailure = 21;
                    }
                });
            });
            continue;
        }
        if (kind == QLatin1String("expectcamera")) {
            // expectcamera:closer / expectcamera:farther - the camera stands closer to its
            // target / farther from it than at the last markcamera (the zoom keys + and -);
            // otherwise the program ends with an error (for the tests).
            const QString wanted = action.mid(colon + 1).trimmed();
            delay += 500;
            scheduleAction(delay, viewport, [viewport, markedCameraDistance, wanted] {
                const double now = viewport->cameraDistance();
                const bool ok = wanted == QLatin1String("closer") ? now < *markedCameraDistance
                                                                  : now > *markedCameraDistance;
                if (!ok) {
                    qWarning().noquote() << QStringLiteral("the camera distance is %1, expected "
                                                           "%2 than %3")
                                                .arg(now)
                                                .arg(wanted)
                                                .arg(*markedCameraDistance);
                    g_simulationFailure = 20;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchtyping")) {
            // expectsketchtyping:yes - the number fields of the element being drawn are open (a
            // digit was pressed); expectsketchtyping:no - they are not.
            const bool wanted = action.mid(colon + 1).trimmed() == QLatin1String("yes");
            delay += 500;
            scheduleAction(delay, viewport, [window, wanted] {
                const QObject* layer = window->findChild<QObject*>(QStringLiteral("sketchLayer"));
                const bool typing = layer != nullptr && layer->property("typing").toBool();
                if (typing != wanted) {
                    qWarning().noquote()
                        << QStringLiteral("the number fields of the sketch are %1, expected %2")
                               .arg(typing ? QStringLiteral("open") : QStringLiteral("closed"),
                                    wanted ? QStringLiteral("open") : QStringLiteral("closed"));
                    g_simulationFailure = 16;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsketchelements") ||
            kind == QLatin1String("expectsketchsize")) {
            // expectsketchelements:line=4,circle=1 - the sketches of the recipe hold exactly these
            // elements by kind (kinds not named: none; "helper=1" counts the aids among them);
            // expectsketchsize:40,25 - the box round all of them is that wide and high (mm).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const bool sizes = kind == QLatin1String("expectsketchsize");
            delay += 500;
            scheduleAction(delay, viewport, [model, spec, sizes] {
                std::map<QString, int> found;
                double low[2] = {1e300, 1e300};
                double high[2] = {-1e300, -1e300};
                for (const fission::core::Feature& step : model->document().features()) {
                    if (!step.sketch) {
                        continue;
                    }
                    for (const fission::core::SketchElement& element : step.sketch->elements) {
                        static const char* const names[] = {"point", "line", "circle", "arc",
                                                            "spline"};
                        found[QString::fromLatin1(names[static_cast<int>(element.kind)])] += 1;
                        if (element.construction) {
                            found[QStringLiteral("helper")] += 1; // aids are counted again
                        }
                        for (const fission::core::SketchPoint& point : element.points) {
                            low[0] = std::min(low[0], point.u);
                            low[1] = std::min(low[1], point.v);
                            high[0] = std::max(high[0], point.u);
                            high[1] = std::max(high[1], point.v);
                        }
                    }
                }
                bool right = true;
                if (sizes) {
                    right = std::abs((high[0] - low[0]) - spec.value(0).toDouble()) < 1e-6 &&
                            std::abs((high[1] - low[1]) - spec.value(1).toDouble()) < 1e-6;
                } else {
                    std::map<QString, int> wanted;
                    for (const QString& entry : spec) {
                        if (entry.trimmed().isEmpty()) {
                            continue;
                        }
                        wanted[entry.section(QLatin1Char('='), 0, 0).trimmed()] =
                            entry.section(QLatin1Char('='), 1, 1).toInt();
                    }
                    right = wanted == found;
                }
                if (!right) {
                    QStringList have;
                    for (const auto& [name, count] : found) {
                        have << QStringLiteral("%1=%2").arg(name).arg(count);
                    }
                    qWarning().noquote()
                        << QStringLiteral("the sketches hold [%1], box %2 x %3; expected %4")
                               .arg(have.join(QLatin1Char(',')))
                               .arg(high[0] - low[0])
                               .arg(high[1] - low[1])
                               .arg(spec.join(QLatin1Char(',')));
                    g_simulationFailure = 15;
                }
            });
            continue;
        }
        if (kind == QLatin1String("grid")) { // grid:0.1 - the step of snapping (0: automatic)
            const double step = action.mid(colon + 1).trimmed().toDouble();
            delay += 350;
            scheduleAction(delay, viewport,
                           [viewport, step] { viewport->setProperty("fixedSnapStep", step); });
            continue;
        }
        if (kind == QLatin1String("snap")) { // snap:off / snap:on - Shift held, or not
            const bool off = action.mid(colon + 1).trimmed() == QLatin1String("off");
            delay += 350;
            scheduleAction(delay, viewport, [gizmo, off] {
                gizmo->setSnapSuppressed(off);
                fission::ui::setSnappingSuppressedForTests(
                    off); // size handles, corners, putting down
            });
            continue;
        }
        if (kind == QLatin1String("tool")) { // tool:size - a tool of the palette
            const QString tool = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [window, tool] { window->setProperty("tool", tool); });
            continue;
        }
        if (kind == QLatin1String("distance")) {
            // distance:left,5 - type 5 into the distance measure on that side (left | right |
            // front | back) of the chosen body, as a click on the number and Enter would.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            scheduleAction(delay, viewport, [distances, model, spec] {
                // A person types the number they see: measure what is calculated, not what is
                // still being calculated (slow builds, e.g. with the address sanitizer).
                model->waitForCalculation();
                const int index = distances->indexOfSide(spec.value(0).trimmed());
                if (index < 0 || !distances->setDistance(index, spec.value(1).toDouble())) {
                    qWarning().noquote() << QStringLiteral("no distance %1 to set to %2")
                                                .arg(spec.value(0), spec.value(1));
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (action.trimmed() == QLatin1String("selectall")) { // all bodies chosen
            delay += 350;
            scheduleAction(delay, viewport, [selection] { selection->chooseAllBodies(); });
            continue;
        }
        if (kind == QLatin1String("step")) { // step:1 - choose that step of the recipe (from 0)
            const int step = action.mid(colon + 1).trimmed().toInt();
            delay += 350;
            scheduleAction(delay, viewport, [selection, model, step] {
                selection->chooseBody(model->bodyIndexOf(model->bodyOfStep(step)), false);
            });
            continue;
        }
        if (kind == QLatin1String("recipestep")) {
            // recipestep:0 - choose that step of the recipe (from 0), also one without a body.
            const int step = action.mid(colon + 1).trimmed().toInt();
            delay += 350;
            scheduleAction(delay, viewport, [model, step] {
                model->selectStep(step);
                if (model->currentStep() != step) {
                    qWarning().noquote() << QStringLiteral("no step %1 to choose").arg(step);
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("align")) {
            // align:x,min - click the point of the tool Move that lines the chosen bodies up
            // along x (or y, z): min | centre | max.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            scheduleAction(delay, viewport, [align, spec] {
                const int index = align->indexOf(spec.value(0).trimmed(), spec.value(1).trimmed());
                if (index < 0 || !align->align(index)) {
                    qWarning().noquote()
                        << QStringLiteral("no point to align %1 on %2 (or nothing moves)")
                               .arg(spec.value(0), spec.value(1));
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("menu")) {
            // menu:dropToBed - the same as choosing that entry of the menus (duplicate, copy,
            // paste, dropToBed, seatOnFace ...).
            const QString id = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [viewport, model, window, id] {
                // Not before the pulls before it are over and their result is in (a slow machine
                // starts a pull late).
                whenCalculatedInOrder(viewport, model, [window, id] {
                    QMetaObject::invokeMethod(window, "run", Q_ARG(QVariant, id));
                });
            });
            continue;
        }
        if (kind ==
            QLatin1String("marker")) { // marker:2 - the time marker behind 2 steps (-1: end)
            const int count = action.mid(colon + 1).trimmed().toInt();
            delay += 350;
            scheduleAction(delay, viewport, [model, count] { model->moveMarker(count); });
            continue;
        }
        if (kind == QLatin1String("rowdouble") || kind == QLatin1String("rowediting")) {
            // rowdouble:1 - a double click on the row of step 1 of the recipe (real mouse events);
            // rowediting:1 - that row is being renamed now (otherwise the program ends with an
            // error). "body:1" names a row of the body list instead.
            const QString which = action.mid(colon + 1).trimmed();
            const QString name = which.startsWith(QLatin1Char('b'))
                                     ? QStringLiteral("bodyRow_") + which.mid(1)
                                     : QStringLiteral("recipeRow_") + which;
            const auto findRow = [window, name] {
                std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                    if (item->objectName() == name) {
                        return item;
                    }
                    for (QQuickItem* child : item->childItems()) {
                        if (QQuickItem* found = find(child)) {
                            return found;
                        }
                    }
                    return static_cast<QQuickItem*>(nullptr);
                };
                return find(window->contentItem());
            };
            if (kind == QLatin1String("rowediting")) {
                delay += 350;
                // The double click is played back in real time and the program may be busy for a
                // moment: wait up to 3 s for the row to switch to renaming, then fail.
                scheduleAction(delay, viewport, [viewport, findRow, name] {
                    waitForRowEditing(viewport, findRow, name, 3000);
                });
                continue;
            }
            auto clock = std::make_shared<QElapsedTimer>();
            clock->start();
            for (const QEvent::Type type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease,
                                            QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
                delay += type == QEvent::MouseButtonPress ? 120 : 40;
                scheduleAction(delay, viewport, [window, findRow, type, clock] {
                    QQuickItem* row = findRow();
                    if (row == nullptr) {
                        return;
                    }
                    const QPointF scene =
                        row->mapToScene(QPointF(row->width() / 3, row->height() / 2));
                    const bool press = type == QEvent::MouseButtonPress;
                    QMouseEvent event(type, scene, window->mapToGlobal(scene.toPoint()),
                                      Qt::LeftButton, press ? Qt::LeftButton : Qt::NoButton,
                                      Qt::NoModifier);
                    // Real events carry the time they happened; the handler of a double tap
                    // measures the time between the two taps with it.
                    event.setTimestamp(static_cast<ulong>(clock->elapsed()));
                    QCoreApplication::sendEvent(window, &event);
                });
            }
            continue;
        }
        if (kind == QLatin1String("expectbelow")) {
            // expectbelow:menuentry_a,menuentry_b,... - the items of the interface with these
            // object names are seen, each one below the one before it.
            const QStringList names = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 400;
            scheduleAction(delay, viewport, [window, names] {
                const std::function<QQuickItem*(QQuickItem*, const QString&)> find =
                    [&find](QQuickItem* item, const QString& name) -> QQuickItem* {
                    if (item->objectName() == name && item->isVisible()) {
                        return item;
                    }
                    for (QQuickItem* child : item->childItems()) {
                        if (QQuickItem* found = find(child, name)) {
                            return found;
                        }
                    }
                    return nullptr;
                };
                double above = -1.0;
                for (const QString& name : names) {
                    const QQuickItem* item = find(window->contentItem(), name.trimmed());
                    const double y = item != nullptr ? item->mapToScene(QPointF(0, 0)).y() : -1.0;
                    if (y <= above) {
                        qWarning().noquote()
                            << QStringLiteral("item %1 is missing or not below the one before it")
                                   .arg(name);
                        g_simulationFailure = 10;
                    }
                    above = y;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectcard")) {
            // expectcard:tool_shapes - the pointer rests on that item of the interface until its
            // tooltip card is there, large enough for its title and its sentence (not a dot).
            const QString name = action.mid(colon + 1).trimmed();
            delay += 350;
            checkAfter(delay, viewport, model, [window, name] { expectTooltipCard(window, name); });
            continue;
        }
        if (kind == QLatin1String("clickitem") || kind == QLatin1String("rightclickitem") ||
            kind == QLatin1String("doubleclickitem")) {
            // clickitem:menu_rename - a click on the item of the interface with that object name
            // (rightclickitem: the right button; doubleclickitem: twice): real mouse events through
            // the window.
            const QString name = action.mid(colon + 1).trimmed();
            const Qt::MouseButton button =
                kind == QLatin1String("rightclickitem") ? Qt::RightButton : Qt::LeftButton;
            // A step changed just before may still be calculated: what the click is aimed at (a
            // problem badge, its way out) only exists after that.
            delay += 350;
            scheduleAction(delay, viewport,
                           [viewport, model] { whenCalculatedInOrder(viewport, model, [] {}); });
            std::vector<QEvent::Type> events{QEvent::MouseButtonPress, QEvent::MouseButtonRelease};
            if (kind == QLatin1String("doubleclickitem")) {
                events.insert(events.end(), {QEvent::MouseButtonPress, QEvent::MouseButtonRelease});
            }
            delay += 290;
            for (const QEvent::Type type : events) {
                delay += 60;
                scheduleAction(delay, viewport, [window, name, type, button] {
                    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                        if (item->objectName() == name && item->isVisible() && item->isEnabled()) {
                            return item;
                        }
                        for (QQuickItem* child : item->childItems()) {
                            if (QQuickItem* found = find(child)) {
                                return found;
                            }
                        }
                        return static_cast<QQuickItem*>(nullptr);
                    };
                    QQuickItem* item = find(window->contentItem());
                    if (item == nullptr) {
                        qWarning().noquote() << QStringLiteral("no item %1 to click").arg(name);
                        g_simulationFailure = 5;
                        return;
                    }
                    const bool press = type == QEvent::MouseButtonPress;
                    const QPointF inItem(item->width() / 3, item->height() / 2);
                    if (press) {
                        scrollTo(item, inItem);
                    }
                    const QPointF scene = item->mapToScene(inItem);
                    if (!QRectF(0, 0, window->width(), window->height()).contains(scene)) {
                        qWarning().noquote()
                            << QStringLiteral("item %1 lies outside the window").arg(name);
                        g_simulationFailure = 5;
                        return;
                    }
                    const auto send = [&](QEvent::Type kindOfEvent, Qt::MouseButton changed,
                                          Qt::MouseButtons held) {
                        QMouseEvent event(kindOfEvent, scene, window->mapToGlobal(scene.toPoint()),
                                          changed, held, Qt::NoModifier);
                        // Like the events of a real mouse: each has its own time.
                        event.setTimestamp(
                            static_cast<quint64>(QDateTime::currentMSecsSinceEpoch()));
                        QCoreApplication::sendEvent(window, &event);
                    };
                    if (press) { // a hand comes to the place before it presses
                        send(QEvent::MouseMove, Qt::NoButton, Qt::NoButton);
                    }
                    send(type, button, press ? Qt::MouseButtons(button) : Qt::NoButton);
                });
            }
            continue;
        }
        if (kind == QLatin1String("filter")) {
            // filter:edge - what the view hands over for choosing (everything, body, face, edge).
            const QString which = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [selection, which] { selection->setFilter(which); });
            continue;
        }
        if (kind == QLatin1String("knob")) {
            // knob:30,30,6 - press the round grip that shows over a hovered edge (hovermm: puts
            // the pointer there first), pull 30 x 30 view pixels in 6 moves, let go. The press
            // waits until the grip is shown.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 3 ? std::max(1, spec[2].toInt()) : 6;
            delay = pressAndPull(
                window, viewport, delay,
                [window, viewport] {
                    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                        if (item->objectName() == QLatin1String("edgeGripKnob") &&
                            item->isVisible()) {
                            return item;
                        }
                        for (QQuickItem* child : item->childItems()) {
                            if (QQuickItem* found = find(child)) {
                                return found;
                            }
                        }
                        return static_cast<QQuickItem*>(nullptr);
                    };
                    QQuickItem* knob = find(window->contentItem());
                    if (knob == nullptr) {
                        return QPointF();
                    }
                    return viewport->mapFromScene(
                        knob->mapToScene(QPointF(knob->width() / 2, knob->height() / 2)));
                },
                QPointF(spec.value(0).toDouble(), spec.value(1).toDouble()), steps, false, model);
            continue;
        }
        if (kind == QLatin1String("pullitem")) {
            // pullitem:regionGripKnob,0,-60,6 - press the middle of the item with that object name
            // (it may show up only a moment later), pull it 0 x -60 view pixels in 6 moves, let go
            // (real mouse events, as for grab). The press waits until the item is shown; further
            // down in a list it is scrolled to first.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const QString name = spec.value(0).trimmed();
            const int steps = spec.size() >= 4 ? std::max(1, spec[3].toInt()) : 6;
            delay = pressAndPull(
                window, viewport, delay,
                [window, viewport, name] {
                    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                        if (item->objectName() == name && item->isVisible()) {
                            return item;
                        }
                        for (QQuickItem* child : item->childItems()) {
                            if (QQuickItem* found = find(child)) {
                                return found;
                            }
                        }
                        return static_cast<QQuickItem*>(nullptr);
                    };
                    QQuickItem* item = find(window->contentItem());
                    if (item == nullptr) {
                        return QPointF();
                    }
                    const QPointF middle(item->width() / 2, item->height() / 2);
                    scrollTo(item, middle);
                    return viewport->mapFromScene(item->mapToScene(middle));
                },
                QPointF(spec.value(1).toDouble(), spec.value(2).toDouble()), steps, false, model);
            continue;
        }
        if (kind == QLatin1String("dragitem")) {
            // dragitem:leftPanelGrip,80 - press in the middle of the item with that object name,
            // pull it 80 pixels to the right (negative: left) in 6 moves, let go.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const QString name = spec.value(0).trimmed();
            const double dx = spec.value(1).toDouble();
            delay += 350;
            scheduleAction(delay, viewport, [window, name, dx] {
                std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                    if (item->objectName() == name && item->isVisible()) {
                        return item;
                    }
                    for (QQuickItem* child : item->childItems()) {
                        if (QQuickItem* found = find(child)) {
                            return found;
                        }
                    }
                    return static_cast<QQuickItem*>(nullptr);
                };
                QQuickItem* item = find(window->contentItem());
                if (item == nullptr) {
                    qWarning().noquote() << QStringLiteral("no item %1 to drag").arg(name);
                    g_simulationFailure = 5;
                    return;
                }
                const QPointF start =
                    item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
                const auto send = [&](QEvent::Type type, QPointF at, Qt::MouseButton changed,
                                      Qt::MouseButtons held) {
                    QMouseEvent event(type, at, window->mapToGlobal(at.toPoint()), changed, held,
                                      Qt::NoModifier);
                    event.setTimestamp(static_cast<quint64>(QDateTime::currentMSecsSinceEpoch()));
                    QCoreApplication::sendEvent(window, &event);
                };
                send(QEvent::MouseMove, start, Qt::NoButton, Qt::NoButton);
                send(QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
                constexpr int kMoves = 6;
                for (int i = 1; i <= kMoves; ++i) {
                    send(QEvent::MouseMove, start + QPointF(dx * i / kMoves, 0), Qt::NoButton,
                         Qt::LeftButton);
                }
                send(QEvent::MouseButtonRelease, start + QPointF(dx, 0), Qt::LeftButton,
                     Qt::NoButton);
            });
            continue;
        }
        if (kind == QLatin1String("markerdrag")) {
            // markerdrag:-150,8 - press on the time marker at the end of the recipe, pull it 150
            // view pixels up in 8 moves, let go: real mouse events, as a hand would do.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const int steps = spec.size() >= 2 ? std::max(1, spec[1].toInt()) : 8;
            delay = pressAndPull(
                window, viewport, delay,
                [window, viewport] {
                    // Visual children, not QObject children: what is on screen under the window.
                    std::function<QQuickItem*(QQuickItem*)> find = [&](QQuickItem* item) {
                        if (item->objectName() == QLatin1String("markerEnd")) {
                            return item;
                        }
                        for (QQuickItem* child : item->childItems()) {
                            if (QQuickItem* found = find(child)) {
                                return found;
                            }
                        }
                        return static_cast<QQuickItem*>(nullptr);
                    };
                    QQuickItem* line = find(window->contentItem());
                    if (line == nullptr) {
                        return QPointF();
                    }
                    return viewport->mapFromScene(
                        line->mapToScene(QPointF(line->width() / 2, line->height() / 2)));
                },
                QPointF(0.0, spec.value(0).toDouble()), steps, false, model);
            continue;
        }
        if (kind == QLatin1String("markerset")) { // markerset - the time marker is pulled back
            delay += 350;
            checkAfter(delay, viewport, model, [model] {
                if (model->marker() < 0) {
                    qWarning().noquote()
                        << QStringLiteral("expected the time marker to be pulled back");
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectpref")) {
            // expectpref:mouseStyle,blender - the setting has this value (settings are kept
            // between starts: the next start must find them).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            scheduleAction(delay, viewport, [preferences, spec] {
                const QString found = preferences->property(spec.value(0).toUtf8()).toString();
                if (found != spec.value(1)) {
                    qWarning().noquote() << QStringLiteral("expected the setting %1 = %2; found %3")
                                                .arg(spec.value(0), spec.value(1), found);
                    g_simulationFailure = 7;
                }
            });
            continue;
        }
        if (kind == QLatin1String("mission")) { // mission:keychain - started from the overview
            const QString id = action.mid(colon + 1).trimmed();
            delay += 600;
            scheduleAction(delay, viewport, [window, id] {
                QMetaObject::invokeMethod(window, "startMission", Q_ARG(QVariant, id),
                                          Q_ARG(QVariant, false));
            });
            continue;
        }
        if (kind == QLatin1String("expectmission")) {
            // expectmission:keychain,done - this mission is done; expectmission:keychain,3 - its
            // third step is the one to do now. The guide needs a moment to see it.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            const auto now = [missions] {
                return missions->finished() ? QStringLiteral("done")
                                            : QString::number(missions->step());
            };
            delay += 700;
            waitUntil(
                delay, viewport, model,
                [missions, spec, now] {
                    return missions->id() == spec.value(0) && now() == spec.value(1);
                },
                [missions, spec, now] {
                    return QStringLiteral("expected the mission %1 at %2; found %3 at %4 (%5)")
                        .arg(spec.value(0), spec.value(1), missions->id(), now(),
                             missions->stepTitle());
                });
            continue;
        }
        if (kind == QLatin1String("expectguide")) {
            // expectguide:Radius - what the guide advises now holds these words; empty: nothing
            const QString words = action.mid(colon + 1);
            delay += 700;
            waitUntil(
                delay, viewport, model,
                [missions, words] {
                    const QString said = missions->advice();
                    return words.isEmpty() ? said.isEmpty() : said.contains(words);
                },
                [missions, words] {
                    return QStringLiteral("expected the guide to say \"%1\"; it says \"%2\"")
                        .arg(words, missions->advice());
                });
            continue;
        }
        if (kind == QLatin1String("example")) { // example:keychain - opened from the start page
            const QString name = action.mid(colon + 1).trimmed();
            delay += 600;
            scheduleAction(delay, viewport, [files, name] {
                if (!files->openExample(name)) {
                    g_simulationFailure = 6;
                }
            });
            continue;
        }
        if (kind == QLatin1String("gallery")) { // gallery:snowflake - "Made like this"
            const QString id = action.mid(colon + 1).trimmed();
            delay += 600;
            scheduleAction(delay, viewport, [window, id] {
                QMetaObject::invokeMethod(window, "openExample", Q_ARG(QVariant, id));
            });
            continue;
        }
        if (kind == QLatin1String("expectfocus")) {
            // expectfocus:startTile_box - the item with the keyboard focus, or one round it;
            // expectfocus:width - the cursor is in the field of that value;
            // expectfocus:!startPage - the focus is not in there.
            QString name = action.mid(colon + 1).trimmed();
            const bool outside = name.startsWith(QLatin1Char('!'));
            if (outside) {
                name.remove(0, 1);
            }
            delay += 200;
            waitUntil(
                delay, viewport, model,
                [window, name, outside] {
                    const QQuickItem* item = window->activeFocusItem();
                    while (item != nullptr && item->objectName() != name &&
                           item->objectName() != QLatin1String("field_") + name) {
                        item = item->parentItem();
                    }
                    return (item != nullptr) != outside;
                },
                [name, outside] {
                    return outside ? QStringLiteral("the keyboard focus is still in %1").arg(name)
                                   : QStringLiteral("the keyboard focus is not on %1").arg(name);
                });
            continue;
        }
        if (kind == QLatin1String("expectmessage")) {
            // expectmessage:parameterOutOfRange,width,bigger than zero - what the message
            // catalogue says for that problem (a part of it).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 400;
            scheduleAction(delay, viewport, [window, spec] {
                const QVariantMap problem{{QStringLiteral("code"), spec.value(0)},
                                          {QStringLiteral("field"), spec.value(1)}};
                QVariant text;
                QMetaObject::invokeMethod(window, "problemText", Q_RETURN_ARG(QVariant, text),
                                          Q_ARG(QVariant, problem), Q_ARG(QVariant, QVariantMap{}));
                if (!text.toString().contains(spec.value(2))) {
                    qWarning().noquote()
                        << QStringLiteral("the message for %1 says \"%2\", expected %3")
                               .arg(spec.value(0), text.toString(), spec.value(2));
                    g_simulationFailure = 10;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expecttab")) {
            // expecttab:0,2 - the tab shown is number 0 (counted from 0) of 2 open tabs.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 600;
            scheduleAction(delay, viewport, [files, spec] {
                if (files->currentTab() != spec.value(0).toInt() ||
                    files->tabs().size() != spec.value(1).toInt()) {
                    qWarning().noquote()
                        << QStringLiteral("expected tab %1 of %2; found tab %3 of %4")
                               .arg(spec.value(0), spec.value(1))
                               .arg(files->currentTab())
                               .arg(files->tabs().size());
                    g_simulationFailure = 10;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectplanemoved")) {
            // expectplanemoved - the section plane has been moved away from where the last
            // `expectsection:` saw it: the grip of the plane was pulled (AP-2.11).
            delay += 600;
            scheduleAction(delay, viewport, [viewport] {
                const auto& plane = viewport->clipPlane();
                const QVector3D n = plane ? plane->normal : QVector3D();
                const int axis = std::abs(n.x()) > 0.5F ? 0 : std::abs(n.y()) > 0.5F ? 1 : 2;
                if (!plane || std::abs(plane->point[axis] - g_planeSeen) < 0.5) {
                    qWarning().noquote()
                        << QStringLiteral("the section plane is still at %1 mm").arg(g_planeSeen);
                    g_simulationFailure = 11;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectsection")) {
            // expectsection:off | x | -x | y | -y | z | -z - the section view is off, or cuts
            // away the side the named axis points to (AP-2.11).
            const QString wanted = action.mid(colon + 1).trimmed();
            delay += 600;
            scheduleAction(delay, viewport, [viewport, wanted] {
                QString found = QStringLiteral("off");
                if (const auto& plane = viewport->clipPlane()) {
                    const QVector3D n = plane->normal;
                    const int axis = std::abs(n.x()) > 0.5F ? 0 : std::abs(n.y()) > 0.5F ? 1 : 2;
                    found = QString::fromLatin1(n[axis] < 0.0F ? "-" : "") +
                            QString::fromLatin1(axis == 0   ? "x"
                                                : axis == 1 ? "y"
                                                            : "z");
                }
                if (const auto& plane = viewport->clipPlane()) {
                    const QVector3D n = plane->normal;
                    g_planeSeen = plane->point[std::abs(n.x()) > 0.5F   ? 0
                                               : std::abs(n.y()) > 0.5F ? 1
                                                                        : 2];
                }
                if (found != wanted) {
                    qWarning().noquote() << QStringLiteral("expected the section view %1; found %2")
                                                .arg(wanted, found);
                    g_simulationFailure = 11;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectmenu")) {
            // expectmenu:recent,1 - the menus have an entry "recent" with a submenu of at least
            // one entry (Pflege P20: "Open recent" is a submenu, not a flat list).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 400;
            scheduleAction(delay, viewport, [window, spec] {
                const QString wanted = spec.value(0).trimmed();
                const int least = spec.value(1).toInt();
                int found = -1;
                for (const QVariant& menu : window->property("menuModel").toList()) {
                    for (const QVariant& item :
                         menu.toMap().value(QStringLiteral("items")).toList()) {
                        const QVariantMap entry = item.toMap();
                        if (entry.value(QStringLiteral("id")).toString() == wanted &&
                            entry.contains(QStringLiteral("submenu"))) {
                            found = static_cast<int>(
                                entry.value(QStringLiteral("submenu")).toList().size());
                        }
                    }
                }
                if (found < least) {
                    qWarning().noquote()
                        << QStringLiteral("the submenu %1 has %2 entries, expected at least %3")
                               .arg(wanted)
                               .arg(found)
                               .arg(least);
                    g_simulationFailure = 10;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectbubble")) {
            // expectbubble:Breitee - the value bubble is still open and explains the typed text
            // (the line under it says this, a part of it).
            const QString part = action.mid(colon + 1).trimmed();
            delay += 400;
            scheduleAction(delay, viewport, [window, part] {
                const QObject* layer = window->findChild<QObject*>(QStringLiteral("handleLayer"));
                const QString shown =
                    layer != nullptr ? layer->property("bubbleProblem").toString() : QString();
                if (!shown.contains(part)) {
                    qWarning().noquote()
                        << QStringLiteral("the bubble says \"%1\", expected %2").arg(shown, part);
                    g_simulationFailure = 10;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectundo")) {
            // expectundo:addFeature - the next step to undo is of this kind (the list "Recent
            // actions"): a refused input must not have added one.
            const QString key = action.mid(colon + 1).trimmed();
            delay += 400;
            // Not in the middle of a pull: until the handle is let go the change is still open
            // and there is no step to undo yet (a slow machine runs the timer before the end).
            scheduleAction(delay, viewport, [viewport, model, key] {
                whenCalculatedInOrder(viewport, model, [model, key] {
                    const QString found = model->nextUndo()[QStringLiteral("key")].toString();
                    if (found != key) {
                        qWarning().noquote()
                            << QStringLiteral("the next undo is \"%1\", expected %2")
                                   .arg(found, key);
                        g_simulationFailure = 10;
                    }
                });
            });
            continue;
        }
        if (kind == QLatin1String("expecthint")) {
            // expecthint:Start with a shape - the hint line says this (a part of it).
            const QString part = action.mid(colon + 1).trimmed();
            delay += 400;
            scheduleAction(delay, viewport, [viewport, model, window, part] {
                whenCalculatedInOrder(viewport, model, [window, part] {
                    const QString hint = window->property("currentHint").toString();
                    if (!hint.contains(part)) {
                        qWarning().noquote()
                            << QStringLiteral("the hint line says \"%1\", expected %2")
                                   .arg(hint, part);
                        g_simulationFailure = 9;
                    }
                });
            });
            continue;
        }
        if (kind == QLatin1String("search") || kind == QLatin1String("runcommand")) {
            // search:bohren,menu.drillHole - the best match for the text is this command
            // (looked up through the real catalogue of the program).
            // runcommand:tool.rotate - does that command, as a click in the list would.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 400;
            scheduleAction(delay, viewport, [window, kind, spec] {
                QVariant found;
                const bool search = kind == QLatin1String("search");
                QMetaObject::invokeMethod(window, search ? "topCommand" : "runCommand",
                                          Q_RETURN_ARG(QVariant, found),
                                          Q_ARG(QVariant, QVariant(spec.value(0))));
                const bool ok = search ? found.toString() == spec.value(1) : true;
                if (!ok) {
                    qWarning().noquote()
                        << QStringLiteral("the search %1 found %2, expected %3")
                               .arg(spec.value(0), found.toString(), spec.value(1));
                    g_simulationFailure = 8;
                }
            });
            continue;
        }
        if (kind == QLatin1String("setpref") || kind == QLatin1String("expecttr")) {
            // setpref:language,de - a setting changed as the settings page does it (no restart).
            // expecttr:SettingsPage,Settings,Einstellungen - this text of the interface reads so
            // now (the language was switched while the program ran).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 500;
            scheduleAction(delay, viewport, [=] {
                bool ok = true;
                if (kind == QLatin1String("setpref")) {
                    ok = preferences->setProperty(spec.value(0).toUtf8(), spec.value(1));
                } else {
                    const QString found = QCoreApplication::translate(
                        spec.value(0).toUtf8().constData(), spec.value(1).toUtf8().constData());
                    ok = found == spec.value(2);
                    if (!ok) {
                        qWarning().noquote() << QStringLiteral("expected %1 to read %2; found %3")
                                                    .arg(spec.value(1), spec.value(2), found);
                    }
                }
                if (!ok) {
                    g_simulationFailure = 7;
                }
            });
            continue;
        }
        // --- files (AP-1.10): the whole path through the real program, for the tests ---------
        if (kind == QLatin1String("save") || kind == QLatin1String("open") ||
            kind == QLatin1String("autosave") || kind == QLatin1String("crash") ||
            kind == QLatin1String("rescue") || kind == QLatin1String("expectmodified") ||
            kind == QLatin1String("export")) {
            const QString argument = action.mid(colon + 1);
            delay += 600; // what came before (a shape put down) is calculated and shown
            scheduleAction(delay, viewport, [=] {
                bool ok = true;
                QString why;
                if (kind == QLatin1String("save")) { // save:/path/file.fission
                    ok = files->saveTo(QUrl::fromLocalFile(argument));
                    files->waitForSave();
                    ok = ok && !files->modified();
                } else if (kind == QLatin1String("open") &&
                           argument.endsWith(QLatin1String(".fissionpart"))) {
                    QFileOpenEvent event(argument); // what a double click on the file sends
                    QCoreApplication::sendEvent(QCoreApplication::instance(), &event);
                } else if (kind == QLatin1String("open")) { // open:/path/file.fission
                    const QMetaObject::Connection refused = QObject::connect(
                        files, &fission::ui::FileController::fileProblem, files,
                        [&why](const QString& code, const QString&) { why = code; });
                    ok = files->openPath(argument);
                    QObject::disconnect(refused);
                    if (!ok) {
                        why = whyNotOpened(argument, why);
                    }
                } else if (kind == QLatin1String("autosave")) {
                    ok = files->autosaveNow(); // what the timer does, at once
                } else if (kind == QLatin1String("crash")) {
                    ::kill(::getpid(), SIGKILL);              // no clean end: the same as kill -9
                } else if (kind == QLatin1String("rescue")) { // rescue:restore
                    QString id;
                    const QMetaObject::Connection offered =
                        QObject::connect(files, &fission::ui::FileController::rescuedWork, files,
                                         [&id](const QString& found) { id = found; });
                    files->checkRecovery();
                    QObject::disconnect(offered);
                    ok = !id.isEmpty() && files->restoreRescued(id);
                } else if (kind == QLatin1String("expectmodified")) { // expectmodified:1
                    ok = files->modified() == (argument.toInt() != 0);
                } else if (kind == QLatin1String(
                                       "export")) { // export:/path/file.3mf (or .stl, .obj, .step)
                    model->waitForCalculation();
                    QString code = QStringLiteral("none");
                    QEventLoop wait;
                    QObject::connect(exporter, &fission::ui::ExportController::finished, &wait,
                                     [&](const QString& result) {
                                         code = result;
                                         wait.quit();
                                     });
                    QTimer::singleShot(30000, &wait, &QEventLoop::quit);
                    exporter->start(argument.section(QLatin1Char('.'), -1),
                                    QStringLiteral("normal"), {}, QUrl::fromLocalFile(argument),
                                    {});
                    wait.exec();
                    ok = code.isEmpty();
                    why = code;
                }
                if (!ok) {
                    qWarning().noquote()
                        << QStringLiteral("the action %1 did not work (%2)")
                               .arg(action,
                                    why.isEmpty() ? QStringLiteral("no reason given") : why);
                    g_simulationFailure = 6;
                }
            });
            continue;
        }
        if (kind == QLatin1String("kitpictures")) {
            // kitpictures - waits until every tile of the open kit shows the person's model, and
            // writes down how long that took (fails when one is still missing after 150 s).
            delay += 100;
            checkAfter(delay, viewport, model, [kits] {
                fission::ui::KitPreviews& previews = kits->previews();
                const bool there = kits->isOpen() && previews.waitUntilIdle(150000);
                qInfo().noquote() << QStringLiteral(
                                         "kit pictures: %1, first after %2 ms, all after %3 ms, "
                                         "interface kept %4 ms at most, begun after %5 ms, "
                                         "worked %6 ms")
                                         .arg(previews.count())
                                         .arg(previews.firstMilliseconds(), 0, 'f', 0)
                                         .arg(previews.allMilliseconds(), 0, 'f', 0)
                                         .arg(previews.longestOnInterface(), 0, 'f', 1)
                                         .arg(previews.startedMilliseconds(), 0, 'f', 0)
                                         .arg(previews.workedMilliseconds(), 0, 'f', 0);
                if (!there || previews.count() == 0) {
                    qWarning() << "the pictures of the kit are not there";
                    g_simulationFailure = 9;
                }
            });
            delay += 300;
            continue;
        }
        if (kind == QLatin1String("expecttext")) {
            // expecttext:printCheckSummary,Ready - the text of the item with that object name
            // holds these words (it may take a moment to appear).
            const QString name = action.mid(colon + 1).section(QLatin1Char(','), 0, 0).trimmed();
            const QString words = action.mid(colon + 1).section(QLatin1Char(','), 1);
            delay += 600;
            checkAfter(delay, viewport, model, [viewport, window, name, words] {
                const auto shown = [window, name] {
                    const QQuickItem* item = seenItem(window->contentItem(), name);
                    return item != nullptr ? item->property("text").toString()
                                           : QStringLiteral("(no such item)");
                };
                waitUntil(
                    viewport, [shown, words] { return shown().contains(words); },
                    [shown, name, words](bool there) {
                        if (!there) {
                            qWarning().noquote()
                                << QStringLiteral("expected \"%1\" in %2; found \"%3\"")
                                       .arg(words, name, shown());
                            g_simulationFailure = 9;
                        }
                    },
                    10000);
            });
            continue;
        }
        if (kind == QLatin1String("expectheat")) {
            // expectheat:off - no heat map is on screen; expectheat:3,-10,10,#b3261e - this point
            // of the room (mm) is shown in this colour of the heat map (its tone: a face seen at a
            // slant is a little darker).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 900;
            checkAfter(delay, viewport, model, [viewport, spec] {
                if (spec.size() < 4) {
                    if (viewport->heatmapShown()) {
                        qWarning("expected no heat map");
                        g_simulationFailure = 14;
                    }
                    return;
                }
                const QPointF at = viewport->mapToScene(
                    viewport->project(spec[0].toDouble(), spec[1].toDouble(), spec[2].toDouble()));
                const QImage frame = viewport->window()->grabWindow();
                const double ratio = double(frame.width()) / viewport->window()->width();
                const QColor seen = frame.pixelColor((at * ratio).toPoint());
                const QColor wanted(spec[3]);
                const auto strongest = [](const QColor& c) {
                    return std::max({c.redF(), c.greenF(), c.blueF(), 0.01F});
                };
                const double shade = strongest(seen) / strongest(wanted);
                const auto off = [shade](double a, double b) {
                    return std::abs(a - shade * b) > 0.03;
                };
                if (!viewport->heatmapShown() || shade < 0.68 || shade > 1.03 ||
                    off(seen.redF(), wanted.redF()) || off(seen.greenF(), wanted.greenF()) ||
                    off(seen.blueF(), wanted.blueF())) {
                    qWarning().noquote() << QStringLiteral("expected the heat colour %1; found %2")
                                                .arg(wanted.name(), seen.name());
                    g_simulationFailure = 14;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectversions")) {
            // expectversions:2 - so many earlier versions are in the file of the project
            const int wanted = action.mid(colon + 1).toInt();
            delay += 600;
            scheduleAction(delay, viewport, [files, wanted] {
                files->refreshVersions();
                files->waitForSave();
                if (files->versions().size() != wanted) {
                    qWarning().noquote() << QStringLiteral("expected %1 versions; found %2")
                                                .arg(wanted)
                                                .arg(files->versions().size());
                    g_simulationFailure = 6;
                }
            });
            continue;
        }
        if (kind == QLatin1String("light")) {
            // light:10,0,2,0.85,0.03 - where this point of the room (mm) is shown, so much of the
            // light comes through, up to 0.03 (AP-4.6c: green of the picture, without the warm tone
            // and the gamma of the screen); light:10,0,2,off - no light comes through there.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 900;
            checkAfter(delay, viewport, model, [viewport, spec] {
                const QPointF at = viewport->mapToScene(viewport->project(
                    spec.value(0).toDouble(), spec.value(1).toDouble(), spec.value(2).toDouble()));
                const QImage frame = viewport->window()->grabWindow();
                const double ratio = double(frame.width()) / viewport->window()->width();
                const QColor seen = frame.pixelColor((at * ratio).toPoint());
                const double light = std::pow(seen.greenF(), 2.2) / 0.94;
                // Light through is warm: more red than blue. Matte bodies are neutral.
                const bool warm = seen.red() > seen.blue() + 3;
                qInfo().noquote() << QStringLiteral("light at %1,%2: %3 (%4)")
                                         .arg(spec.value(0), spec.value(1))
                                         .arg(light)
                                         .arg(seen.name());
                const bool good = spec.value(3) == QLatin1String("off")
                                      ? !warm
                                      : warm && std::abs(light - spec.value(3).toDouble()) <=
                                                    spec.value(4).toDouble();
                if (!good) {
                    qWarning().noquote() << QStringLiteral("expected light %1").arg(spec.value(3));
                    g_simulationFailure = 12;
                }
            });
            continue;
        }
        if (kind == QLatin1String("samevolume")) {
            // samevolume:0,2,0.5 - these two free-form bodies (numbers of the list) are closed and
            // have the same volume, up to so many mm³; samevolume:0,=8000,0.5 - body 0 has 8000
            // mm³.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 600;
            checkAfter(delay, viewport, model, [model, spec] {
                const auto volumeOf = [model](const QString& which) {
                    if (which.startsWith(QLatin1Char('='))) {
                        return which.mid(1).toDouble();
                    }
                    const auto report = model->freeBodyReport(model->bodyIdAt(which.toInt()));
                    return report && report->manifold ? report->volume : -1.0;
                };
                const double a = volumeOf(spec.value(0));
                const double b = volumeOf(spec.value(1));
                qInfo().noquote() << QStringLiteral("volumes %1 and %2 mm³").arg(a).arg(b);
                if (a <= 0.0 || b <= 0.0 || std::abs(a - b) > spec.value(2).toDouble()) {
                    qWarning().noquote() << QStringLiteral("the volumes are not the same");
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("import")) {
            // import:/path/file.stl - what choosing that file in the import dialog does; the next
            // action waits for the answer. import:/path/file.stl,meshOpen - it must be this code.
            const QStringList spec = action.mid(colon + 1).trimmed().split(QLatin1Char(','));
            delay += 600;
            scheduleAction(delay, viewport, [importer, spec] {
                QString code = QStringLiteral("none");
                QEventLoop wait;
                const QMetaObject::Connection answered =
                    QObject::connect(importer, &fission::ui::ImportController::finished, &wait,
                                     [&](const QString& result) {
                                         code = result;
                                         wait.quit();
                                     });
                QTimer::singleShot(30000, &wait, &QEventLoop::quit);
                if (importer->importFrom(QUrl::fromLocalFile(spec.value(0)))) {
                    if (importer->importing()) {
                        wait.exec();
                    } else {
                        code.clear(); // a picture or a drawing: its card is open now
                    }
                }
                QObject::disconnect(answered);
                if (code != spec.value(1)) {
                    qWarning().noquote() << QStringLiteral("importing %1 gave the code \"%2\"")
                                                .arg(spec.value(0), code);
                    g_simulationFailure = 6;
                }
            });
            continue;
        }
        if (kind == QLatin1String("measure")) {
            // measure:Breite,30 - the named measure gets this value; made when it is not there
            const QString name = action.mid(colon + 1).section(QLatin1Char(','), 0, 0);
            const QString value = action.mid(colon + 1).section(QLatin1Char(','), 1);
            delay += 350;
            scheduleAction(delay, viewport, [model, name, value] {
                if (!model->setMeasureExpression(name, value) &&
                    !model->addMeasure(name, value, QStringLiteral("length")).isEmpty()) {
                    qWarning().noquote() << QStringLiteral("no measure %1").arg(name);
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("bodycolor") || kind == QLatin1String("facecolor") ||
            kind == QLatin1String("filament")) {
            // bodycolor:0,#d93f36 - the body (from 0) gets this colour
            // facecolor:0,3,#d93f36 - the face with this number of the body (from 0)
            // filament:3,silk,Rot Silk - material and, if given, name of a palette entry (from 0)
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            scheduleAction(delay, viewport, [model, kind, spec, action] {
                model->waitForCalculation();
                const int index = spec.value(0).toInt();
                bool ok = false;
                if (kind == QLatin1String("bodycolor")) {
                    ok = model->setBodiesColor({index}, spec.value(1));
                } else if (kind == QLatin1String("facecolor")) {
                    ok = model->setFaceColor(model->bodyIdAt(index), spec.value(1).toInt(),
                                             spec.value(2));
                } else {
                    ok = model->setFilamentMaterial(index, spec.value(1));
                    if (spec.size() > 2) {
                        ok = model->setFilamentName(index, spec.value(2));
                    }
                }
                if (!ok) {
                    qWarning().noquote()
                        << QStringLiteral("the action %1 did not work").arg(action);
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("share")) {
            // share:/path/a.png,2,transparent - a picture (2 or 4 times the view; "transparent" or
            // "neutral"); share:/path/a.png,w1920,transparent - with this width in pixels;
            // share:/path/a.gif - the turntable; share:/path/a.gif,cancel - cancelled while it is
            // being drawn
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 600;
            scheduleAction(delay, viewport, [model, share, spec, action] {
                model->waitForCalculation();
                QString code = QStringLiteral("none");
                QEventLoop wait;
                QObject::connect(share, &fission::ui::ShareController::finished, &wait,
                                 [&](const QString& result) {
                                     code = result;
                                     wait.quit();
                                 });
                const bool cancelled = spec.value(1) == QLatin1String("cancel");
                if (cancelled) {
                    QObject::connect(share, &fission::ui::ShareController::progressChanged, &wait,
                                     [&] {
                                         if (share->progress() > 0.1) {
                                             share->cancel();
                                         }
                                     });
                }
                QTimer::singleShot(120000, &wait, &QEventLoop::quit);
                const QUrl file = QUrl::fromLocalFile(spec.value(0));
                const bool started =
                    spec.value(0).endsWith(QLatin1String(".gif")) ? share->saveTurntable(file)
                    : spec.value(1).startsWith(QLatin1Char('w'))
                        ? share->savePictureOfWidth(file, spec.value(1).mid(1).toInt(),
                                                    spec.value(2) == QLatin1String("transparent"))
                        : share->savePicture(file, spec.value(1).toInt(),
                                             spec.value(2) == QLatin1String("transparent"));
                if (started) {
                    ++g_waitingSteps; // later steps and the end wait for the file
                    wait.exec();
                    --g_waitingSteps;
                }
                if (code != (cancelled ? QStringLiteral("cancelled") : QString())) {
                    qWarning().noquote()
                        << QStringLiteral("the action %1 did not work (%2)").arg(action, code);
                    g_simulationFailure = 6;
                }
            });
            continue;
        }
        if (kind == QLatin1String("expectvariants")) {
            // expectvariants:Klein=30,*Groß=80 - the variants of the project, * the active one,
            // each with the formula of its first measure; "!" after it: it has a mistake
            const QString wanted = action.mid(colon + 1);
            delay += 350;
            checkAfter(delay, viewport, model, [model, wanted] {
                QStringList found;
                for (const QVariant& entry : model->variants()) {
                    const QVariantMap variant = entry.toMap();
                    const auto measures = model->document().measureDefinitions(
                        static_cast<std::size_t>(variant["index"].toInt()));
                    found << (variant["active"].toBool() ? QStringLiteral("*") : QString()) +
                                 variant["name"].toString() + QLatin1Char('=') +
                                 (measures.empty()
                                      ? QString()
                                      : QString::fromStdString(measures.front().expression)) +
                                 (variant["problems"].toList().isEmpty() ? QString()
                                                                         : QStringLiteral("!"));
                }
                if (found.join(QLatin1Char(',')) != wanted) {
                    qWarning().noquote() << QStringLiteral("expected the variants %1; found %2")
                                                .arg(wanted, found.join(QLatin1Char(',')));
                    g_simulationFailure = 5;
                }
            });
            continue;
        }
        if (kind == QLatin1String("typetext")) {
            // typetext:Groß - these words typed on the keyboard into the field that has it, and
            // Enter; without the field the check after it fails
            const QString words = action.mid(colon + 1);
            delay += 350;
            scheduleAction(delay, viewport, [window, words] {
                for (const QChar& letter : words) {
                    QKeyEvent press(QEvent::KeyPress, Qt::Key_unknown, Qt::NoModifier,
                                    QString(letter));
                    QCoreApplication::sendEvent(window, &press);
                }
                QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
                QCoreApplication::sendEvent(window, &enter);
            });
            continue;
        }
        if (kind == QLatin1String("key")) { // key:Right - a key pressed and let go
            const QKeySequence sequence = QKeySequence::fromString(action.mid(colon + 1).trimmed());
            delay += 350;
            if (!sequence.isEmpty()) {
                const QKeyCombination key = sequence[0];
                // Shortcuts only answer in the window that is active; right after the start it
                // may not be yet, so it is asked to be, and given a moment. A window that is
                // active is left alone: asking again would move the focus out of a field.
                const auto send = [window, key] {
                    // Seen in the log of a window test: where the key goes.
                    const QQuickItem* focus = window->activeFocusItem();
                    qInfo().noquote()
                        << QStringLiteral("key %1: window active %2, focus window %3, "
                                          "focus item %4")
                               .arg(QKeySequence(key).toString())
                               .arg(window->isActive())
                               .arg(QGuiApplication::focusWindow() == window)
                               .arg(focus != nullptr
                                        ? QString::fromLatin1(focus->metaObject()->className())
                                        : QStringLiteral("none"));
                    // A real keyboard gives a digit or a sign its text; a text field inserts that
                    // text (a shortcut only looks at the key). Without it a field that got the
                    // keyboard from the first digit would lose every later one.
                    const int code = key.key();
                    const bool typed =
                        key.keyboardModifiers() == Qt::NoModifier &&
                        ((code >= Qt::Key_0 && code <= Qt::Key_9) || code == Qt::Key_Comma ||
                         code == Qt::Key_Period || code == Qt::Key_Minus);
                    const QString text = typed ? QString(QChar(code)) : QString();
                    QKeyEvent press(QEvent::KeyPress, code, key.keyboardModifiers(), text);
                    QCoreApplication::sendEvent(window, &press);
                    QKeyEvent release(QEvent::KeyRelease, code, key.keyboardModifiers(), text);
                    QCoreApplication::sendEvent(window, &release);
                };
                scheduleAction(delay, viewport, [window, viewport, send] {
                    // An active window gets the key at once: a further zero timer would queue it
                    // behind a check that is already due when the program was busy, and the
                    // check would look before the key was pressed.
                    if (window->isActive()) {
                        send();
                        return;
                    }
                    window->requestActivate();
                    ++g_waitingSteps; // the steps after it wait for the key
                    QTimer::singleShot(150, viewport, [send] {
                        send();
                        --g_waitingSteps;
                        drainActions();
                    });
                });
            }
            continue;
        }
        if (kind == QLatin1String("focus")) { // focus:width - the cursor goes into that field
            const QString field = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [window, field] {
                // Fields made by a Repeater are children of the picture, not of the object tree.
                const QString name = QStringLiteral("field_") + field;
                const auto find = [&name](auto&& self, QQuickItem* parent) -> QQuickItem* {
                    for (QQuickItem* child : parent->childItems()) {
                        if (child->objectName() == name) {
                            return child;
                        }
                        if (QQuickItem* found = self(self, child)) {
                            return found;
                        }
                    }
                    return nullptr;
                };
                QQuickItem* item = find(find, window->contentItem());
                if (item == nullptr) {
                    qWarning().noquote() << QStringLiteral("no field %1 to focus").arg(field);
                    g_simulationFailure = 4;
                    return;
                }
                QMetaObject::invokeMethod(item, "takeFocus");
            });
            continue;
        }
        if (kind == QLatin1String("near")) {
            // near:x,12 - the chosen step has exactly this value (to a thousandth of a mm).
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            checkAfter(delay, viewport, model, [model, gizmo, rotate, scale, spec] {
                double value = std::numeric_limits<double>::quiet_NaN();
                for (const QVariant& entry : model->stepValues()) {
                    if (entry.toMap()["name"].toString() == spec.value(0)) {
                        value = entry.toMap()["value"].toDouble();
                    }
                }
                if (!(std::abs(value - spec.value(1).toDouble()) < 1e-3) || gizmo->editing() ||
                    rotate->editing() || scale->editing()) {
                    qWarning().noquote()
                        << QStringLiteral("expected %1 = %2 and nothing being moved; found %3 "
                                          "(moving: %4)")
                               .arg(spec.value(0), spec.value(1))
                               .arg(value)
                               .arg(gizmo->editing());
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("least")) {
            // least:rotX,15 - the chosen step has at least this much of the value (by size, so a
            // turn the other way counts too), and nothing is being moved or turned.
            const QStringList spec = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            checkAfter(delay, viewport, model, [model, gizmo, rotate, scale, spec] {
                double value = 0.0;
                for (const QVariant& entry : model->stepValues()) {
                    if (entry.toMap()["name"].toString() == spec.value(0)) {
                        value = entry.toMap()["value"].toDouble();
                    }
                }
                if (std::abs(value) < spec.value(1).toDouble() || gizmo->editing() ||
                    rotate->editing() || scale->editing()) {
                    qWarning().noquote()
                        << QStringLiteral("expected |%1| >= %2 and nothing being moved; found %3 "
                                          "(step %4, values: %5)")
                               .arg(spec.value(0), spec.value(1))
                               .arg(value)
                               .arg(model->currentStep())
                               .arg(stepValueList(model));
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("value")) {
            // value:height,1.5 - a number or formula for a value of the chosen step, as if it had
            // been typed into the field of the panel.
            const QStringList pair = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            scheduleAction(delay, viewport, [model, pair] {
                if (pair.size() != 2 ||
                    !model->setStepValue(model->currentStep(), pair[0], pair[1])) {
                    qWarning().noquote()
                        << QStringLiteral("value %1 not accepted").arg(pair.join(QLatin1Char('=')));
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("color")) {
            // color:#e53935 - the body of the chosen step gets this colour.
            const QString color = action.mid(colon + 1).trimmed();
            delay += 350;
            scheduleAction(delay, viewport, [model, color] {
                const int body = model->bodyIndexOf(model->bodyOfStep(model->currentStep()));
                if (!model->setBodiesColor({body}, color)) {
                    qWarning().noquote() << QStringLiteral("colour %1 not accepted").arg(color);
                    g_simulationFailure = 4;
                }
            });
            continue;
        }
        if (kind == QLatin1String("set")) {
            // set:style,boldItalic - a word of the chosen step; set:pointSpacing,1 - a value of it
            const QStringList pair = action.mid(colon + 1).split(QLatin1Char(','));
            delay += 350;
            if (pair.size() == 2 && model != nullptr) {
                scheduleAction(delay, viewport, [model, pair] {
                    const QVariantList values = model->stepValues();
                    const bool number =
                        std::any_of(values.begin(), values.end(), [&pair](const QVariant& entry) {
                            return entry.toMap()["name"].toString() == pair[0];
                        });
                    if (number) {
                        model->setStepValue(model->currentStep(), pair[0], pair[1]);
                    } else {
                        model->setStepText(model->currentStep(), pair[0], pair[1]);
                    }
                });
            }
            continue;
        }
        QStringList parts = action.mid(colon + 1).split(QLatin1Char(','));
        if (kind == QLatin1String("type")) { // type:50,tab,20,enter - what the keys would do
            delay += 350;
            scheduleAction(delay, viewport, [window, gizmo, rotate, scale, sketch, parts] {
                // While a body is moved, the digits are for the distance, while it is turned
                // for the angle; else for the sizes. In a sketch they are for the element being
                // drawn.
                const QString layerName = sketch->drawing()   ? QStringLiteral("sketchLayer")
                                          : gizmo->editing()  ? QStringLiteral("gizmoLayer")
                                          : rotate->editing() ? QStringLiteral("rotateLayer")
                                          : scale->editing()  ? QStringLiteral("scaleLayer")
                                                              : QStringLiteral("handleLayer");
                if (QObject* layer = window->findChild<QObject*>(layerName)) {
                    QMetaObject::invokeMethod(
                        layer, "simulate", Q_ARG(QVariant, QVariant(QVariant::fromValue(parts))));
                }
            });
            continue;
        }
        if (kind.startsWith(QLatin1String("drop")) || kind.startsWith(QLatin1String("put"))) {
            shape = parts.takeFirst().trimmed();
        }
        for (const QString& number : parts) {
            numbers.push_back(number.toDouble());
        }
        delay += 350;
        scheduleAction(delay, viewport, [viewport, model, placement, kind, shape, numbers] {
            // Not before the pulls before it are over and their result is in (a slow machine
            // starts a pull late).
            whenCalculatedInOrder(viewport, model, [viewport, placement, kind, shape, numbers] {
                using fission::ui::Viewport3D;
                // The same calls the gallery makes when a tile is dragged or clicked.
                if (kind == QLatin1String("drop") || kind == QLatin1String("drophole")) {
                    // A third number other than 0 holds the Alt key: the shape stays upright.
                    const bool upright = numbers.size() >= 3 && numbers[2] != 0.0;
                    if (numbers.size() >= 2 &&
                        placement->begin(shape, kind == QLatin1String("drophole"), numbers[0],
                                         numbers[1], upright)) {
                        // The size of the shape is known a moment after it appeared; from then
                        // on it catches on other bodies, so the pointer moves once more before
                        // it lets go (as a hand would).
                        QTimer::singleShot(250, viewport, [placement, numbers, upright] {
                            placement->moveTo(numbers[0], numbers[1], upright);
                            placement->finish();
                        });
                    }
                    return;
                }
                if (kind == QLatin1String("put") || kind == QLatin1String("puthole")) {
                    placement->add(shape, kind == QLatin1String("puthole"));
                    return;
                }
                // clickmm:-10,0,20 / shiftclickmm:... - a click at the place of the view where
                // that point of the room (mm) is shown.
                if ((kind == QLatin1String("clickmm") || kind == QLatin1String("shiftclickmm")) &&
                    numbers.size() >= 3) {
                    viewport->requestPick(Viewport3D::PickIntent::click,
                                          viewport->project(numbers[0], numbers[1], numbers[2]),
                                          kind.startsWith(QLatin1String("shift")));
                    waitForAnswer(viewport);
                    return;
                }
                // hovermm:-10,0,20 - the pointer rests where that point of the room (mm) is shown.
                if (kind == QLatin1String("hovermm") && numbers.size() >= 3) {
                    const QPointF at = viewport->project(numbers[0], numbers[1], numbers[2]);
                    viewport->hoverAt(at.x(), at.y());
                    return;
                }
                if (numbers.size() >= 2) {
                    const QPointF at(numbers[0], numbers[1]);
                    if (kind == QLatin1String("hover")) {
                        viewport->hoverAt(at.x(), at.y());
                    } else if (kind == QLatin1String("click")) {
                        viewport->requestPick(Viewport3D::PickIntent::click, at, false);
                        waitForAnswer(viewport);
                    } else if (kind == QLatin1String("shiftclick")) {
                        viewport->requestPick(Viewport3D::PickIntent::click, at, true);
                        waitForAnswer(viewport);
                    } else if (kind == QLatin1String("doubleclick")) {
                        viewport->requestPick(Viewport3D::PickIntent::doubleClick, at, false);
                        waitForAnswer(viewport);
                    } else if (kind == QLatin1String("frame") && numbers.size() >= 4) {
                        viewport->requestRegionPick(
                            QRectF(at, QPointF(numbers[2], numbers[3])).normalized(), false);
                        waitForAnswer(viewport);
                    }
                }
            });
        });
    }
    // In the same queue: the end must not come before steps that are held back.
    scheduleAction(delay + 500, viewport, std::move(done));
}
