// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include <QBuffer>
#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QCoreApplication>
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
#include <QScreen>
#include <QStandardPaths>
#include <QString>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdio>
#include <functional>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <unistd.h>
#include <utility>
#include <vector>

#include "fission/core/version.h"
#include "fission/geo/mesh/manifold_kernel.h"
#include "fission/geo/occt/kernel.h"
#include "fission/geo/occt/layer.h"
#include "fission/geo/sketch/planegcs_solver.h"
#include "fission/render/benchmark_scene.h"
#include "fission/render/scene.h"
#include "fission/services/autosave.h"
#include "fission/services/browser_files.h"
#include "fission/services/log.h"
#include "fission/services/platform.h"
#include "fission/services/printer_profiles.h"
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
#include "fission/ui/measure_controller.h"
#include "fission/ui/mission_controller.h"
#include "fission/ui/numbers.h"
#include "fission/ui/orientation_controller.h"
#include "fission/ui/own_parts_controller.h"
#include "fission/ui/part_controller.h"
#include "fission/ui/placement_controller.h"
#include "fission/ui/platform_info.h"
#include "fission/ui/preferences.h"
#include "fission/ui/print_check_controller.h"
#include "fission/ui/rotate_controller.h"
#include "fission/ui/scale_controller.h"
#include "fission/ui/section_controller.h"
#include "fission/ui/selection_controller.h"
#include "fission/ui/shape_previews.h"
#include "fission/ui/share_controller.h"
#include "fission/ui/sketch_controller.h"
#include "fission/ui/slicer_controller.h"
#include "fission/ui/snap_session.h"
#include "fission/ui/start_controller.h"
#include "fission/ui/theme.h"
#include "fission/ui/viewport_3d.h"

#include "simulate.h"
#include <QtQml/qqml.h>
#include <spdlog/spdlog.h>

namespace {

QString toQString(std::string_view text) {
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

// "0.1.0 (OpenCASCADE 8.0.1)": handy in bug reports. Asking for the kernel version calls into
// the library, so a broken library setup shows up right at startup.
QString versionText() {
    return QStringLiteral("%1 (OpenCASCADE %2)")
        .arg(toQString(fission::core::versionString()),
             QString::fromStdString(fission::geo::occt::kernelVersion()));
}

struct CommandLine {
    QString smokeTestPath; // --smoke-test: save a picture of the window and quit
    bool measureStartup = false;
    QString theme;    // dark | light | system (empty: dark)
    QString language; // de | en | system (empty: system)
    bool focus = false;
    bool about = false;
    int openMenu = -1;
    bool reduceMotion = false;
    bool showHistory = false;
    bool showShapes = false;
    QString camera;
    QString rightTab;
    bool softShadows = true;
    int benchmarkTriangles = 0;
    QString simulate;
    QSize size;
    QString file; // a .fission file to open (double click, "fission359 model.fission")
};

// Reads the command line with a plain QCoreApplication: it needs no display, so --help and
// --version also work in a terminal without a window system.
CommandLine parseCommandLine(int& argc, char** argv) {
    const QCoreApplication core(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("Fission359"));
    QCoreApplication::setApplicationVersion(versionText());

    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addVersionOption();
    // Developer options: used by scripts/test and for screenshots.
    const QCommandLineOption smokeTest(
        QStringLiteral("smoke-test"),
        QStringLiteral("Save a screenshot of the first frame and exit."),
        QStringLiteral("file.png"));
    const QCommandLineOption measureStartup(
        QStringLiteral("measure-startup"),
        QStringLiteral("Print the time from process start to the first drawn frame and exit."));
    const QCommandLineOption theme(QStringLiteral("theme"),
                                   QStringLiteral("Design: dark (default), light or system."),
                                   QStringLiteral("name"));
    const QCommandLineOption language(QStringLiteral("language"),
                                      QStringLiteral("Language: de, en or system (default)."),
                                      QStringLiteral("code"));
    const QCommandLineOption focus(QStringLiteral("focus"),
                                   QStringLiteral("Start in focus mode (side bars hidden)."));
    const QCommandLineOption about(QStringLiteral("show-about"),
                                   QStringLiteral("Open the About window at start."));
    const QCommandLineOption openMenu(
        QStringLiteral("open-menu"),
        QStringLiteral("Open the menu with this number (0 = first) at start."),
        QStringLiteral("n"));
    const QCommandLineOption showHistory(
        QStringLiteral("show-history"),
        QStringLiteral("Make a few changes, undo one and open the list of recent actions."));
    const QCommandLineOption showShapes(QStringLiteral("show-shapes"),
                                        QStringLiteral("Open the shape gallery at start."));
    const QCommandLineOption camera(
        QStringLiteral("camera"),
        QStringLiteral("Start with the camera at yaw,pitch,distance (degrees, degrees, mm)."),
        QStringLiteral("yaw,pitch,distance"));
    const QCommandLineOption benchmark(
        QStringLiteral("benchmark"),
        QStringLiteral("Measure the frame time with a scene of this many triangles while the "
                       "camera turns, print the result and exit."),
        QStringLiteral("triangles"));
    const QCommandLineOption rightTab(
        QStringLiteral("right-tab"),
        QStringLiteral("Start with this tab on the right: object or printer."),
        QStringLiteral("name"));
    const QCommandLineOption noSoftShadows(QStringLiteral("no-soft-shadows"),
                                           QStringLiteral("Start with the soft shadows off."));
    const QCommandLineOption reduceMotion(QStringLiteral("reduce-motion"),
                                          QStringLiteral("Switch animations off."));
    const QCommandLineOption simulate(
        QStringLiteral("simulate"),
        QStringLiteral(
            "Play pointer actions after the first frame, before the screenshot: "
            "hover:x,y  click:x,y  shiftclick:x,y  doubleclick:x,y  frame:x1,y1,x2,y2 "
            "(window pixels of the 3D view), drop:shape,x,y  drophole:shape,x,y "
            "(drag a shape of the gallery there and let go; a third value other than 0 holds Alt: "
            "upright instead of lying on a wall), put:shape  puthole:shape "
            "(click its tile), type:50,tab,20,enter (type sizes), set:style,bold (a word "
            "or a value of the chosen step), grab:width,40,0,8 (press a handle, pull it by view "
            "pixels "
            "in small moves, let go), point:cornerRadius (put the pointer on that handle and leave "
            "it there), recipe:box,cylinder,combine (fail unless the recipe has exactly these "
            "steps), import:/path/file.stl,code (bring in a file as if chosen in the import "
            "dialog; "
            "`code`: why it is refused), "
            "expect:width,40 (fail unless the chosen step has at least "
            "that value, no drag is left and its handles are still shown), near:x,12 (fail "
            "unless the chosen step has exactly that value), tool:size (choose a tool of the "
            "palette), flyout:combine (open that group of the palette), expectflyout:shapes (fail "
            "unless "
            "that group is open; expectflyout: for none), expectsketch:active (fail unless the "
            "sketch mode is idle, picking or active; menu:sketch starts it, menu:sketchdone ends "
            "it, menu:sketch.open.2 opens the sketch of step 2 again), expectsketchplane:face "
            "(fail "
            "unless the last sketch lies on a face of a body; expectsketchplane:ground), "
            "sketchmove:600,400 / sketchclick:600,400 / sketchdouble:600,400 (the pointer, a click "
            "or a double click in the sketch mode, for the drawing tools; "
            "sketchdrag:600,300,700,200 "
            "pulls with the button down from the first point to the second, [,hold] keeps it down "
            "(the arc from the end of a line; with the tool trim a stroke over pieces); "
            "sketchmovemm:40,25 / sketchclickmm:40,25 / sketchdragmm:0,0,40,25 are the same at "
            "places of the ground plane given in millimetres; "
            "menu:sketchtool.line, "
            "sketchtool.rectangle, sketchtool.circle, sketchtool.arc, sketchtool.slot, "
            "sketchtool.polygon, sketchtool.spline, sketchtool.trim, sketchtool.extend, "
            "sketchtool.offset, sketchtool.fillet, sketchtool.chamfer, "
            "sketchtool.point and sketchtool.helper "
            "choose "
            "a tool; type:40,tab,25,enter types the numbers of the element being drawn), "
            "sketchpick:F1/box/right (choose the face of that name for a new sketch), "
            "sketchpickplane:2 (choose the helper plane at that place of the recipe, from 1), "
            "recipestep:0 (choose that step of the recipe), "
            "sketchtake:F1/box/top (the tool takeover takes over the face or edge of that name), "
            "expectsketchlinked:4 (that many sketch elements follow an edge), "
            "expectsketchfollow:30,20 (the box round them is that large, mm, once the calculation "
            "is done), "
            "expectsketchtool:line (the drawing tool in use; empty for none), "
            "expectsketchtyping:yes (the number fields of the element being drawn are open; no), "
            "expectsketchelements:line=4,circle=1 (the elements of the sketches in the "
            "recipe, by kind), expectsketchsize:40,25 (the box round them is that large, mm), "
            "filtermenu (open the "
            "choice menu of the 3D view), snap:off (snapping off as "
            "with Shift held; snap:on), grid:0.1 (the step of "
            "snapping in mm, 0 = automatic), "
            "clickmm:-10,0,20 (click where that point of the room is shown; shiftclickmm: with "
            "Shift held), "
            "distance:left,5 (type 5 into the distance measure on that side of the chosen "
            "body: left, right, front or back), selectall (choose every body), step:2 (choose the "
            "body of that step, from 0), align:x,min "
            "(click the point that lines the chosen bodies up along x, y or z: min, centre or "
            "max), menu:dropToBed (choose that entry of the menus), "
            "gizmo:x,40,0,8 (press "
            "a part of the gizmo: x, y, z, xy, xz, yz or free, "
            "pull it by view pixels, let go; with a fifth value hold the button stays down), "
            "ring:z,60,8 (press the ring z, x or y of the tool Rotate where it is easiest to take "
            "and go 60 degrees round it in 8 small moves, let go; a fourth value hold keeps the "
            "button down), "
            "corner:1,40,-20,8 (press the corner 0 to 3 of the tool Size - front left, front "
            "right, back right, back left - pull it by view pixels, let go; a fifth value hold "
            "keeps the button down), "
            "drag:x,y,40,0,8 (press at a point of the 3D view, "
            "pull, let go), focus:width (the cursor into that field), key:Right (press a key), "
            "gallery:snowflake (open that example of the start page), expectfocus:startTile_box "
            "(the keyboard focus is on that item), "
            "expectextent:maxy,45 (so far do the bodies in the view reach, in mm), "
            "markcamera (store the camera distance), expectcamera:closer / expectcamera:farther "
            "(fail unless the camera came closer to / farther from its target since markcamera), "
            "separated by semicolons."),
        QStringLiteral("actions"));
    const QCommandLineOption size(QStringLiteral("size"),
                                  QStringLiteral("Window size, for example 1280x800."),
                                  QStringLiteral("WxH"));
    parser.addPositionalArgument(QStringLiteral("file"), QStringLiteral("A .fission file to open."),
                                 QStringLiteral("[file.fission]"));
    parser.addOptions({smokeTest, measureStartup, theme, language, focus, about, openMenu,
                       showHistory, showShapes, camera, rightTab, benchmark, noSoftShadows,
                       reduceMotion, simulate, size});
    parser.process(core); // prints help or version and exits when asked

    CommandLine result;
    if (!parser.positionalArguments().isEmpty()) {
        result.file = parser.positionalArguments().constFirst();
    }
    result.smokeTestPath = parser.value(smokeTest);
    result.measureStartup = parser.isSet(measureStartup);
    result.theme = parser.value(theme);
    result.language = parser.value(language);
    result.focus = parser.isSet(focus);
    result.about = parser.isSet(about);
    result.reduceMotion = parser.isSet(reduceMotion);
    result.showHistory = parser.isSet(showHistory);
    result.showShapes = parser.isSet(showShapes);
    result.camera = parser.value(camera);
    result.rightTab = parser.value(rightTab);
    result.benchmarkTriangles = parser.value(benchmark).toInt();
    result.simulate = parser.value(simulate);
    result.softShadows = !parser.isSet(noSoftShadows);
    result.openMenu = parser.isSet(openMenu) ? parser.value(openMenu).toInt() : -1;
    const QStringList parts = parser.value(size).split(QLatin1Char('x'));
    if (parts.size() == 2 && parts[0].toInt() > 0 && parts[1].toInt() > 0) {
        result.size = QSize(parts[0].toInt(), parts[1].toInt());
    }
    return result;
}

// Part of --benchmark: how long the 3D view needs to say what is under the pointer (AP-1.4,
// "hover feedback under 16 ms"). The pointer moves over the scene; every answer starts the next
// question after 8 ms, about as often as a mouse reports. The time runs from the question until
// the answer is in the interface thread.
void measurePicks(fission::ui::Viewport3D* viewport) {
    constexpr int kSamples = 150;
    struct State {
        std::vector<double> milliseconds;
        std::vector<double> work; ///< the graphics card's part of it
        std::chrono::steady_clock::time_point asked;
        int hits = 0;
    };
    auto state = std::make_shared<State>();
    auto ask = [viewport, state] {
        const int n = static_cast<int>(state->milliseconds.size());
        state->asked = std::chrono::steady_clock::now();
        const double cx = 0.5 * viewport->width();
        const double cy = 0.5 * viewport->height();
        viewport->hoverAt(cx - 200.0 + (n * 37) % 400, cy - 150.0 + (n * 53) % 300);
    };
    QObject::connect(viewport, &fission::ui::Viewport3D::pickTimed, viewport,
                     [state](double ms) { state->work.push_back(ms); });
    QObject::connect(
        viewport, &fission::ui::Viewport3D::picked, viewport,
        [viewport, state, ask](int, bool, const QString& body, int, int) {
            state->milliseconds.push_back(std::chrono::duration<double, std::milli>(
                                              std::chrono::steady_clock::now() - state->asked)
                                              .count());
            state->hits += body.isEmpty() ? 0 : 1;
            if (static_cast<int>(state->milliseconds.size()) < kSamples) {
                QTimer::singleShot(8, viewport, ask);
                return;
            }
            std::vector<double> sorted = state->milliseconds;
            std::sort(sorted.begin(), sorted.end());
            double sum = 0.0;
            for (const double v : sorted) {
                sum += v;
            }
            double workSum = 0.0;
            double workMax = 0.0;
            for (const double v : state->work) {
                workSum += v;
                workMax = std::max(workMax, v);
            }
            const double workAvg = state->work.empty() ? 0.0 : workSum / state->work.size();
            std::printf("pick samples=%d hits=%d answer_ms_avg=%.2f answer_ms_p95=%.2f "
                        "answer_ms_max=%.2f card_ms_avg=%.2f card_ms_max=%.2f\n",
                        kSamples, state->hits, sum / kSamples,
                        sorted[static_cast<std::size_t>(0.95 * (kSamples - 1))], sorted.back(),
                        workAvg, workMax);
            std::fflush(stdout);
            QCoreApplication::quit();
        });
    ask();
}

// Developer option --benchmark: a scene of the wanted size, the camera turns by itself, and the
// time per frame is printed (AP-1.3: the viewport must hold 60 frames per second at 2 million
// triangles). The graphics card's own time is the number that counts: the screen refresh
// limits how fast frames are shown, not how fast they could be made.
void runBenchmark(QQuickWindow* window, fission::ui::Viewport3D* viewport,
                  const QMetaObject::Connection& sceneConnection, std::size_t triangles) {
    constexpr int kWarmUpFrames = 60;
    constexpr int kMeasuredFrames = 300; // frame swaps; every one asks for the next frame
    struct State {
        int frames = 0;
        bool orbiting = true;
        std::chrono::steady_clock::time_point started;
    };
    auto state = std::make_shared<State>();
    QObject::connect(
        viewport, &fission::ui::Viewport3D::firstFrameShown, viewport,
        [window, viewport, sceneConnection, triangles, state] {
            QObject::disconnect(sceneConnection); // the document's scene is not wanted now
            viewport->setProperty("animated", false);
            viewport->setScene(fission::render::makeBenchmarkScene(triangles));
            viewport->frameAll();
            viewport->orbitBy(0.0, 0.0);
            QObject::connect(window, &QQuickWindow::frameSwapped, viewport, [viewport, state] {
                ++state->frames;
                if (state->frames == kWarmUpFrames) {
                    viewport->startFrameStatistics();
                    state->started = std::chrono::steady_clock::now();
                } else if (state->frames == kWarmUpFrames + kMeasuredFrames) {
                    const double wall = std::chrono::duration<double, std::milli>(
                                            std::chrono::steady_clock::now() - state->started)
                                            .count();
                    const auto stats = viewport->finishFrameStatistics();
                    std::printf("benchmark triangles=%d soft_shadows=%s backend=%s frames=%d "
                                "gpu_ms_avg=%.2f gpu_ms_p95=%.2f cpu_ms_avg=%.2f "
                                "frame_interval_ms=%.2f\n",
                                viewport->triangleCount(),
                                viewport->ambientOcclusion() ? "on" : "off",
                                viewport->backendName().toUtf8().constData(), stats.frames,
                                stats.gpuAverageMs, stats.gpuP95Ms, stats.cpuAverageMs,
                                stats.frames > 0 ? wall / stats.frames : 0.0);
                    std::fflush(stdout);
                    state->orbiting = false;
                    measurePicks(viewport);
                    return;
                }
                if (state->orbiting) {
                    viewport->orbitBy(1.5, 0.0); // asks for the next frame
                }
            });
        });
}

void loadFonts() {
    // Fallback if the bundled fonts cannot be loaded (docs/08-gestaltung.md §3).
    QFont::insertSubstitutions(QStringLiteral("IBM Plex Sans"),
                               fission::ui::Theme::fontFamilies().mid(1));
    QFont::insertSubstitutions(QStringLiteral("IBM Plex Mono"),
                               fission::ui::Theme::monoFamilies().mid(1));
    // IBM Plex (SIL Open Font License 1.1) ships with the program: nothing is downloaded.
    for (const char* file :
         {"IBMPlexSans-Regular", "IBMPlexSans-Medium", "IBMPlexSans-SemiBold", "IBMPlexSans-Bold",
          "IBMPlexMono-Regular", "IBMPlexMono-Medium", "IBMPlexMono-SemiBold"}) {
        const QString path = QStringLiteral(":/fission/fonts/%1.ttf").arg(QLatin1String(file));
        if (QFontDatabase::addApplicationFont(path) < 0) {
            spdlog::warn("font {} could not be loaded; the system font is used", file);
        }
    }
}

// The geometry kernel reads fonts from files, not from the program's resources. The Plex
// fonts that lettering offers are copied (once, and again when they change) to the cache folder.
std::vector<std::string> bundledFontFiles() {
    std::vector<std::string> paths;
    const QString folder =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/fonts");
    if (!QDir().mkpath(folder)) {
        spdlog::warn("the font folder {} could not be made; lettering uses system fonts only",
                     folder.toStdString());
        return paths;
    }
    for (const char* file : {"IBMPlexSans-Regular", "IBMPlexSans-Bold", "IBMPlexSans-Italic",
                             "IBMPlexSans-BoldItalic", "IBMPlexMono-Regular", "IBMPlexMono-Bold",
                             "IBMPlexMono-Italic", "IBMPlexMono-BoldItalic"}) {
        QFile source(QStringLiteral(":/fission/fonts/%1.ttf").arg(QLatin1String(file)));
        const QString target = QStringLiteral("%1/%2.ttf").arg(folder, QLatin1String(file));
        if (!source.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray data = source.readAll();
        if (QFileInfo(target).size() != data.size()) {
            QSaveFile out(target); // all or nothing: never a half-written font
            if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() ||
                !out.commit()) {
                spdlog::warn("font {} could not be copied for lettering", file);
                continue;
            }
        }
        paths.push_back(target.toStdString());
    }
    return paths;
}

} // namespace

// macOS hands a double-clicked document to the running program (or the one that is starting) as
// an event, not as an argument. The path is kept until the window exists.
class FileOpenFilter final : public QObject {
public:
    std::function<void(const QString&)> open;
    QString pending;

protected:
    bool eventFilter(QObject* watched, QEvent* event) override {
        if (event->type() == QEvent::FileOpen) {
            const QString path = static_cast<QFileOpenEvent*>(event)->file();
            if (open) {
                open(path);
            } else {
                pending = path;
            }
            return true;
        }
        return QObject::eventFilter(watched, event);
    }
};

// The 3D view alone, without the panels around it and the tools that float over it. They are made
// transparent for the one picture, which is never shown; hiding them would take the keyboard away
// from the field the person is typing in.
QImage grabView(QQuickWindow* window, QQuickItem* view) {
    std::vector<std::pair<QQuickItem*, double>> covered;
    for (const QQuickItem* item = view; item->parentItem() != nullptr; item = item->parentItem()) {
        for (QQuickItem* sibling : item->parentItem()->childItems()) {
            if (sibling != item) {
                covered.emplace_back(sibling, sibling->opacity());
                sibling->setOpacity(0.0);
            }
        }
    }
    const QImage frame = window->grabWindow();
    for (const auto& [item, opacity] : covered) {
        item->setOpacity(opacity);
    }
    if (frame.isNull() || window->width() <= 0) {
        return {};
    }
    // The picture has the pixels of the screen, the item those of the interface.
    const double scale = static_cast<double>(frame.width()) / window->width();
    const QRectF area = view->mapRectToScene(QRectF(0.0, 0.0, view->width(), view->height()));
    const QRectF pixels(area.topLeft() * scale, area.size() * scale);
    return frame.copy(pixels.toAlignedRect().intersected(frame.rect()));
}

// The small picture for the file (preview.png, also of its versions and on the start page): the
// 3D view, at most 320 px wide and high.
QByteArray previewPng(QQuickWindow* window, QQuickItem* view) {
    if (view == nullptr || !view->isVisible()) {
        return {};
    }
    QImage frame = grabView(window, view);
    if (frame.isNull()) {
        return {};
    }
    frame = frame.scaled(320, 320, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    return frame.save(&buffer, "PNG") ? bytes : QByteArray();
}

int main(int argc, char* argv[]) {
    // Process start (by the operating system) to the first drawn frame is the start time.
    const auto mainEntered = std::chrono::steady_clock::now();
    const double ageAtMain = fission::services::processAgeMilliseconds().value_or(0.0);

    const CommandLine options = parseCommandLine(argc, argv);
    const auto logFile = fission::services::startLogging("fission359");

    // The look is ours (docs/08-gestaltung.md), not that of the platform's controls.
    qputenv("QT_QUICK_CONTROLS_STYLE", "Basic");

    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral("Fission359"));
    QGuiApplication::setApplicationVersion(versionText());
    // Lets Wayland and the desktop match the window to the installed .desktop file and icon.
    QGuiApplication::setDesktopFileName(QStringLiteral(FISSION_APP_ID));

    spdlog::info("Fission359 {} starting (Qt {}, platform {})", versionText().toStdString(),
                 qVersion(), QGuiApplication::platformName().toStdString());
    loadFonts();

    fission::ui::Theme theme;
    fission::ui::AppInfo info;
    info.setVersion(toQString(fission::core::versionString()));
    info.setQtVersion(QString::fromLatin1(qVersion()));
    info.setKernelVersion(QString::fromStdString(fission::geo::occt::kernelVersion()));
    info.setLogFile(QString::fromStdString(logFile.string()));
    fission::ui::AppOptions appOptions;
    appOptions.focusMode = options.focus;
    appOptions.reduceMotion = options.reduceMotion;
    appOptions.openMenu = options.openMenu;
    appOptions.showHistory = options.showHistory;
    appOptions.showShapes = options.showShapes;
    appOptions.camera = options.camera;
    appOptions.rightTab = options.rightTab;
    appOptions.softShadows = options.softShadows;
    appOptions.parked = qEnvironmentVariableIsSet("FISSION_PARK_WINDOW");
    // Test runs (a picture of the window, a parked window) keep their rescue files in a folder
    // of their own: they must not leave work behind that the next real start would offer.
    // FISSION_DATA_DIR names that folder (tests that start the program twice share it).
    std::unique_ptr<QTemporaryDir> testRescueFolder;
    QString dataFolder = qEnvironmentVariable("FISSION_DATA_DIR");
    // In the browser the settings, the recent files and the rescued work live in the browser's own
    // storage (IndexedDB), also for test runs (each browser test has a fresh one). It loads in the
    // background; the recovery check waits for it below.
    if (dataFolder.isEmpty() && !fission::services::browserDataFolder().isEmpty()) {
        dataFolder = fission::services::browserDataFolder();
        fission::services::startLoadingBrowserStorage();
    }
    if (dataFolder.isEmpty() && (!options.smokeTestPath.isEmpty() || appOptions.parked)) {
        testRescueFolder = std::make_unique<QTemporaryDir>();
        dataFolder = testRescueFolder->path();
    }
    fission::services::Settings settings(
        dataFolder.isEmpty() ? QString() : dataFolder + QStringLiteral("/settings.ini"));
    fission::ui::Numbers numbers;

    // The document: the one box of the start, calculated before the first frame.
    fission::geo::occt::KernelOptions kernelOptions;
    kernelOptions.fontFiles = bundledFontFiles();
    std::shared_ptr<const fission::geo::GeometryKernel> kernel =
        fission::geo::occt::makeKernel(kernelOptions);
    // The one sketch solver of the application: the document model and its engine use it.
    std::shared_ptr<const fission::geo::SketchSolver> sketchSolver =
        fission::geo::sketch::makePlaneGcsSolver();
    // The printers: the shipped ones plus the person's own (a folder in the data folder, in the
    // browser kept in the browser's storage like the recovery files).
    fission::services::PrinterProfiles printerProfiles(
        dataFolder.isEmpty() ? fission::services::PrinterProfiles::defaultUserFolder()
                             : dataFolder + QStringLiteral("/printers"));
    const std::shared_ptr<const fission::geo::MeshKernel> meshKernel =
        fission::geo::mesh::makeMeshKernel();
    fission::ui::DocumentModel documentModel(kernel, nullptr, sketchSolver, meshKernel);
    documentModel.setPrinterProfiles(&printerProfiles);
    documentModel.setNumbers(&numbers);
    documentModel.addDemoBox();
    // On the desktop the first frame shows the box at once. In the browser the main thread must
    // never wait: a worker thread there only starts (and its file access only runs) while the
    // browser's event loop turns, so waiting here would hang the page for good. The box then
    // appears a moment after the first frame.
    if (!fission::services::isBrowser()) {
        documentModel.waitForCalculation();
    }
    spdlog::info("start: document ready");

    QQmlApplicationEngine engine;
    fission::services::RecentFiles recentFiles(
        dataFolder.isEmpty() ? QString() : dataFolder + QStringLiteral("/recent.ini"));
    fission::services::RecoveryStore recovery(
        dataFolder.isEmpty() ? QString() : dataFolder + QStringLiteral("/recovery"));
    recovery.beginSession();
    fission::services::Autosave autosave; // every 60 seconds and after every 20th command
    fission::ui::FileController files(&documentModel, &recentFiles, &recovery, &autosave);
    // Whatever way the program ends, nothing the person made is lost.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, &files,
                     [&files] { files.finishSession(); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Files", &files);
    fission::ui::ExportController exporter(&documentModel, kernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Exporter", &exporter);
    fission::ui::SlicerController slicers(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Slicers", &slicers);
    fission::ui::ImportController importer(&documentModel, kernel, nullptr, meshKernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Importer", &importer);
    FileOpenFilter fileOpenFilter;
    app.installEventFilter(&fileOpenFilter);
    fission::ui::Language language(&engine);
    // What the person set up is applied; the command line (for tests and pictures) wins over it
    // without being written down.
    fission::ui::Preferences preferences(&settings, &theme, &language);
    // The assistant is for people; test runs (pictures, parked windows) skip it so that the
    // pictures show the plain window, unless a test asks for it with FISSION_FIRST_RUN=1.
    const bool testRun = !options.smokeTestPath.isEmpty() || appOptions.parked;
    // The start page opens with the program unless a file was asked for.
    appOptions.startPage =
        options.file.isEmpty() && (!testRun || qEnvironmentVariableIsSet("FISSION_START_PAGE"));
    appOptions.firstRun =
        !preferences.firstRunDone() && (!testRun || qEnvironmentVariableIsSet("FISSION_FIRST_RUN"));
    preferences.applyToInterface(!options.language.isEmpty(), !options.theme.isEmpty());
    if (!options.language.isEmpty()) {
        language.setCode(options.language);
    }
    if (!options.theme.isEmpty()) {
        theme.setMode(options.theme);
    }
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Preferences", &preferences);
    fission::ui::CommandSearch commandSearch;
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "CommandSearch", &commandSearch);
    fission::ui::PlatformInfo platform;
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Platform", &platform);
    fission::services::BrowserFiles browserFiles;
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "BrowserFiles", &browserFiles);
    documentModel.setPrinter(preferences.printerId());
    // New projects count and show lengths in the chosen unit; opened ones keep their own.
    files.setNewDocumentUnit(preferences.units() == QLatin1String("in") ? 25.4 : 1.0);
    QObject::connect(&preferences, &fission::ui::Preferences::unitsChanged, &files, [&] {
        files.setNewDocumentUnit(preferences.units() == QLatin1String("in") ? 25.4 : 1.0);
    });
    files.setKeepVersions(preferences.keepVersions());
    QObject::connect(&preferences, &fission::ui::Preferences::keepVersionsChanged, &files,
                     [&] { files.setKeepVersions(preferences.keepVersions()); });
    numbers.setMaxDecimals(preferences.decimals());
    QObject::connect(&preferences, &fission::ui::Preferences::decimalsChanged, &numbers,
                     [&] { numbers.setMaxDecimals(preferences.decimals()); });
    autosave.setEnabled(preferences.autosave());
    autosave.setIntervalMinutes(preferences.autosaveMinutes());
    QObject::connect(&preferences, &fission::ui::Preferences::autosaveChanged, &autosave, [&] {
        autosave.setEnabled(preferences.autosave());
        autosave.setIntervalMinutes(preferences.autosaveMinutes());
    });

    fission::ui::registerViewportTypes();
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Theme", &theme);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "AppInfo", &info);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "AppOptions", &appOptions);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Numbers", &numbers);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "DocumentModel", &documentModel);
    fission::ui::SelectionController selection(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Selection", &selection);
    // The missions of the program; FISSION_MISSIONS_DIR adds a folder (for writing and testing
    // one).
    QStringList missionFolders{QStringLiteral(":/fission/missions")};
    if (const QString folder = qEnvironmentVariable("FISSION_MISSIONS_DIR"); !folder.isEmpty()) {
        missionFolders << folder;
    }
    fission::ui::MissionController missions(&documentModel, &selection, &files, &settings,
                                            &preferences, missionFolders);
    missions.setLanguage(language.code());
    QObject::connect(&language, &fission::ui::Language::codeChanged, &missions,
                     [&] { missions.setLanguage(language.code()); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Missions", &missions);
    fission::ui::MeasureController measure(&documentModel, &selection, kernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Measure", &measure);
    fission::ui::SectionController section(&documentModel, kernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "SectionView", &section);
    fission::ui::OrientationController orientation(&documentModel, kernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "PrintOrientation", &orientation);
    fission::ui::ShareController share;
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Share", &share);
    fission::ui::PrintCheckController printCheck(&documentModel, kernel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "PrintCheck", &printCheck);
    printCheck.setAutomatic(preferences.printCheckAutomatic());
    QObject::connect(&preferences, &fission::ui::Preferences::printCheckAutomaticChanged,
                     &printCheck,
                     [&] { printCheck.setAutomatic(preferences.printCheckAutomatic()); });
    fission::ui::SketchController sketch(&documentModel, &selection);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Sketch", &sketch);
    fission::ui::PlacementController placement(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Placement", &placement);
    fission::ui::PartController partLibrary(&documentModel);
    partLibrary.setLanguage(language.code());
    QObject::connect(&language, &fission::ui::Language::codeChanged, &partLibrary,
                     [&] { partLibrary.setLanguage(language.code()); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Parts", &partLibrary);
    fission::ui::OwnPartsController ownParts(
        &documentModel, &partLibrary,
        fission::services::PartStore(dataFolder.isEmpty()
                                         ? fission::services::PartStore::defaultFolder()
                                         : dataFolder + QStringLiteral("/parts")));
    ownParts.setLanguage(language.code());
    QObject::connect(&language, &fission::ui::Language::codeChanged, &ownParts,
                     [&] { ownParts.setLanguage(language.code()); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "MyParts", &ownParts);
    fission::ui::KitController kits(&documentModel, &partLibrary);
    kits.setLanguage(language.code());
    kits.setCombinations(std::make_unique<fission::services::KitCombinations>(
        dataFolder.isEmpty() ? fission::services::KitCombinations::defaultFolder()
                             : dataFolder + QStringLiteral("/combinations")));
    QObject::connect(&language, &fission::ui::Language::codeChanged, &kits,
                     [&] { kits.setLanguage(language.code()); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Kits", &kits);
    // The start page (AP-5.4): a tile only shows what this program has.
    fission::ui::StartController start(&files, &kits, [&](const QString& type, const QString& id) {
        if (type == QLatin1String("kit")) {
            return kits.knows(id);
        }
        if (type == QLatin1String("generator")) {
            return documentModel.featureTypes().find(id.toStdString()) != nullptr;
        }
        if (type == QLatin1String("part")) {
            return partLibrary.part(id) != nullptr;
        }
        return type == QLatin1String("mission") && preferences.missionGuide() && missions.has(id);
    });
    start.setLanguage(language.code());
    QObject::connect(&language, &fission::ui::Language::codeChanged, &start,
                     [&] { start.setLanguage(language.code()); });
    QObject::connect(&preferences, &fission::ui::Preferences::missionGuideChanged, &start,
                     &fission::ui::StartController::refresh);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Start", &start);
    fission::ui::HandleController handles(&documentModel);
    handles.setStyle(preferences.handleStyle());
    QObject::connect(&preferences, &fission::ui::Preferences::handleStyleChanged, &handles,
                     [&] { handles.setStyle(preferences.handleStyle()); });
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Handles", &handles);
    fission::ui::GizmoController gizmo(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Gizmo", &gizmo);
    fission::ui::RotateController rotate(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Rotate", &rotate);
    fission::ui::ScaleController scale(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Scale", &scale);
    fission::ui::DistanceController distances(&documentModel);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Distances", &distances);
    fission::ui::AlignController align(&documentModel, &selection);
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Align", &align);
    // The pictures on the tiles of the shape gallery come from the geometry kernel.
    engine.addImageProvider(QStringLiteral("shapes"), new fission::ui::ShapePreviews(kernel));
    qmlRegisterSingletonInstance("Fission359.Ui", 1, 0, "Language", &language);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    spdlog::info("start: loading the interface");
    engine.loadFromModule("Fission359", "Main");
    spdlog::info("start: interface loaded");

    auto* window = engine.rootObjects().isEmpty()
                       ? nullptr
                       : qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
    if (window == nullptr) {
        spdlog::error("the main window could not be created");
        return 2;
    }
    if (options.size.isValid()) {
        // Window tests (FISSION_GUI_TEST, set by CTest on macOS) have fixed pixel positions, so the
        // window must really get the size asked for. macOS shrinks a window with a title bar to
        // the screen (a CI runner has a small one); a window without frame is not shrunk. (Rule:
        // the test is never bent to the screen.)
        const QScreen* screen = window->screen();
        if (qEnvironmentVariableIsSet("FISSION_GUI_TEST") && screen != nullptr) {
            const QRect screenArea = screen->availableGeometry();
            spdlog::info("screen {}x{} (usable {}x{}), window asked for {}x{}",
                         screen->geometry().width(), screen->geometry().height(),
                         screenArea.width(), screenArea.height(), options.size.width(),
                         options.size.height());
            if (options.size.width() > screenArea.width() ||
                options.size.height() > screenArea.height()) {
                window->setFlags(window->flags() | Qt::FramelessWindowHint);
                window->setPosition(screen->geometry().topLeft());
            }
        }
        window->resize(options.size);
    }
    auto* const pictured = window->findChild<QQuickItem*>(QStringLiteral("viewport"));
    files.setPreviewGrabber([window, pictured] { return previewPng(window, pictured); });
    // Work saved for the person after a crash is offered by a card, once the window is there.
    // In the browser the storage may still be loading: wait for it, then keep it written back.
    QTimer storageWatch;
    if (fission::services::browserDataFolder().isEmpty() ||
        dataFolder != fission::services::browserDataFolder()) {
        QTimer::singleShot(0, &files, [&files] { files.checkRecovery(); });
    } else {
        storageWatch.setInterval(250);
        QObject::connect(&storageWatch, &QTimer::timeout, &files,
                         [&files, &storageWatch, &ownParts] {
                             if (!fission::services::browserStorageReady()) {
                                 return;
                             }
                             storageWatch.stop();
                             ownParts.reload();
                             files.checkRecovery();
                             fission::services::keepBrowserStorage();
                             // From now on the storage is written back every few seconds: autosave
                             // writes to the in-memory files, this makes them survive a reload.
                             storageWatch.disconnect();
                             storageWatch.setInterval(5000);
                             QObject::connect(&storageWatch, &QTimer::timeout, &files,
                                              [] { fission::services::keepBrowserStorage(); });
                             storageWatch.start();
                         });
        storageWatch.start();
    }
    // A file to open: from the command line, from a double click that started the program, or
    // from one that arrives later.
    const auto openFile = [&files, &ownParts](const QString& path) {
        if (path.endsWith(QStringLiteral(".fissionpart"), Qt::CaseInsensitive)) {
            ownParts.openFile(QUrl::fromLocalFile(path));
        } else {
            files.openPath(path);
        }
    };
    fileOpenFilter.open = openFile;
    if (!options.file.isEmpty()) {
        QTimer::singleShot(0, &app, [openFile, path = options.file] { openFile(path); });
    } else if (!fileOpenFilter.pending.isEmpty()) {
        QTimer::singleShot(0, &app, [openFile, path = fileOpenFilter.pending] { openFile(path); });
    }
    auto* viewport = window->findChild<fission::ui::Viewport3D*>(QStringLiteral("viewport"));
    if (viewport != nullptr) {
        selection.attach(viewport);
        placement.attach(viewport);
        partLibrary.attach(viewport);
        handles.attach(viewport);
        gizmo.attach(viewport);
        rotate.attach(viewport);
        scale.attach(viewport);
        distances.attach(viewport);
        measure.attach(viewport);
        section.attach(viewport);
        share.attach(viewport);
        printCheck.attach(viewport);
        orientation.attach(viewport);
        sketch.attach(viewport);
        align.attach(viewport);
        distances.attachGizmo(&gizmo);
        viewport->setScene(documentModel.scene());
        // The helper planes are drawn as squares with a line round them (AP-2.12c).
        const auto drawPlanes = [viewport, &documentModel] {
            fission::render::HandleGraphics graphics;
            for (const auto& corners : documentModel.helperPlaneCorners()) {
                fission::render::HandleQuad quad;
                for (std::size_t i = 0; i < 4; ++i) {
                    quad.corners[i] = QVector3D(static_cast<float>(corners[i].x),
                                                static_cast<float>(corners[i].y),
                                                static_cast<float>(corners[i].z));
                }
                quad.fill = QColor(0x4C, 0x8D, 0xFF, 40);
                quad.line = QColor(0x4C, 0x8D, 0xFF, 200);
                graphics.quads.push_back(quad);
            }
            for (const auto& line : documentModel.helperDatumLines()) {
                fission::render::HandleLine drawn;
                drawn.from = QVector3D(static_cast<float>(line[0].x), static_cast<float>(line[0].y),
                                       static_cast<float>(line[0].z));
                drawn.to = QVector3D(static_cast<float>(line[1].x), static_cast<float>(line[1].y),
                                     static_cast<float>(line[1].z));
                drawn.color = QColor(0x4C, 0x8D, 0xFF, 220);
                graphics.lines.push_back(drawn);
            }
            viewport->setHandleGraphics(std::move(graphics),
                                        fission::ui::Viewport3D::HandleSource::datum);
        };
        QObject::connect(&documentModel, &fission::ui::DocumentModel::sceneReady, viewport,
                         [drawPlanes](const std::shared_ptr<const fission::render::RenderScene>&) {
                             drawPlanes();
                         });
        const QMetaObject::Connection sceneConnection =
            QObject::connect(&documentModel, &fission::ui::DocumentModel::sceneReady, viewport,
                             [viewport](std::shared_ptr<const fission::render::RenderScene> scene) {
                                 viewport->setScene(std::move(scene));
                             });
        if (options.benchmarkTriangles > 0) {
            runBenchmark(window, viewport, sceneConnection,
                         static_cast<std::size_t>(options.benchmarkTriangles));
        }
        // Zooming in asks for finer tessellation; the model makes it in the background.
        QObject::connect(viewport, &fission::ui::Viewport3D::detailLevelWanted, &documentModel,
                         &fission::ui::DocumentModel::setDetailLevel);
    }
    if (options.about) {
        QTimer::singleShot(0, window, [window] {
            QMetaObject::invokeMethod(window, "run",
                                      Q_ARG(QVariant, QVariant(QStringLiteral("about"))));
        });
    }

    const auto reportFirstFrame = [&, mainEntered, ageAtMain,
                                   reported = std::make_shared<bool>(false)] {
        if (*reported) {
            return;
        }
        *reported = true;
        const double sinceMain = std::chrono::duration<double, std::milli>(
                                     std::chrono::steady_clock::now() - mainEntered)
                                     .count();
        const int startup = static_cast<int>(std::lround(ageAtMain + sinceMain));
        info.setStartupMilliseconds(startup);
        info.setGraphicsBackend(viewport != nullptr ? viewport->backendName() : QString());
        spdlog::info("start time: {} ms from process start to the first drawn frame (graphics: {})",
                     startup, info.property("graphicsBackend").toString().toStdString());
        if (options.measureStartup) {
            std::printf("startup_ms=%d\n", startup);
            std::fflush(stdout);
            QCoreApplication::quit();
        }
    };
    if (viewport != nullptr) {
        QObject::connect(viewport, &fission::ui::Viewport3D::firstFrameShown, &app,
                         reportFirstFrame);
    } else {
        QTimer::singleShot(0, &app, reportFirstFrame);
    }

    fission::ui::PlacementController* const placementController = &placement;
    fission::ui::HandleController* const handleController = &handles;
    fission::ui::GizmoController* const gizmoController = &gizmo;
    fission::ui::RotateController* const rotateController = &rotate;
    fission::ui::ScaleController* const scaleController = &scale;
    fission::ui::DistanceController* const distanceController = &distances;
    fission::ui::AlignController* const alignController = &align;
    fission::ui::SelectionController* const selectionController = &selection;
    fission::ui::FileController* const filesController = &files;
    fission::ui::Preferences* const preferencesPointer = &preferences;
    fission::ui::ExportController* const exporterPointer = &exporter;
    fission::ui::ImportController* const importerPointer = &importer;
    if (!options.smokeTestPath.isEmpty()) {
        // Wait for the first frame and a moment more (animations, fonts), then grab the window.
        const QString path = options.smokeTestPath;
        const QString simulate = options.simulate;
        // True once the pictures are being taken: the fallback below must not end a long
        // simulation after 4 seconds (and report success for what never ran).
        const auto started = std::make_shared<bool>(false);
        auto grab = [window, viewport, placementController, &documentModel, handleController,
                     gizmoController, rotateController, scaleController, distanceController,
                     alignController, selectionController, &sketch, filesController,
                     exporterPointer, &share, importerPointer, preferencesPointer, &missions, path,
                     simulate, started, &kits] {
            if (*started) {
                return; // the first frame can be reported more than once
            }
            *started = true;
            auto shoot = [window, path] {
                QTimer::singleShot(600, window, [window, path] {
                    // In the browser grabbing the window needs a nested event loop, which the
                    // WebAssembly build cannot run; the browser test takes the picture itself.
                    if (fission::services::isBrowser()) {
                        fission::services::endProgram(simulationFailure());
                        return;
                    }
                    const QImage frame = window->grabWindow();
                    const bool saved = !frame.isNull() && frame.save(path);
                    fission::services::endProgram(saved ? simulationFailure() : 3);
                });
            };
            if (viewport != nullptr && !simulate.isEmpty()) {
                playActions(window, viewport, placementController, &documentModel, handleController,
                            gizmoController, rotateController, scaleController, distanceController,
                            alignController, selectionController, &sketch, filesController,
                            exporterPointer, &share, importerPointer, preferencesPointer, &missions,
                            &kits, simulate, shoot);
            } else {
                shoot();
            }
        };
        if (viewport != nullptr) {
            QObject::connect(viewport, &fission::ui::Viewport3D::firstFrameShown, &app, grab);
            // No graphics device (software rendering): the 3D view never reports a frame.
            // The browser compiles the shaders on first use and needs longer for that frame.
            const int patience = fission::services::isBrowser() ? 60000 : 4000;
            QTimer::singleShot(patience, &app, [window, path, started] {
                if (*started) {
                    return;
                }
                if (fission::services::isBrowser()) {
                    spdlog::error("no frame was drawn");
                    fission::services::endProgram(3);
                    return;
                }
                const QImage frame = window->grabWindow();
                fission::services::endProgram(!frame.isNull() && frame.save(path) ? 0 : 3);
            });
        } else {
            grab();
        }
    }

    const int code = QGuiApplication::exec();
    // In the browser, what autosave wrote last goes into the browser's storage before the end.
    fission::services::keepBrowserStorage();
    return code;
}
