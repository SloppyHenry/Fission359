// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/document_model.h"

#include <QByteArray>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMetaObject>
#include <QMimeData>
#include <QRandomGenerator>
#include <QStringList>
#include <QVariantMap>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

#include "fission/core/body_edit.h"
#include "fission/core/body_looks.h"
#include "fission/core/commands.h"
#include "fission/core/cuts.h"
#include "fission/core/datum_ref.h"
#include "fission/core/expression.h"
#include "fission/core/loft_sections.h"
#include "fission/core/resolve.h"
#include "fission/core/scaling.h"
#include "fission/core/sketch_solve.h"
#include "fission/core/version.h"
#include "fission/features/builtin.h"
#include "fission/features/deform.h"
#include "fission/features/draft_neutral.h"
#include "fission/features/fit_tables.h"
#include "fission/features/hole_tables.h"
#include "fission/features/lettering.h"
#include "fission/features/loft_profiles.h"
#include "fission/features/motif_step.h"
#include "fission/features/sketch_regions.h"
#include "fission/features/split_connectors.h"
#include "fission/features/surface_lettering.h"
#include "fission/features/sweep_paths.h"
#include "fission/features/texture.h"
#include "fission/geo/error.h"
#include "fission/geo/mesh_file.h"
#include "fission/geo/pattern2d.h"
#include "fission/geo/seat.h"
#include "fission/interaction/align.h"
#include "fission/interaction/sketch_edit.h"
#include "fission/io/motif.h"
#include "fission/render/detail.h"
#include "fission/ui/numbers.h"
#include "fission/ui/theme_tokens.h"

#include "shown_mesh.h"
#include "step_value_groups.h"

namespace fission::ui {

namespace {
/// A finer tessellation that would need more triangles than this is not used (the view would
/// get slow); the body keeps its basic mesh.
constexpr std::size_t kMaxDetailTriangles = 3'000'000;
} // namespace

namespace {

QString toQString(const std::string& text) {
    return QString::fromStdString(text);
}

QString stateName(const core::FeatureState* state) {
    if (state == nullptr) {
        return QStringLiteral("pending");
    }
    switch (state->status) {
    case core::FeatureStatus::ok:
        return QStringLiteral("ok");
    case core::FeatureStatus::warning:
        return QStringLiteral("warning");
    case core::FeatureStatus::error:
        return QStringLiteral("fails");
    case core::FeatureStatus::suppressed:
        return QStringLiteral("off");
    }
    return QStringLiteral("pending");
}

QString helpReasonName(core::HelpReason reason) {
    switch (reason) {
    case core::HelpReason::split:
        return QStringLiteral("split");
    case core::HelpReason::consumed:
        return QStringLiteral("consumed");
    case core::HelpReason::turned:
        return QStringLiteral("turned");
    case core::HelpReason::swapped:
        return QStringLiteral("swapped");
    case core::HelpReason::notFound:
    case core::HelpReason::none:
        break;
    }
    return QStringLiteral("notFound");
}

bool isMotif(const core::Feature& feature) {
    return feature.type == features::kMotifType;
}

const char* issueCodeName(core::FeatureIssueCode code) {
    switch (code) {
    case core::FeatureIssueCode::unknownType:
        return "unknownType";
    case core::FeatureIssueCode::parameterInvalid:
        return "parameterInvalid";
    case core::FeatureIssueCode::parameterOutOfRange:
        return "parameterOutOfRange";
    case core::FeatureIssueCode::inputMissing:
        return "inputMissing";
    case core::FeatureIssueCode::inputFailed:
        return "inputFailed";
    case core::FeatureIssueCode::inputFreeForm:
        return "inputFreeForm";
    case core::FeatureIssueCode::namingContractViolated:
        return "namingContractViolated";
    case core::FeatureIssueCode::kernelRejected:
        return "kernelRejected";
    case core::FeatureIssueCode::kernelResultInvalid:
        return "kernelResultInvalid";
    case core::FeatureIssueCode::kernelFailed:
        return "kernelFailed";
    case core::FeatureIssueCode::cancelled:
        return "cancelled";
    case core::FeatureIssueCode::textGlyphsMissing:
        return "textGlyphsMissing";
    case core::FeatureIssueCode::fontNotFound:
        return "fontNotFound";
    case core::FeatureIssueCode::fontStyleMissing:
        return "fontStyleMissing";
    case core::FeatureIssueCode::combineEmpty:
        return "combineEmpty";
    case core::FeatureIssueCode::combineNoOverlap:
        return "combineNoOverlap";
    case core::FeatureIssueCode::importFileUnreadable:
        return "importFileUnreadable";
    case core::FeatureIssueCode::importFileEmpty:
        return "importFileEmpty";
    case core::FeatureIssueCode::pictureEmpty:
        return "pictureEmpty";
    case core::FeatureIssueCode::transitionUnsure:
        return "transitionUnsure";
    case core::FeatureIssueCode::detailReduced:
        return "detailReduced";
    case core::FeatureIssueCode::referenceNeedsHelp:
        return "referenceNeedsHelp";
    case core::FeatureIssueCode::connectorsLeftOut:
        return "connectorsLeftOut";
    case core::FeatureIssueCode::cutterNarrow:
        return "cutterNarrow";
    case core::FeatureIssueCode::cutterBlunt:
        return "cutterBlunt";
    }
    return "kernelFailed";
}

const char* expressionCodeName(core::ExpressionErrorCode code) {
    switch (code) {
    case core::ExpressionErrorCode::unknownName:
        return "unknownName";
    case core::ExpressionErrorCode::divisionByZero:
        return "divisionByZero";
    case core::ExpressionErrorCode::brokenDependency:
        return "brokenDependency";
    case core::ExpressionErrorCode::cycle:
        return "cycle";
    case core::ExpressionErrorCode::unknownUnit:
        return "unknownUnit";
    case core::ExpressionErrorCode::wrongKind:
        return "wrongKind";
    default:
        break;
    }
    return "invalid";
}

// "5" and "-2,5" are plain numbers; anything else is a formula the person should see again.
bool isPlainNumber(const std::string& text) {
    std::size_t i = 0;
    while (i < text.size() && text[i] == ' ') {
        ++i;
    }
    if (i < text.size() && (text[i] == '-' || text[i] == '+')) {
        ++i;
    }
    bool digit = false;
    bool separator = false;
    for (; i < text.size(); ++i) {
        const char c = text[i];
        if (c >= '0' && c <= '9') {
            digit = true;
        } else if ((c == '.' || c == ',') && !separator) {
            separator = true;
        } else if (c != ' ' || !digit) {
            return false;
        }
    }
    return digit;
}

} // namespace

namespace {
// The system clipboard, or none when there is no window system (unit tests).
QClipboard* systemClipboard() {
    return qobject_cast<QGuiApplication*>(QCoreApplication::instance()) != nullptr
               ? QGuiApplication::clipboard()
               : nullptr;
}
} // namespace

namespace {

/// Whether a draft step names a face as its neutral plane (a cleared slot stays empty).
bool namesNeutralFace(const core::Feature& step) {
    const auto slot = step.refs.find(std::string(features::kNeutralSlot));
    return slot != step.refs.end() && !slot->second.empty();
}

} // namespace

DocumentModel::DocumentModel(std::shared_ptr<const geo::GeometryKernel> kernel, QObject* parent,
                             std::shared_ptr<const geo::SketchSolver> sketchSolver,
                             std::shared_ptr<const geo::MeshKernel> meshKernel)
    : DocumentModel(std::move(kernel), {}, parent, std::move(sketchSolver), std::move(meshKernel)) {
}

DocumentModel::DocumentModel(std::shared_ptr<const geo::GeometryKernel> kernel,
                             std::vector<std::unique_ptr<const core::FeatureType>> extraTypes,
                             QObject* parent, std::shared_ptr<const geo::SketchSolver> sketchSolver,
                             std::shared_ptr<const geo::MeshKernel> meshKernel)
    : QObject(parent), m_kernel(std::move(kernel)), m_sketchSolver(std::move(sketchSolver)),
      m_meshKernel(std::move(meshKernel)), m_shownMeshes(std::make_unique<ShownMeshes>()) {
    features::registerBuiltinFeatures(m_registry);
    for (auto& type : extraTypes) {
        m_registry.add(std::move(type));
    }
    for (const auto& [key, color] : filamentPalette()) {
        m_palette.push_back({key, color, false});
    }
    if (QClipboard* clipboard = systemClipboard()) {
        // Another program (or another Fission359) copied something: "Paste" may have changed.
        connect(clipboard, &QClipboard::dataChanged, this, &DocumentModel::clipboardChanged);
    }
    m_detailPool.setMaxThreadCount(1);
    m_detailTimer.setSingleShot(true);
    m_detailTimer.setInterval(120); // zooming in steps: wait until it settles
    connect(&m_detailTimer, &QTimer::timeout, this, [this] { startDetailJob(); });
    m_liveCutTimer.setSingleShot(true);
    m_liveCutTimer.setInterval(150);
    connect(&m_liveCutTimer, &QTimer::timeout, this, [this] { liveCuts(); });
    m_engine = std::make_unique<core::RecomputeEngine>(
        m_registry, *m_kernel, [this](const core::RecomputeEvent& event) { onEngineEvent(event); },
        m_sketchSolver.get(), m_meshKernel.get());
    // Reading the computer's fonts takes a moment: not on the interface thread (rule 9).
    m_detailPool.start([this, kernel = m_kernel] {
        QStringList families;
        for (const std::string& family : kernel->fontFamilies()) {
            families.push_back(toQString(family));
        }
        QMetaObject::invokeMethod(
            this,
            [this, families = std::move(families)]() mutable {
                m_fontFamilies = std::move(families);
                emit fontsChanged();
            },
            Qt::QueuedConnection);
    });
}

DocumentModel::~DocumentModel() {
    m_detailCurrent->store(~std::uint64_t{0}); // a running job stops at the next body
    m_detailPool.waitForDone();
    m_engine.reset(); // joins the worker; nothing may call back after this
}

namespace {
// How much of a hole one sees (0 - 255): enough to grab it, not enough to take it for a part.
constexpr int kHoleAlpha = 110;
// How much of the other bodies one sees while a sketch is drawn (about 35 %).
constexpr int kPaleAlpha = 90;

// How a body takes part in the recipe once steps combine bodies (ADR-0011).
struct BodyPart {
    bool consumed = false;  ///< Part of another body's result: not shown as a body of its own.
    bool toolGhost = false; ///< A tool of a subtract: stays a ghost, still within reach.
    bool cut = false; ///< Its result had something cut out of it (the symbol behind its name).
};

// A step that makes one body of several, sharply or softly: that body is moved, turned and scaled
// through the bodies it is made of.
bool combines(const core::Feature& step) {
    return step.type == "combine" || step.type == "smoothCombine";
}

// The word "mode" of a combine step (sharp or soft), empty for any other step.
std::string combineMode(const core::Feature* step) {
    if (step == nullptr || !combines(*step)) {
        return {};
    }
    const auto mode = step->texts.find("mode");
    return mode != step->texts.end() ? mode->second : std::string();
}

bool isLithophaneStep(const core::Feature& step) {
    const auto use = step.texts.find("use");
    return step.type == "heightmap" && !step.suppressed && use != step.texts.end() &&
           use->second == "lithophane";
}

// True for a lithophane and for what later steps made of one (a hole in it, a frame merged on).
bool comesFromLithophane(const core::Document& document, const core::Body& body) {
    std::set<std::string> seen;
    std::vector<core::BodyId> open{body.id};
    while (!open.empty()) {
        const core::BodyId id = open.back();
        open.pop_back();
        const core::Body* known = document.findBody(id);
        const core::Feature* step =
            known != nullptr ? document.findFeature(known->createdBy) : nullptr;
        if (step == nullptr || !seen.insert(id.value).second) {
            continue;
        }
        if (isLithophaneStep(*step)) {
            return true;
        }
        const bool cuts = combineMode(step) == "subtract"; // what is cut out leaves nothing
        const std::size_t count =
            cuts ? std::min<std::size_t>(1, step->inputs.size()) : step->inputs.size();
        open.insert(open.end(), step->inputs.begin(),
                    step->inputs.begin() + static_cast<std::ptrdiff_t>(count));
    }
    return false;
}

// The hidden place of the grips of a step: a point, and ways named by a letter.
void putAnchor(std::map<std::string, double>& values, const geo::Point3d& at,
               const std::vector<std::pair<char, geo::Point3d>>& ways) {
    values["anchorX"] = at.x;
    values["anchorY"] = at.y;
    values["anchorZ"] = at.z;
    for (const auto& [letter, way] : ways) {
        const std::string prefix = std::string("anchor") + letter;
        values[prefix + "x"] = way.x;
        values[prefix + "y"] = way.y;
        values[prefix + "z"] = way.z;
    }
}

features::InkPlace inkPlaceIn(const core::ResolvedParams& params) {
    std::array<double, 9> n{};
    for (std::size_t i = 0; i < n.size(); ++i) {
        const auto found = params.find(features::inkPlaceNames()[i]);
        n[i] = found != params.end() ? found->second.value : 0.0;
    }
    return {{n[0], n[1], n[2]}, {n[3], n[4], n[5]}, {n[6], n[7], n[8]}};
}

geo::Point3d outOf(const geo::SketchFrame& frame) {
    const geo::Point3d& u = frame.u;
    const geo::Point3d& v = frame.v;
    return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}

// The recipe number (1-based) of the first step that made `body` free-form by combining an exact
// body into it: before that step tools that need exact edges still work. 0 when there is none (the
// body came from a mesh file). A shape that is only cut out is no body to work on.
int freeFormSince(const core::Document& document, const core::RecomputeResult& result,
                  const core::Body& body) {
    int first = 0;
    std::set<std::string> seen;
    std::vector<core::BodyId> open{body.id};
    while (!open.empty()) {
        const core::BodyId id = open.back();
        open.pop_back();
        const auto made = result.bodies.find(id);
        const core::Body* known = document.findBody(id);
        const core::Feature* step =
            known != nullptr ? document.findFeature(known->createdBy) : nullptr;
        if (step == nullptr || made == result.bodies.end() || !made->second.isFree() ||
            !seen.insert(id.value).second) {
            continue;
        }
        const bool cuts = combineMode(step) == "subtract";
        for (std::size_t i = 0; i < step->inputs.size(); ++i) {
            const auto input = result.bodies.find(step->inputs[i]);
            if (input == result.bodies.end() || (cuts && i > 0)) {
                continue;
            }
            if (input->second.isFree()) {
                open.push_back(step->inputs[i]);
            } else if (const auto at = document.indexOf(step->id)) {
                const int number = static_cast<int>(*at) + 1;
                first = first == 0 ? number : std::min(first, number);
            }
        }
    }
    return first;
}

// Was the body this step made put somewhere else by its part (AP-5.3)? Then what it was cut with
// still lies where the part was built: a ghost there would show a hole that is not there.
bool takenAwayByPart(const core::Document& document, const core::Feature* step) {
    while (step != nullptr && !step->outputs.empty()) {
        const core::BodyId made = step->outputs.front();
        const auto next = document.consumerOf(made);
        step = next ? document.findFeature(*next) : nullptr;
        if (step == nullptr || step->inputs.empty() || step->inputs.front() != made) {
            // A tool of the next step: its own way ends here, unless the whole goes on.
            if (step == nullptr || step->type != "combine") {
                return false;
            }
            continue;
        }
        const core::StepGroup* group = document.groupOf(step->id);
        if (step->type == core::kDockType ||
            (step->type == "place" && group != nullptr && (!group->part.empty() || group->kit))) {
            return true;
        }
    }
    return false;
}

// `result`: the last calculation. A step that has no result (it failed and never worked) takes
// nothing in: what it was to combine stays in view, and the step says what is wrong.
BodyPart partOf(const core::Document& document, const core::RecomputeResult* result,
                const core::Body& body) {
    BodyPart part;
    const auto consumer = document.consumerOf(body.id);
    const core::Feature* step = consumer ? document.findFeature(*consumer) : nullptr;
    const bool works = step != nullptr && !step->outputs.empty() && result != nullptr &&
                       result->bodies.contains(step->outputs.front());
    if (step != nullptr && works) {
        const bool isTool = !step->inputs.empty() && step->inputs.front() != body.id;
        if (isTool && combineMode(step) == "subtract" && !takenAwayByPart(document, step)) {
            part.toolGhost = true;
        } else {
            part.consumed = true;
        }
    }
    part.cut = combineMode(document.findFeature(body.createdBy)) == "subtract";
    return part;
}
} // namespace

const services::PrinterProfile& DocumentModel::currentPrinter() const {
    const services::PrinterProfile* printer = m_profiles->find(m_printerId.toStdString());
    return printer != nullptr ? *printer : m_profiles->generic();
}

QString DocumentModel::printerName() const {
    return QString::fromStdString(currentPrinter().name());
}
double DocumentModel::bedX() const {
    return currentPrinter().bedX;
}
double DocumentModel::bedY() const {
    return currentPrinter().bedY;
}
double DocumentModel::bedZ() const {
    return currentPrinter().bedZ;
}
double DocumentModel::nozzle() const {
    return currentPrinter().nozzle;
}
double DocumentModel::printerLayerHeight() const {
    return currentPrinter().layerHeight;
}
int DocumentModel::printerColours() const {
    return currentPrinter().colours;
}
double DocumentModel::printerMinWall() const {
    return currentPrinter().minWall;
}
bool DocumentModel::printerIsOwn() const {
    return currentPrinter().custom;
}

QVariantList DocumentModel::printers() const {
    QVariantList list;
    for (const services::PrinterProfile& printer : m_profiles->all()) {
        list.push_back(
            QVariantMap{{QStringLiteral("id"), QString::fromStdString(printer.id)},
                        {QStringLiteral("name"), QString::fromStdString(printer.name())},
                        {QStringLiteral("bedX"), printer.bedX},
                        {QStringLiteral("bedY"), printer.bedY},
                        {QStringLiteral("bedZ"), printer.bedZ},
                        {QStringLiteral("nozzle"), printer.nozzle},
                        {QStringLiteral("layerHeight"), printer.layerHeight},
                        {QStringLiteral("minWall"), printer.minWall},
                        {QStringLiteral("holeCorrection"), printer.holeCorrection},
                        {QStringLiteral("clearance"), printer.clearance},
                        {QStringLiteral("colours"), printer.colours},
                        {QStringLiteral("slicer"), QString::fromStdString(printer.slicer)},
                        {QStringLiteral("own"), printer.custom}});
    }
    return list;
}

void DocumentModel::setPrinterProfiles(services::PrinterProfiles* profiles) {
    m_profiles = profiles != nullptr ? profiles : &m_shippedProfiles;
    emit printersChanged();
    emit printerChanged();
    rebuildScene();
}

bool DocumentModel::knowsPrinter(const QString& id) const {
    return m_profiles->find(id.toStdString()) != nullptr;
}

bool DocumentModel::setPrinter(const QString& id) {
    if (!knowsPrinter(id)) {
        return false;
    }
    if (id != m_printerId) {
        m_printerId = id;
        emit printerChanged();
        rebuildScene(); // the print bed has another size
    }
    return true;
}

QString DocumentModel::duplicatePrinter(const QString& id, const QString& name) {
    const std::string made = m_profiles->duplicate(id.toStdString(), name.toStdString());
    if (!made.empty()) {
        emit printersChanged();
    }
    return QString::fromStdString(made);
}

QString DocumentModel::createOwnPrinter(const QString& name) {
    const QString made = duplicatePrinter(m_printerId, name);
    if (!made.isEmpty()) {
        setPrinter(made);
    }
    return made;
}

bool DocumentModel::setPrinterNumber(const QString& id, const QString& field, double value) {
    const services::PrinterProfile* found = m_profiles->find(id.toStdString());
    if (found == nullptr || !found->custom) {
        return false;
    }
    services::PrinterProfile edited = *found;
    if (field == QLatin1String("bedX")) {
        edited.bedX = value;
    } else if (field == QLatin1String("bedY")) {
        edited.bedY = value;
    } else if (field == QLatin1String("bedZ")) {
        edited.bedZ = value;
    } else if (field == QLatin1String("nozzle")) {
        edited.nozzle = value;
    } else if (field == QLatin1String("layerHeight")) {
        edited.layerHeight = value;
    } else if (field == QLatin1String("minWall")) {
        edited.minWall = value;
    } else if (field == QLatin1String("holeCorrection")) {
        edited.holeCorrection = value;
    } else if (field == QLatin1String("clearance")) {
        edited.clearance = value;
    } else if (field == QLatin1String("colours")) {
        edited.colours = static_cast<int>(value);
    } else {
        return false;
    }
    if (!m_profiles->save(edited)) {
        return false;
    }
    emit printersChanged();
    if (id == m_printerId) {
        emit printerChanged();
        rebuildScene();
    }
    return true;
}

bool DocumentModel::renamePrinter(const QString& id, const QString& name) {
    const services::PrinterProfile* found = m_profiles->find(id.toStdString());
    const std::string trimmed = name.trimmed().toStdString();
    if (found == nullptr || !found->custom || trimmed.empty()) {
        return false;
    }
    services::PrinterProfile edited = *found;
    edited.model = trimmed;
    if (!m_profiles->save(edited)) {
        return false;
    }
    emit printersChanged();
    if (id == m_printerId) {
        emit printerChanged();
    }
    return true;
}

bool DocumentModel::removePrinter(const QString& id) {
    if (!m_profiles->remove(id.toStdString())) {
        return false;
    }
    emit printersChanged();
    if (id == m_printerId) {
        setPrinter(QString::fromStdString(m_profiles->generic().id));
    }
    return true;
}

void DocumentModel::setDetailLevel(int level) {
    level = std::clamp(level, 0, render::kMaxDetailLevel);
    if (level == m_detailLevel) {
        return;
    }
    m_detailLevel = level;
    m_detailTimer.start();
}

void DocumentModel::setExportNets(std::map<core::BodyId, ExportNet> nets) {
    if (nets.empty() && m_exportNets.empty()) {
        return;
    }
    m_exportNets = std::move(nets);
    m_netsPale = false;
    ++m_netSerial;
    rebuildScene();
}

void DocumentModel::fadeExportNets() {
    if (!m_netsPale && !m_exportNets.empty()) {
        m_netsPale = true;
        rebuildScene();
    }
}

void DocumentModel::startDetailJob() {
    // A newer wish replaces a running job: the job looks at the generation between bodies.
    const std::uint64_t generation = ++m_detailGeneration;
    m_detailCurrent->store(generation);
    const int level = m_detailLevel;
    if (level == 0 || !m_result) {
        // Back to the basic meshes: nothing to calculate, they are still in the cache.
        applyDetail(generation, 0, {});
        return;
    }
    struct Work {
        std::uint64_t key;
        geo::Solid solid;
    };
    std::vector<Work> work;
    for (const core::Body& body : m_history.document().bodies()) {
        const auto made = m_result->bodies.find(body.id);
        // A free-form body has one mesh only: its basic mesh is final, nothing to refine.
        if (body.visible && made != m_result->bodies.end() && !made->second.isFree()) {
            work.push_back({meshKey(made->second), made->second.solid});
        }
    }
    const auto kernel = m_kernel;
    const auto current = m_detailCurrent;
    m_detailPool.start([this, kernel, current, generation, level, work = std::move(work)] {
        std::map<std::uint64_t, std::shared_ptr<const geo::TriangleMesh>> meshes;
        for (const Work& item : work) {
            if (current->load() != generation) {
                return; // somebody asked for something else meanwhile
            }
            try {
                // Finer with the zoom, coarser for a big body (render::kRelativeChord).
                const geo::TessellationParams params =
                    render::tessellationForDetail(level, kernel->bounds(item.solid).diagonal());
                auto mesh = std::make_shared<const geo::TriangleMesh>(
                    kernel->tessellate(item.solid, params));
                // A body that would need too many triangles keeps its basic mesh.
                if (mesh->triangleCount() <= kMaxDetailTriangles) {
                    meshes.emplace(item.key, std::move(mesh));
                }
            } catch (const geo::GeometryError& error) {
                qWarning() << "a body could not be tessellated finer:" << error.what();
            }
        }
        if (current->load() != generation) {
            return;
        }
        QMetaObject::invokeMethod(
            this,
            [this, generation, level, meshes = std::move(meshes)]() mutable {
                applyDetail(generation, level, std::move(meshes));
            },
            Qt::QueuedConnection);
    });
}

void DocumentModel::applyDetail(
    std::uint64_t generation, int level,
    std::map<std::uint64_t, std::shared_ptr<const geo::TriangleMesh>> meshes) {
    if (generation != m_detailGeneration) {
        return; // outdated
    }
    m_detailMeshes = std::move(meshes);
    m_shownDetailLevel = m_detailMeshes.empty() ? 0 : level;
    rebuildScene();
}

void DocumentModel::addDemoBox() {
    const core::FeatureType* box = m_registry.find("box");
    if (box == nullptr) {
        return;
    }
    // The box is where the document starts, not something the person did: not an undo step.
    core::Document start;
    start.addFeature(core::defaultDraft(*box));
    m_history.reset(std::move(start));
    rebuildLists();
    requestRecompute();
}

geo::TriangleMesh
DocumentModel::ExportBody::triangles(const geo::GeometryKernel& kernel,
                                     const geo::TessellationParams& params) const {
    if (isFree()) {
        if (meshKernel == nullptr) {
            throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "no mesh kernel");
        }
        return meshKernel->tessellate(mesh);
    }
    geo::TriangleMesh made;
    geo::TriangleSoup soup = kernel.faceTriangles(solid, params, made.faceIds);
    made.positions.reserve(soup.positions.size());
    for (const geo::Point3d& p : soup.positions) {
        made.positions.push_back(
            {static_cast<float>(p.x), static_cast<float>(p.y), static_cast<float>(p.z)});
    }
    made.indices = std::move(soup.indices);
    return made;
}

geo::Bounds DocumentModel::ExportBody::bounds(const geo::GeometryKernel& kernel) const {
    if (!isFree()) {
        return kernel.exactBounds(solid);
    }
    if (meshKernel == nullptr) {
        throw geo::GeometryError(geo::GeometryErrorCode::invalidInput, "no mesh kernel");
    }
    return meshKernel->bounds(mesh);
}

QString DocumentModel::issueCode(core::FeatureIssueCode code) {
    return QString::fromLatin1(issueCodeName(code));
}

std::vector<DocumentModel::ExportBody>
DocumentModel::exportBodies(const QStringList& onlyIds) const {
    std::vector<ExportBody> found;
    const auto& bodies = m_history.document().bodies();
    for (std::size_t i = 0; i < bodies.size() && i < static_cast<std::size_t>(m_bodies.size());
         ++i) {
        const core::Body& body = bodies[i];
        const QVariantMap entry = m_bodies[static_cast<qsizetype>(i)].toMap();
        // Holes are tools, and so are the bodies a subtract takes away (they stay as ghosts);
        // bodies that are part of another's result are not bodies of their own.
        if (body.hole || !body.visible || entry.value(QStringLiteral("consumed")).toBool() ||
            partOf(m_history.document(), m_result.get(), body).toolGhost) {
            continue;
        }
        if (!onlyIds.isEmpty() && !onlyIds.contains(toQString(body.id.value))) {
            continue;
        }
        if (m_result == nullptr) {
            continue;
        }
        const auto result = m_result->bodies.find(body.id);
        if (result == m_result->bodies.end()) {
            continue; // no geometry (its step failed from the start)
        }
        ExportBody item{body.id, body.color, result->second.solid, result->second.stale,
                        faceColorsByNumber(body)};
        if (result->second.isFree()) {
            item.mesh = result->second.mesh;
            item.meshKernel = m_meshKernel;
        }
        item.shapeKey = meshKey(result->second);
        {
            const std::lock_guard lock(m_meshMutex);
            if (const auto shown = m_meshes.find(item.shapeKey); shown != m_meshes.end()) {
                item.shown = shown->second;
            }
        }
        found.push_back(std::move(item));
    }
    return found;
}

std::map<std::uint32_t, core::Color>
DocumentModel::faceColorsByNumber(const core::Body& body) const {
    if (body.faceColors.empty() || !m_elementNames) {
        return {};
    }
    const auto names = m_elementNames->find(body.id);
    return names == m_elementNames->end() ? std::map<std::uint32_t, core::Color>{}
                                          : core::paintedFaces(body.faceColors, names->second);
}

struct DocumentModel::DocumentSlot::Impl {
    core::History history;
    std::vector<PaletteEntry> palette;
    bool paletteDirty = false;
    std::uint64_t paletteStamp = 0;
};

DocumentModel::DocumentSlot::DocumentSlot() = default;
DocumentModel::DocumentSlot::~DocumentSlot() = default;
DocumentModel::DocumentSlot::DocumentSlot(DocumentSlot&&) noexcept = default;
DocumentModel::DocumentSlot&
DocumentModel::DocumentSlot::operator=(DocumentSlot&&) noexcept = default;

bool DocumentModel::DocumentSlot::hasUnsavedChanges() const {
    return d != nullptr && (!d->history.isClean() || d->paletteDirty);
}

std::size_t DocumentModel::DocumentSlot::stepCount() const {
    return d != nullptr ? d->history.document().features().size() : 0;
}

DocumentModel::DocumentSlot DocumentModel::emptySlot(double unitMillimetres) const {
    DocumentSlot slot;
    slot.d = std::make_unique<DocumentSlot::Impl>();
    core::Document fresh;
    core::DocumentSettings settings = fresh.settings();
    settings.defaultUnitMillimetres = unitMillimetres;
    fresh.setSettings(settings);
    slot.d->history.reset(std::move(fresh));
    for (const auto& [key, color] : filamentPalette()) {
        slot.d->palette.push_back({key, color, false});
    }
    return slot;
}

DocumentModel::DocumentSlot DocumentModel::exchange(DocumentSlot incoming) {
    m_liveCutTimer.stop();
    m_heldPlace.reset();
    DocumentSlot outgoing;
    outgoing.d = std::make_unique<DocumentSlot::Impl>();
    const std::uint64_t floor = m_history.document().revision() + 1;
    outgoing.d->history = std::move(m_history);
    outgoing.d->palette = std::move(m_palette);
    outgoing.d->paletteDirty = m_paletteDirty;
    outgoing.d->paletteStamp = m_paletteStamp;
    m_history = std::move(incoming.d->history);
    m_palette = std::move(incoming.d->palette);
    m_paletteDirty = incoming.d->paletteDirty;
    m_paletteStamp = incoming.d->paletteStamp;
    // Results of the other document are still on their way; its revisions are lower than this
    // one's, so `applyResult` drops them.
    m_history.raiseRevisionTo(floor);
    announceReplaced();
    return outgoing;
}

core::Document DocumentModel::documentForSaving() const {
    core::Document copy = m_history.document();
    core::DocumentSettings settings = copy.settings();
    settings.palette.clear();
    // Only a palette that differs from the built-in one is written; the file stays small and a
    // new program version may add filament colours to the built-in one.
    const auto defaults = filamentPalette();
    bool builtIn = m_palette.size() == static_cast<std::size_t>(defaults.size());
    for (std::size_t i = 0; builtIn && i < m_palette.size(); ++i) {
        builtIn = !m_palette[i].custom && m_palette[i].name.isEmpty() &&
                  m_palette[i].material == core::FilamentMaterial::plaMatte &&
                  m_palette[i].key == defaults[static_cast<int>(i)].first &&
                  m_palette[i].color == defaults[static_cast<int>(i)].second;
    }
    if (!builtIn) {
        for (const PaletteEntry& entry : m_palette) {
            settings.palette.push_back({entry.key.toStdString(),
                                        {static_cast<std::uint8_t>(entry.color.red()),
                                         static_cast<std::uint8_t>(entry.color.green()),
                                         static_cast<std::uint8_t>(entry.color.blue())},
                                        entry.custom,
                                        entry.name.toStdString(),
                                        entry.material});
        }
    }
    // Only the id of the printer goes into the file, never its values (AP-3.1).
    settings.printerId =
        m_printerId == QLatin1String("generic") ? std::string() : m_printerId.toStdString();
    copy.setSettings(settings);
    return copy;
}

std::uint64_t DocumentModel::saveStamp() const noexcept {
    return m_history.document().revision() + m_paletteStamp;
}

void DocumentModel::markChanged() {
    paletteEdited();
}

void DocumentModel::markSaved() {
    m_history.markClean();
    m_paletteDirty = false;
}

void DocumentModel::replaceDocument(core::Document document) {
    m_liveCutTimer.stop();
    // Results of the old document are still on their way; they carry lower revisions than this
    // one and are dropped by `applyResult`.
    document.raiseRevisionTo(m_history.document().revision() + 1);
    m_paletteDirty = false;
    ++m_paletteStamp;
    m_history.reset(std::move(document));
    loadPalette();
    announceReplaced();
}

void DocumentModel::loadPalette() {
    m_palette.clear();
    if (m_history.document().settings().palette.empty()) {
        for (const auto& [key, color] : filamentPalette()) {
            m_palette.push_back({key, color, false});
        }
    } else {
        for (const core::PaletteEntry& entry : m_history.document().settings().palette) {
            m_palette.push_back({toQString(entry.key),
                                 QColor(entry.color.red, entry.color.green, entry.color.blue),
                                 entry.custom, toQString(entry.name), entry.material});
        }
    }
}

void DocumentModel::announceReplaced() {
    m_placing = false;
    m_placingFeature = {};
    m_turnGroup.clear();
    m_workplaneZ = 0.0;
    m_workplaneBody.clear();
    m_currentFeature = {};
    m_currentStep = -1;
    documentChanged();
    emit paletteChanged();
    emit placingChanged();
    emit workplaneChanged();
    emit currentStepChanged();
    emit documentReplaced();
}

bool DocumentModel::restoreVersion(core::Document version, const QString& saved) {
    if (m_history.inTransaction()) {
        return false;
    }
    m_liveCutTimer.stop();
    if (!m_history.execute(core::makeRestoreVersion(
            std::move(version), documentForSaving().settings(), saved.toStdString()))) {
        return false;
    }
    loadPalette();
    announceReplaced();
    return true;
}

template <class Move> bool DocumentModel::travel(Move move) {
    const std::size_t from = m_history.position();
    if (!move()) {
        return false;
    }
    const std::size_t first = std::min(from, m_history.position());
    const std::size_t last = std::max(from, m_history.position());
    const auto steps = m_history.steps();
    const bool replaced =
        std::any_of(steps.begin() + static_cast<std::ptrdiff_t>(first),
                    steps.begin() + static_cast<std::ptrdiff_t>(last),
                    [](const auto& step) { return step.key == "restoreVersion"; });
    if (replaced) {
        loadPalette();
        announceReplaced();
    } else {
        documentChanged();
    }
    return true;
}

void DocumentModel::waitForCalculation() {
    m_engine->waitIdle();
    QCoreApplication::sendPostedEvents(this, 0);
}

void DocumentModel::setNumbers(Numbers* numbers) {
    m_numbers = numbers;
    syncUnit();
}

QString DocumentModel::unit() const {
    return std::abs(m_history.document().settings().defaultUnitMillimetres - 25.4) < 1e-9
               ? QStringLiteral("in")
               : QStringLiteral("mm");
}

void DocumentModel::syncUnit() {
    const QString wanted = unit();
    if (wanted != m_unit) {
        m_unit = wanted;
        emit unitChanged();
    }
    if (m_numbers != nullptr) {
        m_numbers->setUnit(m_unit);
    }
}

std::uint64_t DocumentModel::meshKey(const core::BodyResult& body) noexcept {
    return body.token * 256U + body.outputIndex;
}

void DocumentModel::requestRecompute() {
    setCalculating(true);
    m_askedRevision = m_history.document().revision();
    // Steps that take long have a quick, coarse way for the moments of a drag.
    const auto& steps = m_history.document().features();
    m_draftAsked =
        m_dragging && std::any_of(steps.begin(), steps.end(), [this](const core::Feature& step) {
            const core::FeatureType* type = m_registry.find(step.type);
            return type != nullptr && !step.suppressed && type->draftable();
        });
    m_engine->request(m_history.document(), m_draftAsked);
}

void DocumentModel::setCalculating(bool calculating) {
    if (m_calculating != calculating) {
        m_calculating = calculating;
        emit calculatingChanged();
    }
}

// Worker thread.
void DocumentModel::onEngineEvent(const core::RecomputeEvent& event) {
    if (event.type != core::RecomputeEventType::finished || !event.result) {
        return;
    }
    // Tessellate here, not on the interface thread (rule 9). Bodies that did not change keep
    // their mesh from the last time. The lock is held only to look and to store, never while the
    // kernel works: the interface thread reads the meshes and must not wait for a long mesh.
    for (const auto& [id, body] : event.result->bodies) {
        const std::uint64_t key = meshKey(body);
        {
            const std::lock_guard lock(m_meshMutex);
            if (m_meshes.contains(key)) {
                continue;
            }
        }
        if (body.isFree()) {
            // A free-form body (a mesh): shown as it is, no exact points to catch on.
            if (m_meshKernel == nullptr) {
                qWarning() << "a free-form body cannot be shown: no mesh kernel";
                continue;
            }
            try {
                auto mesh =
                    std::make_shared<const geo::TriangleMesh>(m_meshKernel->tessellate(body.mesh));
                const std::lock_guard lock(m_meshMutex);
                m_meshes.emplace(key, std::move(mesh));
            } catch (const geo::GeometryError& error) {
                qWarning() << "a free-form body could not be shown:" << error.what();
            }
            continue;
        }
        try {
            // The basic mesh; a big body gets a coarser one (render::kRelativeChord).
            const geo::TessellationParams params =
                render::tessellationForDetail(0, m_kernel->bounds(body.solid).diagonal());
            auto mesh =
                std::make_shared<const geo::TriangleMesh>(m_kernel->tessellate(body.solid, params));
            // The exact points to catch on (pflege P7), worked out next to the mesh. When they
            // fail, the mesh still stands: the drag then catches on the points of the mesh.
            std::shared_ptr<const std::vector<geo::SnapPointGal>> snaps;
            try {
                snaps = std::make_shared<const std::vector<geo::SnapPointGal>>(
                    m_kernel->snapPoints(body.solid));
            } catch (const geo::GeometryError& error) {
                qWarning() << "the snap points of a body could not be worked out:" << error.what();
            }
            const std::lock_guard lock(m_meshMutex);
            m_meshes.emplace(key, std::move(mesh));
            if (snaps) {
                m_snapPoints.emplace(key, std::move(snaps));
            }
        } catch (const geo::GeometryError& error) {
            qWarning() << "a body could not be tessellated:" << error.what();
        }
    }
    QMetaObject::invokeMethod(
        this, [this, result = event.result] { applyResult(result); }, Qt::QueuedConnection);
}

// Interface thread.
void DocumentModel::applyResult(std::shared_ptr<const core::RecomputeResult> result) {
    if (m_result && result->revision < m_result->revision) {
        return;
    }
    if (result->draft && !m_draftAsked) {
        return; // the drag is over, the full result is on its way
    }
    const bool roughBefore = rough();
    m_result = std::move(result);
    if (rough() != roughBefore) {
        emit roughChanged();
    }
    m_cutCache.learn(*m_result); // large meshes are not read from their files again for the cuts
    if (repairing()) {           // the problem is gone (or the step): nothing left to pick
        const core::FeatureState* state = m_result->state(m_repairFeature);
        if (state == nullptr || !state->issue ||
            state->issue->code != core::FeatureIssueCode::referenceNeedsHelp) {
            cancelRepair();
        }
    }
    // References that were found again with a new look are refreshed in the document (no undo
    // step, ADR-0003); the changed document is calculated once more.
    if (m_history.mendRefs(*m_result) > 0) {
        requestRecompute();
    }
    {
        std::set<std::uint64_t> alive;
        for (const auto& [id, body] : m_result->bodies) {
            alive.insert(meshKey(body));
        }
        const std::lock_guard lock(m_meshMutex);
        // The worker makes the mesh of a newer result before this one is applied here (changes
        // come faster than they are shown, e.g. while a handle is dragged). Its mesh must not be
        // swept away as "not in this result": that left the body out of the view and let go of
        // the selection. So the newest meshes that are not part of this result stay; only older
        // ones go (the keys grow with time).
        // Large ones are few: together they are not to take more memory than this.
        constexpr std::size_t kKeptNewer = 24;
        constexpr std::size_t kKeptCorners = 12'000'000;
        std::vector<std::uint64_t> others;
        for (const auto& [key, mesh] : m_meshes) {
            if (!alive.contains(key)) {
                others.push_back(key);
            }
        }
        std::size_t kept = 0;
        std::size_t corners = 0;
        while (kept < std::min(kKeptNewer, others.size())) { // `others` is ascending
            corners += m_meshes.at(others[others.size() - 1 - kept])->indices.size();
            if (kept > 0 && corners > kKeptCorners) {
                break;
            }
            ++kept;
        }
        for (std::size_t i = 0; i + kept < others.size(); ++i) {
            m_meshes.erase(others[i]);
            m_snapPoints.erase(others[i]);
        }
        // Finer meshes of bodies that changed are gone; new bodies get theirs again below.
        for (auto it = m_detailMeshes.begin(); it != m_detailMeshes.end();) {
            it = alive.contains(it->first) ? std::next(it) : m_detailMeshes.erase(it);
        }
        std::erase_if(m_exportNets,
                      [&alive](const auto& net) { return !alive.contains(net.second.shape); });
    }
    if (m_numbers != nullptr) {
        m_numbers->setNamedMeasures(namedMeasureValues());
    }
    syncUnit();
    {
        auto names = std::make_shared<ElementNameMap>();
        const std::lock_guard lock(m_meshMutex);
        for (const auto& [id, body] : m_result->bodies) {
            const auto mesh = m_meshes.find(meshKey(body));
            if (mesh != m_meshes.end()) {
                names->emplace(id, core::ElementNames::build(body.faces, *mesh->second));
            }
        }
        m_elementNames = std::move(names);
    }
    rebuildLists();
    rebuildScene();
    emit elementsChanged();
    setCalculating(false);
    if (m_detailLevel > 0) {
        m_detailTimer.start(); // new or changed bodies get their fine mesh in the background
    }
}

bool DocumentModel::hasLithophane() const {
    const auto& steps = m_history.document().features();
    return std::any_of(steps.begin(), steps.end(), isLithophaneStep);
}

void DocumentModel::rebuildScene() {
    auto scene = std::make_shared<render::RenderScene>();
    if (m_result) {
        // While a new place for a part is chosen, the body it goes on is in view as it was before
        // the part was joined with it, instead of everything made of it.
        std::optional<core::BodyId> bare;
        std::set<std::string> madeOfIt;
        if (repairsDock()) {
            const core::Feature* dock = m_history.document().findFeature(m_repairFeature);
            bare = dock->inputs.size() > 1 ? std::optional(dock->inputs[1]) : std::nullopt;
            for (auto at = bare; at;) {
                const auto consumer = m_history.document().consumerOf(*at);
                const core::Feature* step =
                    consumer ? m_history.document().findFeature(*consumer) : nullptr;
                at.reset();
                for (const core::BodyId& made :
                     step != nullptr ? step->outputs : std::vector<core::BodyId>{}) {
                    madeOfIt.insert(made.value);
                    at = made;
                }
            }
        }
        const std::lock_guard lock(m_meshMutex);
        m_shownMeshes->begin();
        for (const core::Body& body : m_history.document().bodies()) {
            const auto made = m_result->bodies.find(body.id);
            BodyPart part = partOf(m_history.document(), m_result.get(), body);
            if (bare == body.id) {
                part = {};
            } else if (madeOfIt.contains(body.id.value)) {
                continue;
            }
            if (!body.visible || made == m_result->bodies.end() || part.consumed) {
                continue;
            }
            const std::uint64_t key = meshKey(made->second);
            const auto mesh = m_meshes.find(key);
            if (mesh == m_meshes.end()) {
                continue;
            }
            render::RenderBody drawn;
            drawn.id = body.id.value;
            drawn.shapeVersion = key;
            if (const auto snaps = m_snapPoints.find(key); snaps != m_snapPoints.end()) {
                drawn.snapPoints = snaps->second;
            }
            // The finer mesh of the current zoom if it is ready, otherwise the basic one.
            const auto fine = m_detailMeshes.find(key);
            if (fine != m_detailMeshes.end()) {
                drawn.mesh = fine->second;
                drawn.meshVersion = key * 16 + static_cast<std::uint64_t>(m_shownDetailLevel);
            } else {
                drawn.mesh = mesh->second;
                drawn.meshVersion = key * 16;
            }
            // The triangles of the export, but never those of a shape that is no more.
            if (const auto net = m_exportNets.find(body.id);
                net != m_exportNets.end() && net->second.shape == key) {
                drawn.mesh = net->second.mesh;
                drawn.meshVersion = key * 16 + (m_netSerial << 48U);
                drawn.net = net->second.lines;
                drawn.netPale = m_netsPale;
            }
            drawn.color = QColor(body.color.red, body.color.green, body.color.blue);
            for (const auto& [face, color] : faceColorsByNumber(body)) {
                drawn.faceColors[face] = QColor(color.red, color.green, color.blue);
                const PaletteEntry* filament = filamentOf(drawn.faceColors[face]);
                if (filament != nullptr && filament->material != core::FilamentMaterial::plaMatte) {
                    drawn.faceMaterials[face] = filament->material;
                }
            }
            if (const PaletteEntry* filament = filamentOf(drawn.color)) {
                drawn.material = filament->material;
            }
            drawn.tool = body.hole || part.toolGhost;
            drawn.lithophane =
                made->second.isFree() && comesFromLithophane(m_history.document(), body);
            if (body.hole || part.toolGhost) {
                drawn.color.setAlpha(kHoleAlpha); // a ghost: it is a tool, not a part
            } else if (!m_activeSketch.empty()) {
                drawn.color.setAlpha(kPaleAlpha); // pale while a sketch is drawn
            }
            if (part.toolGhost) { // where its cut is now
                if (const core::ShownPlace place = shownPlace(body.id); place.moved()) {
                    m_shownMeshes->put(drawn, place.move);
                }
            }
            scene->bodies.push_back(std::move(drawn));
        }
        m_shownMeshes->end();
        // What a step could not make: red and see-through next to the last good result.
        for (const core::FeatureState& state : m_result->features) {
            if (state.failedPreview == nullptr || state.status != core::FeatureStatus::error) {
                continue;
            }
            render::RenderBody failed;
            failed.id = "failed:" + state.id.value;
            failed.mesh = state.failedPreview;
            failed.meshVersion = reinterpret_cast<std::uintptr_t>(state.failedPreview.get());
            failed.color = QColor(226, 85, 85, kHoleAlpha);
            failed.tool = true;
            scene->bodies.push_back(std::move(failed));
        }
    }
    scene->bed.sizeX = static_cast<float>(bedX());
    scene->bed.sizeY = static_cast<float>(bedY());
    scene->bed.height = static_cast<float>(bedZ());
    m_scene = scene;
    emit sceneReady(m_scene);
}

void DocumentModel::rebuildLists() {
    // Recipe
    QVariantList recipe;
    const auto& features = m_history.document().features();
    for (std::size_t i = 0; i < features.size(); ++i) {
        const core::Feature& feature = features[i];
        const core::FeatureState* state = m_result ? m_result->state(feature.id) : nullptr;
        QVariantMap entry;
        entry[QStringLiteral("index")] = static_cast<int>(i);
        entry[QStringLiteral("id")] = toQString(feature.id.value);
        entry[QStringLiteral("active")] = !m_activeSketch.empty() && feature.id == m_activeSketch;
        entry[QStringLiteral("type")] = toQString(feature.type);
        entry[QStringLiteral("label")] = toQString(feature.label);
        entry[QStringLiteral("suppressed")] = feature.suppressed;
        const bool beyond = i >= static_cast<std::size_t>(std::max(marker(), 0)) && marker() >= 0;
        entry[QStringLiteral("state")] = feature.suppressed ? QStringLiteral("off")
                                         : beyond           ? QStringLiteral("pending")
                                                            : stateName(state);
        // The helper plane a sketch, split or mirror lies on (AP-2.12c): its place in the recipe
        // (1-based), 0 when it is gone, -1 when the step lies on no helper plane.
        int helperAt = -1;
        if (const core::PersistentRef* named = core::datumRefOf(feature)) {
            helperAt = 0;
            for (std::size_t earlier = 0; earlier < i; ++earlier) {
                if (core::namesDatumOf(*named, features[earlier])) {
                    helperAt = static_cast<int>(earlier) + 1;
                }
            }
        }
        entry[QStringLiteral("helperPlane")] = helperAt;
        const core::StepGroup* group = m_history.document().groupOf(feature.id);
        entry[QStringLiteral("group")] = group != nullptr ? toQString(group->id.value) : QString();
        describeDock(feature, entry);
        QVariantList values;
        if (state != nullptr && state->description) {
            for (const core::Quantity& value : state->description->values) {
                values.push_back(value.value);
            }
        }
        entry[QStringLiteral("values")] = values;
        entry[QStringLiteral("onFace")] = feature.type == "heightmap" && !feature.inputs.empty();
        QVariantMap words; // typed words of the step (text, font) for its sentence
        for (const auto& [name, text] : feature.texts) {
            words[toQString(name)] = toQString(text);
        }
        entry[QStringLiteral("texts")] = words;
        if ((feature.type == "emboss" || isMotif(feature)) && state != nullptr) {
            const geo::Point3d out = inkPlaceIn(state->params).out;
            entry[QStringLiteral("onCurve")] = std::hypot(out.x, out.y, out.z) > 0.5;
        }
        if (state != nullptr && state->hint) {
            QVariantMap hint;
            hint[QStringLiteral("code")] = QString::fromLatin1(issueCodeName(state->hint->code));
            QVariantMap numbers;
            for (const auto& [name, value] : state->hint->numbers) {
                numbers[toQString(name)] = value;
            }
            hint[QStringLiteral("numbers")] = numbers;
            if (const auto& at = state->hint->where) {
                hint[QStringLiteral("where")] = QVariantMap{{QStringLiteral("x"), at->x},
                                                            {QStringLiteral("y"), at->y},
                                                            {QStringLiteral("z"), at->z}};
            }
            const auto file = feature.texts.find("asset"); // a logo instead of words
            hint[QStringLiteral("logo")] = file != feature.texts.end() && !file->second.empty();
            entry[QStringLiteral("hint")] = hint;
        }
        if (state != nullptr && state->issue) {
            QVariantMap problem;
            problem[QStringLiteral("code")] =
                QString::fromLatin1(issueCodeName(state->issue->code));
            problem[QStringLiteral("field")] = toQString(state->issue->subject);
            if (state->issue->code == core::FeatureIssueCode::referenceNeedsHelp) {
                problem[QStringLiteral("reason")] = helpReasonName(state->issue->helpReason);
                // The recipe number (1-based) of the step that used the element up.
                for (std::size_t at = 0; at < features.size(); ++at) {
                    if (features[at].id == state->issue->consumedBy) {
                        problem[QStringLiteral("step")] = static_cast<int>(at) + 1;
                    }
                }
                problem[QStringLiteral("kind")] =
                    entry[QStringLiteral("dockOn")] == QLatin1String("tip") ? QStringLiteral("tip")
                    : state->issue->refKind == core::ElementKind::edge      ? QStringLiteral("edge")
                                                                       : QStringLiteral("face");
            }
            QVariantMap numbers;
            for (const auto& [name, value] : state->issue->numbers) {
                numbers[toQString(name)] = value;
            }
            problem[QStringLiteral("numbers")] = numbers;
            if (state->issue->where) {
                problem[QStringLiteral("where")] =
                    QVariantMap{{QStringLiteral("x"), state->issue->where->x},
                                {QStringLiteral("y"), state->issue->where->y},
                                {QStringLiteral("z"), state->issue->where->z}};
            }
            QStringList elements;
            for (const std::string& name : state->issue->elements) {
                elements.push_back(toQString(name));
            }
            problem[QStringLiteral("elements")] = elements;
            problem[QStringLiteral("preview")] = state->failedPreview != nullptr;
            if (state->issue->expression) {
                problem[QStringLiteral("detail")] =
                    QString::fromLatin1(expressionCodeName(state->issue->expression->code));
                problem[QStringLiteral("subject")] = toQString(state->issue->expression->subject);
            }
            entry[QStringLiteral("problem")] = problem;
        }
        recipe.push_back(entry);
    }
    m_recipe = recipe;

    // Bodies
    QVariantList bodies;
    std::map<std::string, int> counted;
    // A result of combining keeps the name of the body it started as ("Box 1"), also its type
    // and number: a small symbol behind the name says it was cut (ADR-0011).
    struct Origin {
        std::string type;
        int number = 0;
        int part = 0; ///< 1, 2 ...: which part of a split it is (0 = not a part)
    };
    std::map<std::string, Origin> origin; // body id -> what it started as
    int index = 0;
    for (const core::Body& body : m_history.document().bodies()) {
        const core::Feature* maker = m_history.document().findFeature(body.createdBy);
        std::string type = maker != nullptr ? maker->type : std::string();
        int number = 0;
        int partNumber = 0;
        std::string name = body.name;
        const bool continues =
            maker != nullptr &&
            (type == "combine" || type == "place" || type == core::kDockType || type == "split" ||
             type == "fillet" || type == "chamfer" || type == "pushFace" || type == "stretch" ||
             type == "removeFaces" || type == "offsetFaces" || type == "tiltFace" ||
             type == "hole" || type == "thread" || type == "fit" || type == "shell" ||
             type == "draft" || type == "pattern" || type == "mirror" || type == "kaleidoscope" ||
             type == "perforate" || type == "knurl" || type == "deform" || type == "texture" ||
             type == "heightmap" || type == "emboss" || type == "motif" ||
             type == "smoothCombine") &&
            !maker->inputs.empty() && origin.contains(maker->inputs.front().value);
        if (continues) {
            // A kaleidoscope has a result for each of its bodies; the others go on from the first.
            core::BodyId from = maker->inputs.front();
            if (maker->type == "kaleidoscope") {
                const auto at = std::find(maker->outputs.begin(), maker->outputs.end(), body.id);
                const auto place = static_cast<std::size_t>(at - maker->outputs.begin());
                if (place < maker->inputs.size() && origin.contains(maker->inputs[place].value)) {
                    from = maker->inputs[place];
                }
            }
            const Origin started = origin.at(from.value);
            type = started.type;
            number = started.number;
            partNumber = started.part;
            if (maker->type == "split" || (maker->type == "mirror" && maker->outputs.size() == 2)) {
                const auto at = std::find(maker->outputs.begin(), maker->outputs.end(), body.id);
                partNumber = static_cast<int>(at - maker->outputs.begin()) + 1;
            }
            const core::Body* first = m_history.document().findBody(from);
            if (name.empty() && first != nullptr) {
                name = first->name;
            }
        } else {
            const auto at = maker != nullptr
                                ? std::find(maker->outputs.begin(), maker->outputs.end(), body.id)
                                : std::vector<core::BodyId>::const_iterator{};
            if (maker != nullptr && maker->outputs.size() > 1 && at != maker->outputs.end()) {
                // A box and its lid: "Box with lid 1, part 1" and "part 2".
                partNumber = static_cast<int>(at - maker->outputs.begin()) + 1;
                number = partNumber == 1 ? ++counted[type] : counted[type];
            } else {
                number = ++counted[type];
            }
        }
        origin[body.id.value] = {type, number, partNumber};
        QVariantMap entry;
        entry[QStringLiteral("index")] = index++;
        entry[QStringLiteral("type")] = toQString(type);
        entry[QStringLiteral("number")] = number;
        entry[QStringLiteral("part")] = partNumber; // "Box 1, part 2" after a split
        entry[QStringLiteral("name")] = toQString(name);
        entry[QStringLiteral("color")] =
            QColor(body.color.red, body.color.green, body.color.blue).name();
        entry[QStringLiteral("visible")] = body.visible;
        entry[QStringLiteral("hole")] = body.hole;
        const BodyPart part = partOf(m_history.document(), m_result.get(), body);
        // What a step behind the time marker would make is not there: not listed either.
        const auto madeAt = m_history.document().indexOf(body.createdBy);
        const core::Feature* madeBy = m_history.document().findFeature(body.createdBy);
        const bool beyond =
            (marker() >= 0 && madeAt && *madeAt >= static_cast<std::size_t>(marker())) ||
            (madeBy != nullptr && madeBy->suppressed); // a hidden step makes nothing either
        entry[QStringLiteral("beyond")] = beyond;
        entry[QStringLiteral("consumed")] = part.consumed || beyond; // part of a result: not listed
        entry[QStringLiteral("cut")] = part.cut;
        const auto shape =
            m_result ? m_result->bodies.find(body.id) : decltype(m_result->bodies.end()){};
        const bool free = m_result && shape != m_result->bodies.end() && shape->second.isFree();
        entry[QStringLiteral("freeForm")] = free;
        entry[QStringLiteral("freeFormSince")] =
            free ? freeFormSince(m_history.document(), *m_result, body) : 0;
        bodies.push_back(entry);
    }
    // A part that was split again gives parts with the same number: count them through.
    std::map<std::tuple<QString, int, QString>, std::vector<qsizetype>> parted;
    for (qsizetype i = 0; i < bodies.size(); ++i) {
        const QVariantMap entry = bodies[i].toMap();
        if (entry[QStringLiteral("part")].toInt() > 0 &&
            !entry[QStringLiteral("consumed")].toBool()) {
            parted[{entry[QStringLiteral("type")].toString(),
                    entry[QStringLiteral("number")].toInt(),
                    entry[QStringLiteral("name")].toString()}]
                .push_back(i);
        }
    }
    for (const auto& [origins, places] : parted) {
        std::set<int> numbers;
        for (const qsizetype i : places) {
            numbers.insert(bodies[i].toMap()[QStringLiteral("part")].toInt());
        }
        if (numbers.size() == places.size()) {
            continue;
        }
        int next = 0;
        for (const qsizetype i : places) {
            QVariantMap entry = bodies[i].toMap();
            entry[QStringLiteral("part")] = ++next;
            bodies[i] = entry;
        }
    }
    m_bodies = bodies;

    // The chosen step is followed by its id: undo may remove or add steps before it.
    const int stepNow = m_currentFeature.empty() ? -1 : stepIndexOf(m_currentFeature);
    if (stepNow < 0) {
        m_currentFeature = {};
    }
    if (stepNow != m_currentStep) {
        m_currentStep = stepNow;
        emit currentStepChanged();
    }
    m_stepValues = buildStepValues();
    m_stepTexts = buildStepTexts();
    m_stepHandles = shownHandles(buildStepHandles());
    rebuildMeasures();

    emit recipeChanged();
    emit bodiesChanged();
    emit stepValuesChanged();
}

namespace {
// An extrude step whose reach is "through everything" or "up to a face": its typed distance
// does not act (the way is worked out), so neither the arrow nor the field is offered.
bool pullIgnoresDistance(const core::Feature& feature) {
    const auto found = feature.texts.find("extent");
    return found != feature.texts.end() &&
           (found->second == "throughAll" || found->second == "toFace");
}
} // namespace

// Where a value of a pattern step is shown: the count, the distance (a row) or the angle (a circle)
// as sizes, the middle of the circle's axis as a place; the way is chosen with buttons instead.
static QString patternGroup(const core::Feature& step, const std::string& name) {
    const auto mode = step.texts.find("mode");
    const bool circle = mode != step.texts.end() && mode->second == "circular";
    const bool grid = mode != step.texts.end() && mode->second == "grid";
    if (name == "count") {
        return QStringLiteral("size");
    }
    if (name == "countB" || name == "spacingB") {
        return grid ? QStringLiteral("size") : QStringLiteral("hidden");
    }
    if (name == "spacing") {
        return circle ? QStringLiteral("hidden") : QStringLiteral("size");
    }
    if (name == "total") {
        return circle ? QStringLiteral("size") : QStringLiteral("hidden");
    }
    if (name == "axisX" || name == "axisY" || name == "axisZ") {
        return circle ? QStringLiteral("position") : QStringLiteral("hidden");
    }
    return QStringLiteral("hidden");
}

// What stands for a logo while its room is looked for: its box, so that the interface does not wait
// for a drawing with many curves.
std::shared_ptr<const geo::LogoDrawing> boxAround(double ratio) {
    const double x = 50.0;
    const double y = 50.0 * std::clamp(ratio, 1e-3, 1e3);
    const geo::Point2d corners[] = {{-x, -y}, {x, -y}, {x, y}, {-x, y}};
    geo::LogoShape box;
    std::vector<geo::LogoSegment>& loop = box.loops.emplace_back();
    for (std::size_t i = 0; i < 4; ++i) {
        loop.push_back({geo::LogoSegment::Kind::line, {corners[i], corners[(i + 1) % 4]}});
    }
    auto drawing = std::make_shared<geo::LogoDrawing>();
    drawing->shapes.push_back(std::move(box));
    return drawing;
}

// Set when the step is made, or only for letters while the step has a logo.
bool embossHides(const core::Feature& feature, const std::string& name) {
    const auto file = feature.texts.find("asset");
    const bool logo = file != feature.texts.end() && !file->second.empty();
    return name == "nozzle" || name == "around" || name == "upright" || name.starts_with("spot") ||
           (logo && (name == "textBend" || name == "letterSpacing" || name == "lineSpacing"));
}

// Of a motif only what its kind has: its place on a face or in space, a height for each layer.
bool motifHides(const core::Feature& feature, const core::FeatureState* state,
                const std::string& name) {
    const auto word = feature.texts.find("mode");
    const features::MotifMode mode =
        word != feature.texts.end()
            ? features::motifModeFrom(word->second).value_or(features::MotifMode::raised)
            : features::MotifMode::raised;
    if (name.starts_with("layer")) {
        const auto layers = state != nullptr ? state->params.find("derived.layers")
                                             : core::ResolvedParams::const_iterator();
        return mode == features::MotifMode::through || state == nullptr ||
               layers == state->params.end() ||
               QString::fromStdString(name.substr(5)).toInt() > layers->second.value;
    }
    const bool alone = mode == features::MotifMode::body;
    if (name == "u" || name == "v" || name == "angle") {
        return alone;
    }
    if (name == "x" || name == "y" || name == "z" || name.starts_with("rot")) {
        return !alone;
    }
    return name == "around" || name == "upright" || name == "mirror" || name.starts_with("spot");
}

// The width of a cylinder follows from its radius, and a flat relief has no radius.
bool heightmapHides(const core::Feature& step, const std::string& name) {
    if (!step.inputs.empty()) { // on a face it is flat, and sunk in only its depth counts
        const auto side = step.texts.find("side");
        const bool engraved = side != step.texts.end() && side->second == "engraved";
        return name == "radius" || (engraved && (name == "minThickness" || name == "frameWidth"));
    }
    const auto word = step.texts.find("shape");
    const std::string shape = word != step.texts.end() ? word->second : "flat";
    return (name == "width" && shape == "cylinder") || (name == "radius" && shape == "flat");
}

// Where a value of a mirror step is shown: only the place of the plane along its axis, as a size;
// the rest (the other two places, the direction) is set by the buttons and hidden.
static QString mirrorGroup(const core::Feature& step, const core::FeatureState* state,
                           const std::string& name) {
    const auto number = [&](const char* key) {
        if (state != nullptr) {
            const auto found = state->params.find(key);
            if (found != state->params.end()) {
                return found->second.value;
            }
        }
        const auto given = step.params.find(key);
        return given == step.params.end()
                   ? 0.0
                   : core::evaluateExpression(given->second.expression, core::QuantityKind::plain)
                         .value_or(0.0);
    };
    const double n[3] = {number("normalX"), number("normalY"), number("normalZ")};
    int axis = 0;
    for (int i = 1; i < 3; ++i) {
        axis = std::abs(n[i]) > std::abs(n[axis]) ? i : axis;
    }
    static const char* planes[3] = {"planeX", "planeY", "planeZ"};
    return name == planes[axis] ? QStringLiteral("size") : QStringLiteral("hidden");
}

namespace {
// A split step that joins its parts shows the numbers of the connectors (AP-3.7).
bool connectorShown(const core::Feature& feature) {
    const auto found = feature.texts.find("connector");
    return found != feature.texts.end() && found->second != "none";
}
} // namespace
// Which numbers of a helper plane are shown: those of its mode (offset: the distance, angle: the
// angle, threePoints: the nine coordinates, midPlane: none).
static QString helperGroup(const core::Feature& step, const std::string& name) {
    const auto word = step.texts.find("mode");
    const std::string mode = word == step.texts.end() ? "offset" : word->second;
    if (step.type == "helperPoint") {
        return mode == "coordinates" ? QStringLiteral("size") : QStringLiteral("hidden");
    }
    if (step.type == "helperAxis") {
        return mode == "twoPoints" ? QStringLiteral("size") : QStringLiteral("hidden");
    }
    const bool shown = (mode == "offset" && name == "distance") ||
                       ((mode == "angle" || mode == "tangent") && name == "angle") ||
                       (mode == "threePoints" && name.size() == 3 && name[0] == 'p');
    return shown ? QStringLiteral("size") : QStringLiteral("hidden");
}

namespace {

// Values of a pattern of openings that have no effect now: the depth when it goes through the
// wall, the random number when nothing is random; the thinnest bar is the printer's business.
bool openingsHide(const core::Feature& feature, const std::string& name) {
    const auto is = [&feature](const char* field, const char* word) {
        const auto found = feature.texts.find(field);
        return found != feature.texts.end() && found->second == word;
    };
    return name == "minWeb" || (name == "depth" && !is("cutThrough", "depth")) ||
           (name == "seed" && !is("pattern", "voronoi"));
}

// Values of a surface structure that have no effect now.
bool textureHides(const core::Feature& feature, const std::string& name) {
    const auto word = feature.texts.find("textureStyle");
    const auto style = features::parseTextureStyle(word != feature.texts.end() ? word->second : "");
    return style && ((name == "direction" && !geo::textureHasDirection(*style)) ||
                     (name == "seed" && !geo::textureIsRandom(*style)));
}

} // namespace

// Which numbers of a deform step are shown: those of its kind (AP-4.3).
static QString deformGroup(const core::Feature& step, const std::string& name) {
    const auto word = [&step](const char* key, const char* fallback) {
        const auto found = step.texts.find(key);
        return found == step.texts.end() ? std::string(fallback) : found->second;
    };
    const std::string kind = word("kind", "twist");
    bool shown = false;
    if (kind == "twist") {
        shown = name == (word("twistBy", "total") == "perLength" ? "twistRate" : "twist");
    } else if (kind == "bend" || kind == "taper") {
        shown = name.starts_with(kind);
    } else if (kind == "waves") {
        shown = name.starts_with("wave");
    } else if (kind == "bumps") {
        shown = name.starts_with("bump") || name == "seed";
    } else if (kind == "sphere") {
        shown = name == "roundness";
    } else if (kind == "lowPoly") {
        shown = name == "facets";
    } else if (kind == "distort") {
        shown = name.starts_with("stretch");
    }
    if (name == "pointSpacing") {
        shown = kind != "lowPoly" && kind != "distort";
    }
    return shown ? QStringLiteral("size") : QStringLiteral("hidden");
}

QVariantList DocumentModel::buildStepValues() const {
    QVariantList values;
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return values;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureType* type = m_registry.find(feature.type);
    if (type == nullptr) {
        return values;
    }
    const core::FeatureState* state = m_result ? m_result->state(feature.id) : nullptr;
    // A pull up to a face or through the body has no distance of its own to type (AP-2.3).
    const bool noDistance = feature.type == "extrude" && pullIgnoresDistance(feature);
    // A sketch or mirror on a helper plane (AP-2.12c) takes its place from that plane: its own
    // numbers for the place have no effect and are not shown.
    const bool placed =
        core::datumRefOf(feature) != nullptr && feature.type != "split" && feature.type != "draft";
    for (const core::ParamSpec& spec : type->parameters()) {
        // A relief has either a place of its own or one on a face, never both.
        if (feature.type == "heightmap") {
            const bool onFace = spec.name == "u" || spec.name == "v" || spec.name == "turn";
            const bool free = spec.name == "x" || spec.name == "y" || spec.name == "z" ||
                              spec.name.starts_with("rot");
            if (feature.inputs.empty() ? onFace : free) {
                continue;
            }
        }
        const auto given = feature.params.find(spec.name);
        const std::string& text =
            given != feature.params.end() ? given->second.expression : spec.defaultExpression;
        // The numbers of a draft's neutral plane are not for typing: the plane is chosen in the
        // panel (AP-2.6b).
        QVariantMap entry;
        entry[QStringLiteral("name")] = toQString(spec.name);
        entry[QStringLiteral("labelName")] = toQString(valueLabelName(feature, spec.name));
        const bool turn = spec.name == "rotX" || spec.name == "rotY" || spec.name == "rotZ";
        entry[QStringLiteral("group")] =
            placed || (feature.type == "draft" && spec.name != "angle") ? QStringLiteral("hidden")
            : (spec.name == "x" || spec.name == "y" || spec.name == "z")
                ? QStringLiteral("position")
            : turn                                ? QStringLiteral("rotation")
            : spec.name == "through"              ? QStringLiteral("through")
            : spec.name == "axis"                 ? QStringLiteral("axis")
            : spec.name == "position"             ? QStringLiteral("cut")
            : isInternalValue(feature, spec.name) ? QStringLiteral("hidden")
            : (feature.type == "split" && !connectorShown(feature) &&
               (spec.name.rfind("peg", 0) == 0 || spec.name == "clearance"))
                ? QStringLiteral("hidden")
            : feature.type == "perforate" && openingsHide(feature, spec.name)
                ? QStringLiteral("hidden")
            : feature.type == "emboss" && embossHides(feature, spec.name) ? QStringLiteral("hidden")
            : isMotif(feature) && motifHides(feature, state, spec.name)   ? QStringLiteral("hidden")
            : feature.type == "texture" && textureHides(feature, spec.name)
                ? QStringLiteral("hidden")
            : feature.type == "pattern" ? patternGroup(feature, spec.name)
            : feature.type == "mirror"  ? mirrorGroup(feature, state, spec.name)
            : feature.type == "kaleidoscope"
                ? (spec.name == "count"               ? QStringLiteral("size")
                   : spec.name.rfind("axisD", 0) == 0 ? QStringLiteral("hidden")
                                                      : QStringLiteral("position"))
            : (feature.type == "shell" && spec.name == "wallThickness" &&
               feature.refs.find("wallFaces") == feature.refs.end())
                ? QStringLiteral("hidden")
            : (feature.type == "shell" && spec.name == "wallThickness" &&
               feature.refs.at("wallFaces").empty())
                ? QStringLiteral("hidden")
            : feature.type == "heightmap" && (spec.name == "contrast" || spec.name == "gamma")
                ? QStringLiteral("tone")
            : feature.type == "heightmap" && heightmapHides(feature, spec.name)
                ? QStringLiteral("hidden")
            : feature.type == "deform" ? deformGroup(feature, spec.name)
            : feature.type == "smoothCombine" && spec.name == "softness" ? QStringLiteral("soft")
            : (feature.type == "smoothCombine" || feature.type == "cookieCutter") &&
                    spec.name == "nozzle"
                ? QStringLiteral("hidden")
            : feature.type == "cookieCutter" && (spec.name == "holes" || spec.name == "sharpen")
                ? QStringLiteral("switch")
            : feature.type == "helperPlane" || feature.type == "helperPoint" ||
                    feature.type == "helperAxis"
                ? helperGroup(feature, spec.name)
            : (noDistance && spec.name == "distance") ? QStringLiteral("hidden")
                                                      : QStringLiteral("size");
        // The coloured letter in front of a place or a turn: x, y, z (empty for sizes).
        const bool patternPlace = (feature.type == "pattern" || feature.type == "kaleidoscope") &&
                                  spec.name.rfind("axis", 0) == 0 && spec.name.size() == 5;
        entry[QStringLiteral("axis")] = turn ? toQString(spec.name.substr(3, 1)).toLower()
                                        : (spec.name == "x" || spec.name == "y" || spec.name == "z")
                                            ? toQString(spec.name)
                                        : patternPlace ? toQString(spec.name.substr(4, 1)).toLower()
                                                       : QString();
        entry[QStringLiteral("expression")] = isPlainNumber(text) ? QString() : toQString(text);
        double number = 0.0;
        bool error = true;
        if (state != nullptr) {
            const auto found = state->params.find(spec.name);
            if (found != state->params.end()) {
                number = found->second.value;
                error = false;
            }
        }
        if (error && isPlainNumber(text)) {
            // Not calculated yet (or the step failed before this value): show what was typed.
            number = core::evaluateExpression(text, spec.kind).value_or(0.0);
        }
        entry[QStringLiteral("value")] = number;
        entry[QStringLiteral("error")] = error && !isPlainNumber(text);
        entry[QStringLiteral("kind")] =
            spec.kind == core::QuantityKind::angle   ? QStringLiteral("angle")
            : spec.kind == core::QuantityKind::plain ? QStringLiteral("plain") // a count: no unit
                                                     : QStringLiteral("length");
        entry[QStringLiteral("advanced")] = spec.advanced;
        values.push_back(entry);
    }
    return values;
}

QVariantList DocumentModel::buildStepTexts() const {
    QVariantList texts;
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return texts;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureType* type = m_registry.find(feature.type);
    if (type == nullptr) {
        return texts;
    }
    for (const core::TextFieldSpec& spec : type->texts()) {
        if (feature.type == "heightmap" && spec.name == "side" && feature.inputs.empty()) {
            continue; // a relief of its own has no face to be raised from
        }
        const auto given = feature.texts.find(spec.name);
        QVariantMap entry;
        entry[QStringLiteral("name")] = toQString(spec.name);
        entry[QStringLiteral("value")] =
            toQString(given != feature.texts.end() ? given->second : spec.defaultValue);
        // `mode` and `auto` are the program's business (combine steps), `keepTools` a switch.
        entry[QStringLiteral("kind")] =
            spec.name == "font"                                ? QStringLiteral("font")
            : spec.name == "style"                             ? QStringLiteral("style")
            : spec.name == "asset" && feature.type == "emboss" ? QStringLiteral("file")
            : spec.name == "keepTools" || spec.name == "fuzzy" || spec.name == "shown"
                ? QStringLiteral("flag")
            : spec.name == "mode" || spec.name == "auto" || spec.name == "kind" ||
                    spec.name == "threadSize" || spec.name == "fitKind" ||
                    spec.name == "connector" || spec.name == "without" ||
                    feature.type == "heightmap" || feature.type == "deform" || isMotif(feature) ||
                    (feature.type == "pattern" && spec.name == "skip") ||
                    (feature.type == "perforate" && spec.name == "pattern") ||
                    spec.name == "align" || spec.name == "knurlStyle" ||
                    spec.name == "textureStyle" || spec.name == "cutThrough" ||
                    (feature.type == "kaleidoscope" && spec.name == "mirrored") ||
                    (feature.type == core::kDockType && spec.name == "anchor") ||
                    spec.name == "sketch" || spec.name == "region" || spec.name == "extent" ||
                    (feature.type == "revolve" && spec.name == "axis") ||
                    (feature.type == "sweep" &&
                     (spec.name == "path" || spec.name == "pathElements")) ||
                    (feature.type == "loft" && (spec.name == "sections" || spec.name == "ruled"))
                ? QStringLiteral("hidden")
                : QStringLiteral("text");
        texts.push_back(entry);
    }
    return texts;
}

// The ring that turns a lettering on its face; its dot stands above the letters.
QVariantMap DocumentModel::textRing(const core::FeatureState& state) {
    const auto number = [&](const std::string& name) { return state.params.at(name).value; };
    const auto vector = [&](const std::string& prefix, const char* names) {
        return geo::Point3d{number(prefix + names[0]), number(prefix + names[1]),
                            number(prefix + names[2])};
    };
    const auto numberOr0 = [&](const char* name) {
        const auto found = state.params.find(name);
        return found != state.params.end() ? found->second.value : 0.0;
    };
    geo::Point3d v = vector("anchorV", "xyz");
    const double round = numberOr0("anchorR");
    const features::LetteringSeat seat =
        features::letteringSeat(vector("anchor", "XYZ"), vector("anchorD", "xyz"),
                                vector("anchorU", "xyz"), v, round, number("u"), number("v"));
    geo::Point3d u = seat.u;
    if (const double turn = features::letteringTurn(round, numberOr0("upright")); turn != 0.0) {
        const double s = turn > 0.0 ? 1.0 : -1.0; // a quarter: angle 0 is beside v
        const geo::Point3d before = u;
        u = {s * v.x, s * v.y, s * v.z};
        v = {-s * before.x, -s * before.y, -s * before.z};
    }
    QVariantMap entry;
    entry[QStringLiteral("parameter")] = QStringLiteral("angle");
    entry[QStringLiteral("kind")] = QStringLiteral("angle");
    entry[QStringLiteral("role")] = QStringLiteral("size");
    entry[QStringLiteral("x")] = seat.middle.x;
    entry[QStringLiteral("y")] = seat.middle.y;
    entry[QStringLiteral("z")] = seat.middle.z;
    entry[QStringLiteral("dx")] = v.x;
    entry[QStringLiteral("dy")] = v.y;
    entry[QStringLiteral("dz")] = v.z;
    entry[QStringLiteral("sign")] = 1.0;
    entry[QStringLiteral("travel")] = 1.0;
    entry[QStringLiteral("rise")] = 0.0;
    entry[QStringLiteral("riseDx")] = -u.x;
    entry[QStringLiteral("riseDy")] = -u.y;
    entry[QStringLiteral("riseDz")] = -u.z;
    const bool logo = state.params.contains("derived.ratio"); // `size` is its width then
    entry[QStringLiteral("extent")] = (logo ? 0.65 : 1.3) * number("size");
    entry[QStringLiteral("turns")] = true;
    entry[QStringLiteral("perValue")] = 1.0;
    entry[QStringLiteral("value")] = number("angle");
    return entry;
}

QVariantList DocumentModel::buildStepHandles() const {
    QVariantList handles;
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size()) || !m_result) {
        return handles;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureType* type = m_registry.find(feature.type);
    const core::FeatureState* state = m_result->state(feature.id);
    // The arc of a draft stays while the angle does not work, so that it can be pulled back.
    if (feature.type == "draft" && state != nullptr && !feature.suppressed) {
        return draftHandles(feature, *state);
    }
    if (feature.type == "tiltFace" && state != nullptr && !feature.suppressed) {
        return tiltHandles(feature, *state);
    }
    // They stay when a value does not work, so that it can be pulled back.
    if (feature.type == "deform" && state != nullptr && !feature.suppressed) {
        return deformHandles(feature, *state);
    }
    if (feature.type == "smoothCombine" && state != nullptr && !feature.suppressed) {
        return meltHandles(feature, *state);
    }
    if (feature.type == core::kDockType && state != nullptr && !feature.suppressed) {
        return dockHandles(feature, *state);
    }
    if (feature.type == "heightmap" && !feature.inputs.empty() && state != nullptr &&
        !feature.suppressed) {
        return reliefHandles(feature, *state);
    }
    // Lettering keeps them, too: moved off the face it is pulled back.
    const bool lettering = (feature.type == "emboss" || isMotif(feature)) && state != nullptr &&
                           state->status == core::FeatureStatus::error && type != nullptr &&
                           std::ranges::all_of(type->parameters(), [&](const core::ParamSpec& p) {
                               return state->params.contains(p.name);
                           });
    if (type == nullptr || state == nullptr || feature.suppressed ||
        (state->status == core::FeatureStatus::error && !lettering) ||
        state->status == core::FeatureStatus::suppressed || (!state->description && !lettering)) {
        return handles;
    }
    if (feature.type == core::kHelperPlaneType) {
        // The arrow stands on the plane and moves it along its normal (AP-2.12c). It belongs to
        // the offset mode; the other modes are typed (no arc for an angle yet).
        const auto mode = feature.texts.find("mode");
        if (mode != feature.texts.end() && mode->second != "offset") {
            return handles;
        }
        const auto plane = m_result->sketches.find(feature.id);
        const auto distance = state->params.find("distance");
        if (plane == m_result->sketches.end() || !plane->second.plane ||
            distance == state->params.end()) {
            return handles;
        }
        const core::SketchPlane& there = *plane->second.plane;
        QVariantMap entry;
        entry[QStringLiteral("parameter")] = QStringLiteral("distance");
        entry[QStringLiteral("kind")] = QStringLiteral("distance");
        entry[QStringLiteral("role")] = QStringLiteral("size");
        entry[QStringLiteral("x")] = there.origin().x;
        entry[QStringLiteral("y")] = there.origin().y;
        entry[QStringLiteral("z")] = there.origin().z;
        entry[QStringLiteral("dx")] = there.normal().x;
        entry[QStringLiteral("dy")] = there.normal().y;
        entry[QStringLiteral("dz")] = there.normal().z;
        entry[QStringLiteral("sign")] = 1.0;
        entry[QStringLiteral("travel")] = 1.0;
        entry[QStringLiteral("rise")] = 0.0;
        entry[QStringLiteral("riseDx")] = 0.0;
        entry[QStringLiteral("riseDy")] = 0.0;
        entry[QStringLiteral("riseDz")] = 1.0;
        entry[QStringLiteral("extent")] = 0.0;
        entry[QStringLiteral("value")] = distance->second.value;
        handles.push_back(entry);
        return handles;
    }
    if (core::datumRefOf(feature) != nullptr) {
        return handles; // the helper plane gives the plane: its arrow is the one to pull
    }
    const bool noDistance = feature.type == "extrude" && pullIgnoresDistance(feature);
    // A circle has no arrow (the way of a row is the only handle of a pattern).
    if (feature.type == "pattern") {
        const auto mode = feature.texts.find("mode");
        if (mode != feature.texts.end() && mode->second != "linear") {
            return handles;
        }
    }
    core::ResolvedParams params = state->params;
    if (feature.type == "fillet" || feature.type == "chamfer") {
        followBlendEdge(feature, *state, params);
    }
    const std::vector<core::ParamSpec> known = type->parameters();
    const auto isCount = [&known](const std::string& name) {
        return std::ranges::any_of(known, [&](const core::ParamSpec& spec) {
            return spec.name == name && spec.kind == core::QuantityKind::plain;
        });
    };
    for (const core::HandleSpec& spec :
         state->handles.empty() ? type->placedHandles(params) : state->handles) {
        const auto value = state->params.find(spec.parameter);
        if (value == state->params.end() || (noDistance && spec.parameter == "distance") ||
            (feature.type == "perforate" && openingsHide(feature, spec.parameter))) {
            continue;
        }
        QVariantMap entry;
        entry[QStringLiteral("parameter")] = toQString(spec.parameter);
        entry[QStringLiteral("kind")] = spec.kind == core::HandleKind::radius
                                            ? QStringLiteral("radius")
                                            : QStringLiteral("distance");
        entry[QStringLiteral("role")] =
            spec.role == core::HandleRole::rounding ? QStringLiteral("rounding")
            : spec.role == core::HandleRole::detail ? QStringLiteral("detail")
                                                    : QStringLiteral("size");
        entry[QStringLiteral("x")] = spec.origin.x;
        entry[QStringLiteral("y")] = spec.origin.y;
        entry[QStringLiteral("z")] = spec.origin.z;
        entry[QStringLiteral("dx")] = spec.direction.x;
        entry[QStringLiteral("dy")] = spec.direction.y;
        entry[QStringLiteral("dz")] = spec.direction.z;
        entry[QStringLiteral("sign")] = spec.sign;
        entry[QStringLiteral("travel")] = spec.travel;
        entry[QStringLiteral("rise")] = spec.rise;
        entry[QStringLiteral("riseDx")] = spec.riseDirection.x;
        entry[QStringLiteral("riseDy")] = spec.riseDirection.y;
        entry[QStringLiteral("riseDz")] = spec.riseDirection.z;
        entry[QStringLiteral("extent")] = spec.extent;
        entry[QStringLiteral("whole")] = isCount(spec.parameter); // no unit, whole numbers
        entry[QStringLiteral("value")] = value->second.value;
        handles.push_back(entry);
    }
    if ((feature.type == "emboss" || (isMotif(feature) && !feature.inputs.empty())) &&
        !handles.isEmpty()) {
        handles.push_back(textRing(*state));
    }
    return handles;
}

bool DocumentModel::acceptsValue(const QString& parameter, double value) const {
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size()) || !m_result) {
        return false;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureType* type = m_registry.find(feature.type);
    const core::FeatureState* state = m_result->state(feature.id);
    if (type == nullptr || state == nullptr) {
        return false;
    }
    core::ResolvedParams params = state->params;
    const auto found = params.find(parameter.toStdString());
    if (found == params.end()) {
        return false;
    }
    // Lettering may be pulled through its face (`setStepValue`).
    found->second.value =
        feature.type == "emboss" && parameter == QLatin1String("height") ? std::abs(value) : value;
    return !type->validate(params).has_value();
}

QString DocumentModel::placingBodyId() const {
    if (!m_placing) {
        return {};
    }
    const core::Feature* feature = m_history.document().findFeature(m_placingFeature);
    return feature != nullptr && !feature->outputs.empty()
               ? toQString(feature->outputs.front().value)
               : QString();
}

QString DocumentModel::bodyIdAt(int index) const {
    const auto& bodies = m_history.document().bodies();
    return index >= 0 && index < static_cast<int>(bodies.size())
               ? toQString(bodies[static_cast<std::size_t>(index)].id.value)
               : QString();
}

int DocumentModel::bodyIndexOf(const QString& id) const {
    const auto& bodies = m_history.document().bodies();
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        if (toQString(bodies[i].id.value) == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

int DocumentModel::stepOfBody(const QString& id) const {
    for (const core::Body& body : m_history.document().bodies()) {
        if (toQString(body.id.value) == id) {
            return stepIndexOf(body.createdBy);
        }
    }
    return -1;
}

QString DocumentModel::bodyOfStep(int step) const {
    const auto& features = m_history.document().features();
    if (step < 0 || step >= static_cast<int>(features.size()) ||
        features[static_cast<std::size_t>(step)].outputs.empty()) {
        return {};
    }
    return toQString(features[static_cast<std::size_t>(step)].outputs.front().value);
}

int DocumentModel::stepIndexOf(const core::FeatureId& id) const {
    const auto index = m_history.document().indexOf(id);
    return index ? static_cast<int>(*index) : -1;
}

void DocumentModel::selectStep(int index) {
    const auto& features = m_history.document().features();
    const int count = static_cast<int>(features.size());
    const int next = (index >= 0 && index < count) ? index : -1;
    if (next == m_currentStep) {
        return;
    }
    m_currentStep = next;
    m_currentFeature = next >= 0 ? features[static_cast<std::size_t>(next)].id : core::FeatureId{};
    m_stepValues = buildStepValues();
    m_stepTexts = buildStepTexts();
    m_stepHandles = shownHandles(buildStepHandles());
    emit currentStepChanged();
    emit stepValuesChanged();
}

void DocumentModel::documentChanged(bool geometryChanged) {
    rebuildLists();
    emit historyChanged();
    rebuildScene(); // at once: what is shown or hidden follows the document without waiting
    if (geometryChanged) {
        requestRecompute();
    }
}

QVariantList DocumentModel::revolveAxes(int index) const {
    QVariantList list;
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || !m_result) {
        return list;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "revolve") {
        return list;
    }
    const auto sketchWord = step.texts.find("sketch");
    const auto sketch = sketchWord == step.texts.end()
                            ? m_result->sketches.end()
                            : m_result->sketches.find(core::FeatureId{sketchWord->second});
    if (sketch == m_result->sketches.end() || !sketch->second.plane) {
        return list;
    }
    const auto entry = [](const QString& value, const QString& kind, const QString& name) {
        QVariantMap map;
        map[QStringLiteral("value")] = value;
        map[QStringLiteral("kind")] = kind;
        map[QStringLiteral("name")] = name;
        return map;
    };
    list.push_back(entry(QStringLiteral("auto"), QStringLiteral("auto"), {}));
    // A main axis is offered when it runs parallel to the sketch plane and the plane holds the
    // origin (the same test as the step makes).
    const core::SketchPlane& plane = *sketch->second.plane;
    const geo::Point3d normal = plane.normal();
    const geo::Point3d origin = plane.origin();
    const double offset = -(origin.x * normal.x + origin.y * normal.y + origin.z * normal.z);
    const double along[3] = {normal.x, normal.y, normal.z};
    const char* letters[3] = {"x", "y", "z"};
    for (int axis = 0; axis < 3; ++axis) {
        if (std::abs(along[axis]) <= 1e-9 && std::abs(offset) <= 1e-7) {
            list.push_back(entry(QString::fromLatin1(letters[axis]), QStringLiteral("main"),
                                 QString::fromLatin1(letters[axis]).toUpper()));
        }
    }
    for (const core::SketchElement& element : sketch->second.data.elements) {
        if (element.kind == core::SketchElementKind::line && element.points.size() == 2) {
            list.push_back(entry(QStringLiteral("line:") + toQString(element.id),
                                 QStringLiteral("line"), toQString(element.id)));
        }
    }
    return list;
}

QVariantList DocumentModel::extrudeReachFaces(int index) const {
    QVariantList list;
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || !m_result) {
        return list;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "extrude" || step.inputs.size() != 1) {
        return list;
    }
    const auto sketchWord = step.texts.find("sketch");
    const auto sketch = sketchWord == step.texts.end()
                            ? m_result->sketches.end()
                            : m_result->sketches.find(core::FeatureId{sketchWord->second});
    const auto body = m_result->bodies.find(step.inputs.front());
    if (sketch == m_result->sketches.end() || !sketch->second.plane ||
        body == m_result->bodies.end()) {
        return list;
    }
    const geo::Point3d origin = sketch->second.plane->origin();
    const geo::Point3d normal = sketch->second.plane->normal();
    try {
        const geo::BodySignatures looks = m_kernel->signatures(body->second.solid);
        // The flat faces parallel to the sketch; of faces in one plane the largest.
        std::map<long long, const geo::ElementSignature*> byPlace;
        for (const geo::ElementSignature& face : looks.faces) {
            if (face.shape != geo::SignatureShape::plane) {
                continue;
            }
            const double along = face.direction.x * normal.x + face.direction.y * normal.y +
                                 face.direction.z * normal.z;
            if (std::abs(std::abs(along) - 1.0) > 1e-6) {
                continue;
            }
            const double distance = (face.centroid.x - origin.x) * normal.x +
                                    (face.centroid.y - origin.y) * normal.y +
                                    (face.centroid.z - origin.z) * normal.z;
            if (std::abs(distance) < 1e-6) {
                continue;
            }
            const auto key = std::llround(distance * 1e6);
            const auto known = byPlace.find(key);
            if (known == byPlace.end() || known->second->size < face.size) {
                byPlace[key] = &face;
            }
        }
        for (const auto& [key, face] : byPlace) {
            QVariantMap entry;
            entry[QStringLiteral("number")] = static_cast<int>(face->id);
            entry[QStringLiteral("distance")] = static_cast<double>(key) / 1e6;
            list.push_back(entry);
        }
    } catch (const geo::GeometryError&) {
        list.clear();
    }
    return list;
}

bool DocumentModel::setExtrudeReach(int index, const QString& reach, int faceNumber) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || !m_result) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "extrude" ||
        (reach != QLatin1String("distance") && reach != QLatin1String("throughAll") &&
         reach != QLatin1String("toFace"))) {
        return false;
    }
    const core::FeatureId id = step.id;
    std::vector<core::PersistentRef> refs;
    if (reach == QLatin1String("toFace")) {
        // The face of the body the pull joins or cuts (its single input) to stop at.
        if (step.inputs.size() != 1 || faceNumber < 1) {
            return false;
        }
        const auto made = m_result->bodies.find(step.inputs.front());
        if (made == m_result->bodies.end()) {
            return false;
        }
        try {
            const core::BodyLooks looks =
                core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
            const auto found = std::find_if(looks.faces.begin(), looks.faces.end(),
                                            [&](const core::NamedLook& face) {
                                                return face.id == static_cast<unsigned>(faceNumber);
                                            });
            if (found == looks.faces.end()) {
                return false;
            }
            auto ref = core::makeRef(looks, core::ElementKind::face, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return false;
            }
            refs.push_back(std::move(*ref));
        } catch (const geo::GeometryError&) {
            return false;
        }
    } else if (reach == QLatin1String("throughAll") && step.inputs.size() != 1) {
        return false;
    }
    m_history.beginTransaction({"setText", {{"name", "extent"}}});
    const bool ok =
        m_history.execute(core::makeSetFeatureText(id, "extent", reach.toStdString())) &&
        m_history.execute(core::makeSetFeatureRefs(id, "face", std::move(refs)));
    if (!ok) {
        m_history.cancelTransaction();
        return false;
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::setStepValue(int index, const QString& name, const QString& text) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureId id = features[static_cast<std::size_t>(index)].id;
    // Pulled into the body it cuts, out of it it joins (UX: the mode follows the sign of the
    // distance, AP-2.3 Haltepunkt 2). Read before the commands run: they may move the list.
    std::string wantedMode;
    {
        const core::Feature& step = features[static_cast<std::size_t>(index)];
        if (step.type == "extrude" && name == QLatin1String("distance") &&
            isPlainNumber(text.toStdString())) {
            const auto mode = step.texts.find("mode");
            if (mode != step.texts.end() &&
                (mode->second == "merge" || mode->second == "subtract")) {
                core::QuantityKind kind = core::QuantityKind::length;
                if (const core::FeatureType* type = m_registry.find("extrude")) {
                    for (const core::ParamSpec& spec : type->parameters()) {
                        if (spec.name == "distance") {
                            kind = spec.kind;
                            break;
                        }
                    }
                }
                const double distance =
                    core::evaluateExpression(text.toStdString(), kind).value_or(0.0);
                const std::string wanted = distance < 0.0 ? "subtract" : "merge";
                if (wanted != mode->second) {
                    wantedMode = wanted;
                }
            }
        }
    }
    std::string expression = text.toStdString();
    {
        // Lettering pulled through its face changes between raised and engraved (AP-4.4b). Its
        // height stays positive; below zero means: the other way than when the change began.
        const core::Feature& step = features[static_cast<std::size_t>(index)];
        const auto mode = step.texts.find("mode");
        if (step.type == "emboss" && name == QLatin1String("height") && mode != step.texts.end() &&
            isPlainNumber(expression)) {
            std::string wanted = m_dragging ? m_changeStartMode : mode->second;
            if (core::evaluateExpression(expression, core::QuantityKind::length).value_or(0.0) <
                0.0) {
                wanted = wanted == "engrave" ? "emboss" : "engrave";
                expression.erase(expression.find('-'), 1);
            }
            if (wanted != mode->second) {
                wantedMode = wanted;
            }
        }
    }
    const std::uint64_t before = m_history.document().revision();
    if (name.startsWith(QLatin1String("rot")) &&
        isUnturnedPlace(*m_history.document().findFeature(id))) {
        // The first turn of a placed part: it needs to know what to turn about.
        const bool own = !m_history.inTransaction();
        if (own) {
            m_history.beginTransaction({"setValue", {{"field", name.toStdString()}}});
        }
        anchorPlace(id);
        const bool ok =
            m_history.execute(valueCommand(id, name.toStdString(), std::move(expression)));
        if (own && !ok) {
            m_history.cancelTransaction();
            return false;
        }
        if (own) {
            finishTransaction();
        } else {
            scheduleLiveCuts();
        }
        if (m_history.document().revision() != before) {
            documentChanged();
        }
        return ok;
    }
    auto command = valueCommand(id, name.toStdString(), std::move(expression));
    if (!wantedMode.empty()) {
        // The distance and the mode change in one step of the history.
        const bool own = !m_history.inTransaction();
        if (own) {
            m_history.beginTransaction({"setValue", {{"field", name.toStdString()}}});
        }
        const bool ok = m_history.execute(std::move(command)) &&
                        m_history.execute(core::makeSetFeatureText(id, "mode", wantedMode));
        if (!ok) {
            if (own) {
                m_history.cancelTransaction();
            }
            return false;
        }
        if (own) {
            m_history.commitTransaction();
        } else {
            scheduleLiveCuts();
        }
        documentChanged();
        return true;
    }
    // With holes in the document the change may move one into or out of a body: its cuts follow
    // in the same step.
    if (hasCuttingParts() && !m_history.inTransaction()) {
        if (!executeWithCuts(std::move(command), {"setValue", {{"field", name.toStdString()}}})) {
            return false;
        }
    } else {
        // Typed alone: the cuts follow in its step. During a drag they follow every so often.
        if (!m_history.execute(std::move(command))) {
            return false;
        }
        scheduleLiveCuts();
    }
    if (m_history.document().revision() != before) { // typing the same value again does nothing
        documentChanged();
    }
    return true;
}

void DocumentModel::setBodyVisible(int index, bool visible) {
    const auto& bodies = m_history.document().bodies();
    if (index < 0 || index >= static_cast<int>(bodies.size())) {
        return;
    }
    const std::uint64_t before = m_history.document().revision();
    if (m_history.execute(
            core::makeSetBodyVisible(bodies[static_cast<std::size_t>(index)].id, visible)) &&
        m_history.document().revision() != before) {
        documentChanged(false); // geometry did not change: no recompute needed
    }
}

bool DocumentModel::setBodyName(int index, const QString& name) {
    const auto& bodies = m_history.document().bodies();
    const std::string trimmed = name.trimmed().toStdString();
    if (index < 0 || index >= static_cast<int>(bodies.size()) || trimmed.empty()) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(
            core::makeSetBodyName(bodies[static_cast<std::size_t>(index)].id, trimmed)) ||
        m_history.document().revision() == before) {
        return false;
    }
    documentChanged(false); // a name is no geometry
    return true;
}

// A change of the palette is no step of the history (no undo) but it is something to save.
void DocumentModel::paletteEdited() {
    m_paletteDirty = true;
    ++m_paletteStamp;
    rebuildScene(); // bodies look like the filament of their colour (AP-5.5)
}

QVariantList DocumentModel::palette() const {
    QVariantList list;
    const auto defaults = filamentPalette();
    for (const PaletteEntry& entry : m_palette) {
        // The word follows the colour: an adjusted swatch is no longer "Grey" when it is green.
        QString word = colourNameKey(entry.color);
        for (const auto& [key, color] : defaults) {
            if (!entry.custom && key == entry.key && color == entry.color) {
                word = key;
            }
        }
        list.push_back(QVariantMap{
            {QStringLiteral("key"), entry.key},
            {QStringLiteral("nameKey"), word},
            {QStringLiteral("color"), entry.color.name()},
            {QStringLiteral("custom"), entry.custom},
            {QStringLiteral("name"), entry.name},
            {QStringLiteral("material"), QString::fromLatin1(core::materialKey(entry.material))}});
    }
    return list;
}

bool DocumentModel::setPaletteColor(int index, const QString& color) {
    const QColor chosen(color);
    if (!chosen.isValid() || index < 0 || index >= static_cast<int>(m_palette.size()) ||
        m_palette[static_cast<std::size_t>(index)].color == chosen ||
        filamentOf(chosen) != nullptr) {
        return false;
    }
    m_palette[static_cast<std::size_t>(index)].color = chosen;
    paletteEdited();
    emit paletteChanged();
    return true;
}

int DocumentModel::addPaletteColor(const QString& color) {
    const QColor chosen(color);
    if (!chosen.isValid()) {
        return -1;
    }
    if (const int known = filamentIndexOf(color); known >= 0) {
        return known;
    }
    m_palette.push_back({QStringLiteral("custom"), chosen, true});
    paletteEdited();
    emit paletteChanged();
    return static_cast<int>(m_palette.size()) - 1;
}

bool DocumentModel::removePaletteColor(int index) {
    if (index < 0 || index >= static_cast<int>(m_palette.size()) ||
        !m_palette[static_cast<std::size_t>(index)].custom) {
        return false;
    }
    m_palette.erase(m_palette.begin() + index);
    paletteEdited();
    emit paletteChanged();
    return true;
}

bool DocumentModel::resetPaletteColor(int index) {
    if (index < 0 || index >= static_cast<int>(m_palette.size()) ||
        m_palette[static_cast<std::size_t>(index)].custom) {
        return false;
    }
    PaletteEntry& entry = m_palette[static_cast<std::size_t>(index)];
    for (const auto& [key, color] : filamentPalette()) {
        if (key == entry.key && (entry.color != color || !entry.name.isEmpty() ||
                                 entry.material != core::FilamentMaterial::plaMatte)) {
            entry.color = color;
            entry.name.clear();
            entry.material = core::FilamentMaterial::plaMatte;
            paletteEdited();
            emit paletteChanged();
            return true;
        }
    }
    return false;
}

const DocumentModel::PaletteEntry* DocumentModel::filamentOf(const QColor& color) const {
    const auto found = std::find_if(m_palette.begin(), m_palette.end(), [&](const auto& entry) {
        return entry.color.rgb() == color.rgb();
    });
    return found == m_palette.end() ? nullptr : &*found;
}

int DocumentModel::filamentIndexOf(const QString& color) const {
    const QColor wanted(color);
    const PaletteEntry* found = wanted.isValid() ? filamentOf(wanted) : nullptr;
    return found == nullptr ? -1 : static_cast<int>(found - m_palette.data());
}

bool DocumentModel::setFilamentName(int index, const QString& name) {
    const QString wanted = name.simplified();
    if (index < 0 || index >= static_cast<int>(m_palette.size()) ||
        m_palette[static_cast<std::size_t>(index)].name == wanted) {
        return false;
    }
    m_palette[static_cast<std::size_t>(index)].name = wanted;
    paletteEdited();
    emit paletteChanged();
    return true;
}

bool DocumentModel::setFilamentMaterial(int index, const QString& material) {
    const auto wanted = core::materialFromKey(material.toStdString());
    if (!wanted || index < 0 || index >= static_cast<int>(m_palette.size()) ||
        m_palette[static_cast<std::size_t>(index)].material == *wanted) {
        return false;
    }
    m_palette[static_cast<std::size_t>(index)].material = *wanted;
    paletteEdited();
    emit paletteChanged();
    return true;
}

bool DocumentModel::setBodiesColor(const QVariantList& indexes, const QString& color) {
    const QColor chosen(color);
    const auto& bodies = m_history.document().bodies();
    if (!chosen.isValid() || indexes.isEmpty()) {
        return false;
    }
    const core::Color target{static_cast<std::uint8_t>(chosen.red()),
                             static_cast<std::uint8_t>(chosen.green()),
                             static_cast<std::uint8_t>(chosen.blue())};
    std::vector<core::BodyId> changing;
    for (const QVariant& entry : indexes) {
        const int index = entry.toInt();
        if (index >= 0 && index < static_cast<int>(bodies.size()) &&
            !(bodies[static_cast<std::size_t>(index)].color == target)) {
            changing.push_back(bodies[static_cast<std::size_t>(index)].id);
        }
    }
    if (changing.empty()) {
        return false;
    }
    const core::Body* first = m_history.document().findBody(changing.front());
    core::CommandDescription label{"colorBody", {{"name", first->name}}};
    if (changing.size() > 1) {
        label.values["count"] = std::to_string(changing.size());
    }
    m_history.beginTransaction(std::move(label));
    for (const core::BodyId& id : changing) {
        m_history.execute(core::makeSetBodyColor(id, target));
    }
    m_history.commitTransaction();
    documentChanged(false); // a colour is no geometry
    emit historyChanged();
    return true;
}

bool DocumentModel::setFaceColor(const QString& bodyId, int faceNumber, const QString& color) {
    const core::BodyId id{bodyId.toStdString()};
    const core::Body* body = m_history.document().findBody(id);
    if (body == nullptr || !m_elementNames || faceNumber < 1) {
        return false;
    }
    const auto names = m_elementNames->find(id);
    if (names == m_elementNames->end()) {
        return false;
    }
    const std::string face = names->second.faceName(static_cast<std::uint32_t>(faceNumber));
    if (face.empty()) {
        return false; // no name that survives changes: not put on a face that cannot be found
    }
    std::optional<core::Color> target;
    if (!color.isEmpty()) {
        const QColor chosen(color);
        if (!chosen.isValid()) {
            return false;
        }
        target = core::Color{static_cast<std::uint8_t>(chosen.red()),
                             static_cast<std::uint8_t>(chosen.green()),
                             static_cast<std::uint8_t>(chosen.blue())};
    }
    if (faceColorOf(bodyId, faceNumber) ==
        (target ? QColor(target->red, target->green, target->blue).name() : QString())) {
        return false; // nothing changes
    }
    // Taken off: the colour of the face itself, or of the layer of a motif it is part of.
    const core::FaceColor* paint = core::paintOf(body->faceColors, face);
    const std::string painted = target || paint == nullptr ? face : paint->face;
    if (!m_history.execute(core::makeSetFaceColor(id, painted, target))) {
        return false;
    }
    documentChanged(false); // a colour is no geometry
    emit historyChanged();
    return true;
}

QString DocumentModel::faceColorOf(const QString& bodyId, int faceNumber) const {
    const core::BodyId id{bodyId.toStdString()};
    const core::Body* body = m_history.document().findBody(id);
    if (body == nullptr || !m_elementNames || faceNumber < 1) {
        return {};
    }
    const auto names = m_elementNames->find(id);
    if (names == m_elementNames->end()) {
        return {};
    }
    const std::string& face = names->second.faceName(static_cast<std::uint32_t>(faceNumber));
    const core::FaceColor* paint = core::paintOf(body->faceColors, face);
    return paint != nullptr ? QColor(paint->color.red, paint->color.green, paint->color.blue).name()
                            : QString();
}

namespace {

// A cut the program keeps for holes: it goes with its hole, it is no step somebody built on.
bool isAutoCutStep(const core::Feature& step) {
    const auto word = [&](const char* name) {
        const auto found = step.texts.find(name);
        return found != step.texts.end() ? found->second : std::string();
    };
    return step.type == "combine" && word("mode") == "subtract" && word("auto") == "yes";
}

} // namespace

// The steps outside `steps` that work on what `steps` make, as positions.
static QVariantList dependentsOutside(const core::Document& document,
                                      const std::vector<core::FeatureId>& steps) {
    std::set<std::size_t> found;
    for (const core::FeatureId& id : steps) {
        for (const core::FeatureId& dependent : document.dependentsOf(id)) {
            if (std::find(steps.begin(), steps.end(), dependent) != steps.end()) {
                continue;
            }
            const core::Feature* step = document.findFeature(dependent);
            if (step != nullptr && !isAutoCutStep(*step)) {
                found.insert(*document.indexOf(dependent));
            }
        }
    }
    QVariantList list;
    for (const std::size_t position : found) {
        list.push_back(static_cast<int>(position));
    }
    return list;
}

static QVariantList positionsOf(const core::Document& document,
                                const std::vector<core::FeatureId>& steps) {
    std::set<std::size_t> found;
    for (const core::FeatureId& id : steps) {
        found.insert(*document.indexOf(id));
    }
    QVariantList list;
    for (const std::size_t position : found) {
        list.push_back(static_cast<int>(position));
    }
    return list;
}

QVariantMap DocumentModel::deletionOfStep(int index) const {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return deletionOf({});
    }
    return deletionOf({features[static_cast<std::size_t>(index)].id});
}

QVariantMap DocumentModel::deletionOf(const std::vector<core::FeatureId>& steps) const {
    QVariantMap plan;
    plan[QStringLiteral("steps")] = positionsOf(m_history.document(), steps);
    plan[QStringLiteral("dependents")] = dependentsOutside(m_history.document(), steps);
    return plan;
}

QVariantMap DocumentModel::deletionOfBodies(const QStringList& bodyIds) const {
    const core::Document& document = m_history.document();
    std::vector<core::FeatureId> steps;
    const auto add = [&](const core::FeatureId& id) {
        if (std::find(steps.begin(), steps.end(), id) == steps.end()) {
            steps.push_back(id);
        }
    };
    for (const QString& id : bodyIds) {
        if (const core::Body* body = findBody(id)) {
            add(body->createdBy);
        }
    }
    // The shapes that are only there for a combine or split that goes: every step whose bodies
    // are used by nothing but the steps that go.
    for (bool grew = true; grew;) {
        grew = false;
        const std::size_t before = steps.size();
        const std::vector<core::FeatureId> now = steps;
        for (const core::FeatureId& id : now) {
            const core::Feature* step = document.findFeature(id);
            if (step == nullptr || (!combines(*step) && step->type != "split")) {
                continue;
            }
            for (const core::BodyId& input : step->inputs) {
                const core::Body* made = document.findBody(input);
                if (made == nullptr) {
                    continue;
                }
                const auto users = document.dependentsOf(made->createdBy);
                const bool onlyForThem =
                    std::all_of(users.begin(), users.end(), [&](const core::FeatureId& user) {
                        const core::Feature* other = document.findFeature(user);
                        return std::find(steps.begin(), steps.end(), user) != steps.end() ||
                               (other != nullptr && isAutoCutStep(*other));
                    });
                if (onlyForThem) {
                    add(made->createdBy);
                }
            }
        }
        grew = steps.size() != before;
    }
    QVariantMap plan;
    plan[QStringLiteral("steps")] = positionsOf(document, steps);
    plan[QStringLiteral("dependents")] = dependentsOutside(document, steps);
    return plan;
}

int DocumentModel::marker() const {
    const auto at = m_history.document().rollback();
    return at ? static_cast<int>(*at) : -1;
}

bool DocumentModel::moveMarker(int count) {
    const std::optional<std::size_t> target =
        count < 0 ? std::nullopt : std::optional<std::size_t>(static_cast<std::size_t>(count));
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(core::makeSetRollback(target)) ||
        m_history.document().revision() == before) {
        return false;
    }
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::deleteSteps(const QVariantList& indexes) {
    const auto& features = m_history.document().features();
    std::vector<core::FeatureId> ids;
    for (const QVariant& entry : indexes) {
        const int index = entry.toInt();
        if (index >= 0 && index < static_cast<int>(features.size())) {
            ids.push_back(features[static_cast<std::size_t>(index)].id);
        }
    }
    if (ids.empty()) {
        return false;
    }
    const core::Feature& first = *m_history.document().findFeature(ids.front());
    core::CommandDescription label{"removeFeature", {{"type", first.type}}};
    if (ids.size() > 1) {
        label.values["count"] = std::to_string(ids.size());
    }
    m_history.beginTransaction(std::move(label));
    bool any = false;
    for (const core::FeatureId& id : ids) {
        any = m_history.execute(core::makeRemoveFeature(id)) || any;
    }
    if (!any) {
        m_history.cancelTransaction();
        return false;
    }
    finishTransaction(); // the cuts of holes follow, in the same step
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::canMoveStep(int from, int to) const {
    const auto& features = m_history.document().features();
    if (from < 0 || from >= static_cast<int>(features.size()) || to < 0 ||
        to >= static_cast<int>(features.size()) || from == to) {
        return false;
    }
    core::Document copy = m_history.document();
    return copy.moveFeature(features[static_cast<std::size_t>(from)].id,
                            static_cast<std::size_t>(to));
}

bool DocumentModel::moveStep(int from, int to) {
    const auto& features = m_history.document().features();
    if (from < 0 || from >= static_cast<int>(features.size()) || to < 0 ||
        to >= static_cast<int>(features.size()) || from == to) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(from)];
    core::CommandDescription label{"moveFeature", {{"type", step.type}}};
    if (!executeWithCuts(core::makeMoveFeature(step.id, static_cast<std::size_t>(to)),
                         std::move(label))) {
        return false;
    }
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::setStepSuppressed(int index, bool suppressed) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.suppressed == suppressed) {
        return false;
    }
    core::CommandDescription label{suppressed ? "suppress" : "unsuppress", {{"type", step.type}}};
    if (!executeWithCuts(core::makeSetFeatureSuppressed(step.id, suppressed), std::move(label))) {
        return false;
    }
    documentChanged();
    return true;
}

bool DocumentModel::useMaximum(int stepIndex) {
    const auto& features = m_history.document().features();
    if (!m_result || stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureState* state =
        m_result->state(features[static_cast<std::size_t>(stepIndex)].id);
    if (state == nullptr || !state->issue) {
        return false;
    }
    const auto largest = state->issue->numbers.find("maxValue");
    if (largest == state->issue->numbers.end() || state->issue->subject.empty() ||
        !(largest->second > 0.0)) {
        return false;
    }
    // Round down, so that the value surely works; "3.1" and not "3.1000000001".
    const double value = std::floor(largest->second * 100.0) / 100.0;
    return setStepValue(stepIndex, toQString(state->issue->subject),
                        QString::number(value, 'f', 2));
}

bool DocumentModel::useMinimum(int stepIndex) {
    const auto& features = m_history.document().features();
    if (!m_result || stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureState* state =
        m_result->state(features[static_cast<std::size_t>(stepIndex)].id);
    if (state == nullptr || !state->issue || state->issue->subject.empty()) {
        return false;
    }
    const auto least = state->issue->numbers.find("minValue");
    if (least == state->issue->numbers.end() || !(least->second > 0.0)) {
        return false;
    }
    // Too many openings: larger ones are the way out.
    const std::string name =
        state->issue->subject == "tooManyOpenings" ? "cellSize" : state->issue->subject;
    const double value = std::ceil(least->second * 100.0 - 1e-6) / 100.0; // so that it surely works
    return setStepValue(stepIndex, toQString(name), QString::number(value, 'f', 2));
}

namespace {

// The largest letters with a border, in the middle; where that is taken (a hole, a handle), at the
// place with the most room.
template <class Ask> geo::TextRoom roomWithBorder(geo::EmbossSpec spec, const Ask& ask) {
    constexpr double kBorder = 2.0; // mm, around the text; less where there is no room for it
    constexpr double kSmall = 2.0;  // mm: letters this small are hardly worth it
    spec.lettering.size = 10.0;
    geo::TextRoom room;
    for (const auto& [border, anywhere] : {std::pair{kBorder, false},
                                           {0.1 * kBorder, false},
                                           {kBorder, true},
                                           {0.1 * kBorder, true}}) {
        const geo::TextRoom found = ask(spec, border, anywhere);
        if (found.size > room.size) {
            room = found;
        }
        if (room.size >= kSmall) {
            break;
        }
    }
    const double step = room.size >= 4.0 ? 0.5 : 0.1; // a plain number, a little smaller
    room.size = room.size < 1.0 ? 0.0 : std::floor(room.size / step) * step;
    room.at = {std::round(room.at.x * 100.0) / 100.0, std::round(room.at.y * 100.0) / 100.0};
    return room;
}

} // namespace

bool DocumentModel::fitText(int stepIndex) {
    const auto& features = m_history.document().features();
    if (!m_result || stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const core::FeatureState* state = m_result->state(step.id);
    if ((step.type != "emboss" && !isMotif(step)) || step.inputs.size() != 1 || state == nullptr) {
        return false;
    }
    const auto made = m_result->bodies.find(step.inputs.front());
    const auto face = state->refs.find("face");
    if (made == m_result->bodies.end() ||
        (!made->second.isFree() && (face == state->refs.end() || face->second.empty()))) {
        return false;
    }
    const auto number = [&](const char* name, double fallback) {
        const auto found = state->params.find(name);
        return found == state->params.end() ? fallback : found->second.value;
    };
    const auto word = [&](const char* name) {
        const auto found = step.texts.find(name);
        return found == step.texts.end() ? std::string() : found->second;
    };
    geo::LetteringSpec lettering;
    lettering.text = word("text");
    lettering.font = word("font");
    lettering.style = geo::parseFontStyle(word("style")).value_or(geo::FontStyle::regular);
    lettering.align = geo::parseTextAlign(word("align")).value_or(geo::TextAlign::centre);
    lettering.letterSpacing = number("letterSpacing", 0.0);
    lettering.lineSpacing = number("lineSpacing", 1.0);
    lettering.bend = number("textBend", 0.0);
    if (const auto ratio = state->params.find("derived.ratio"); ratio != state->params.end()) {
        lettering.logo = boxAround(ratio->second.value);
        lettering.bend = 0.0;
    }
    const std::uint32_t faceId = made->second.isFree() ? 0 : face->second.front().id;
    std::optional<features::InkGround> ground;
    std::optional<geo::SketchFrame> frame;
    try {
        ground = inkGroundOn(step.inputs.front(), faceId);
        frame = ground ? ground->find(inkPlaceIn(state->params)) : std::nullopt;
    } catch (const geo::GeometryError&) {
        return false;
    }
    if (ground && !frame) {
        return false;
    }
    const double angle = number("angle", 0.0);
    const double around = number("around", 0.0);
    const double upright = number("upright", 0.0);
    const auto look = [&] {
        return ground ? textRoomOn(*ground, *frame, lettering, angle)
                      : textRoomOn(made->second.solid, faceId, lettering, angle, around, upright);
    };
    geo::TextRoom room = look();
    const bool straighten = !(room.size > 0.0) && lettering.bend != 0.0;
    if (straighten) {
        lettering.bend = 0.0;
        room = look();
    }
    if (!(room.size > 0.0)) {
        return false;
    }
    const core::FeatureId id = step.id;
    const auto plain = [](double value) { return QString::number(value, 'f', 2).toStdString(); };
    const char* const size = isMotif(step) ? "width" : "size";
    m_history.beginTransaction({"setValue", {{"field", size}}});
    bool done = m_history.execute(core::makeSetFeatureValue(
                    id, size, QString::number(room.size, 'f', 1).toStdString())) &&
                m_history.execute(core::makeSetFeatureValue(id, "u", plain(room.at.x))) &&
                m_history.execute(core::makeSetFeatureValue(id, "v", plain(room.at.y)));
    if (done && straighten) {
        done = m_history.execute(core::makeSetFeatureValue(id, "textBend", "0"));
    }
    if (!done) {
        m_history.cancelTransaction();
        return false;
    }
    finishTransaction();
    documentChanged();
    return true;
}

geo::TextRoom DocumentModel::textRoomOn(const geo::Solid& solid, std::uint32_t faceId,
                                        const geo::LetteringSpec& lettering, double degrees,
                                        double around, double upright) const {
    try {
        const features::LetteringPlace place =
            features::letteringPlace(*m_kernel, solid, faceId, around, upright);
        geo::EmbossSpec spec;
        spec.lettering = lettering;
        spec.frame = place.frame;
        spec.round = place.round;
        spec.degrees = place.degrees + degrees;
        return roomWithBorder(std::move(spec),
                              [&](const geo::EmbossSpec& asked, double border, bool anywhere) {
                                  return m_kernel->textRoom(solid, faceId, asked, border, anywhere);
                              });
    } catch (const geo::GeometryError&) {
        return {};
    }
}

geo::TextRoom DocumentModel::textRoomOn(const features::InkGround& ground,
                                        const geo::SketchFrame& frame,
                                        const geo::LetteringSpec& lettering, double degrees) const {
    try {
        geo::EmbossSpec spec;
        spec.lettering = lettering;
        spec.frame = frame;
        spec.degrees = degrees;
        return roomWithBorder(
            std::move(spec), [&](const geo::EmbossSpec& asked, double border, bool anywhere) {
                return features::textRoomOnGround(*m_kernel, ground, asked, border, anywhere);
            });
    } catch (const geo::GeometryError&) {
        return {};
    }
}

std::optional<features::InkGround> DocumentModel::inkGroundOn(const core::BodyId& id,
                                                              std::uint32_t faceId) const {
    const auto made = m_result->bodies.find(id);
    if (made == m_result->bodies.end() || m_meshKernel == nullptr) {
        return std::nullopt;
    }
    const core::BodyResult& body = made->second;
    std::string name;
    for (const core::BodyFace& face : body.faces) {
        if (!body.isFree() && face.faceId == faceId) {
            name = face.name;
        }
    }
    const geo::Angles turn =
        core::turnOfBody(m_history.document(), m_registry, m_result->features, id, name);
    if (body.isFree()) {
        return features::InkGround::onBody(*m_meshKernel, body.mesh, turn);
    }
    if (features::takesExactLettering(*m_kernel, body.solid, faceId)) {
        return std::nullopt;
    }
    return features::InkGround::onFace(*m_kernel, body.solid, faceId, turn);
}

bool DocumentModel::halveValue(int stepIndex) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const core::FeatureType* type = m_registry.find(step.type);
    if (type == nullptr) {
        return false;
    }
    std::string name;
    const std::vector<std::string> sizes = type->sizeParameters();
    if (!sizes.empty()) {
        name = sizes.front();
    } else if (const auto own = type->parameters(); !own.empty()) {
        name = own.front().name;
    }
    const auto given = step.params.find(name);
    if (name.empty() || given == step.params.end()) {
        return false;
    }
    const auto number =
        core::evaluateExpression(given->second.expression, core::QuantityKind::plain);
    const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
    const auto done = state != nullptr ? state->params.find(name) : decltype(state->params.end()){};
    double value = number.value_or(0.0);
    if (state != nullptr && done != state->params.end()) {
        value = done->second.value; // as calculated, in mm or degrees
    }
    if (!(std::abs(value) > 1e-9)) {
        return false;
    }
    return setStepValue(stepIndex, toQString(name), QString::number(value / 2.0, 'f', 3));
}

QString DocumentModel::problemReport(int stepIndex) const {
    const auto& features = m_history.document().features();
    if (!m_result || stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return {};
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const core::FeatureState* state = m_result->state(step.id);
    if (state == nullptr || !state->issue) {
        return {};
    }
    const core::FeatureIssue& issue = *state->issue;
    QString text;
    text += QStringLiteral("Fission359 %1\n")
                .arg(QString::fromUtf8(core::versionString().data(),
                                       static_cast<qsizetype>(core::versionString().size())));
    text += QStringLiteral("step: %1\n").arg(toQString(step.type));
    text += QStringLiteral("code: %1\n").arg(QString::fromLatin1(issueCodeName(issue.code)));
    if (!issue.subject.empty()) {
        text += QStringLiteral("subject: %1\n").arg(toQString(issue.subject));
    }
    for (const auto& [name, value] : issue.numbers) {
        text += QStringLiteral("%1: %2\n").arg(toQString(name)).arg(value);
    }
    if (!issue.detail.empty()) {
        text += QStringLiteral("detail: %1\n").arg(toQString(issue.detail));
    }
    return text;
}

void DocumentModel::copyProblemDetails(int stepIndex) {
    const QString text = problemReport(stepIndex);
    if (QClipboard* clipboard = systemClipboard(); clipboard != nullptr && !text.isEmpty()) {
        clipboard->setText(text);
    }
}

bool DocumentModel::setStepLabel(int index, const QString& label) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    const std::string text = label.trimmed().toStdString();
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(core::makeSetFeatureLabel(step.id, text)) ||
        m_history.document().revision() == before) {
        return false;
    }
    documentChanged(false); // a name is no geometry
    return true;
}

bool DocumentModel::undo() {
    return travel([this] { return m_history.undo(); });
}

bool DocumentModel::redo() {
    return travel([this] { return m_history.redo(); });
}

bool DocumentModel::goToHistory(int position) {
    return position >= 0 &&
           travel([&] { return m_history.goTo(static_cast<std::size_t>(position)); });
}

void DocumentModel::beginChange(const QString& field) {
    m_changeStartRevision = m_history.document().revision();
    holdCurrentPlace();
    m_history.beginTransaction({"setValue", {{"field", field.toStdString()}}});
    m_dragging = true;
    m_changeStartMode.clear();
    if (const auto& features = m_history.document().features();
        m_currentStep >= 0 && m_currentStep < static_cast<int>(features.size())) {
        const core::Feature& step = features[static_cast<std::size_t>(m_currentStep)];
        if (const auto mode = step.texts.find("mode"); mode != step.texts.end()) {
            m_changeStartMode = mode->second;
        }
    }
}

void DocumentModel::scheduleLiveCuts() {
    if (m_history.inTransaction() && hasCuttingParts() && !m_liveCutTimer.isActive()) {
        m_liveCutTimer.start();
    }
}

void DocumentModel::liveCuts() {
    // Inside the open step of the drag, so that all of it stays one step to undo; never alone.
    if (m_history.inTransaction() && hasCuttingParts() &&
        core::reconcileCuts(m_history, m_registry, *m_kernel, m_cutCache, m_meshKernel.get(),
                            {true, m_heldPlace})) {
        documentChanged();
    }
}

void DocumentModel::finishTransaction() {
    m_liveCutTimer.stop();
    const bool cut = core::reconcileCuts(m_history, m_registry, *m_kernel, m_cutCache,
                                         m_meshKernel.get(), {false, m_heldPlace});
    m_heldPlace.reset();
    m_history.commitTransaction();
    m_dragging = m_dragging && m_history.inTransaction();
    if (cut) {
        documentChanged();
    } else if (m_draftAsked && !m_dragging) {
        requestRecompute(); // what was only roughly calculated while dragging
    }
}

bool DocumentModel::hasCuttingParts() const {
    const core::Document& document = m_history.document();
    return std::any_of(document.bodies().begin(), document.bodies().end(),
                       [](const core::Body& body) { return body.hole; }) ||
           std::any_of(document.features().begin(), document.features().end(),
                       [](const core::Feature& step) {
                           return step.type == "combine" && step.texts.count("auto") != 0 &&
                                  step.texts.at("auto") == "yes";
                       });
}

bool DocumentModel::executeWithCuts(std::unique_ptr<core::Command> command,
                                    core::CommandDescription label) {
    m_history.beginTransaction(std::move(label));
    const bool done = m_history.execute(std::move(command));
    if (!done) {
        m_history.cancelTransaction();
        return false;
    }
    finishTransaction();
    return true;
}

void DocumentModel::commitChange() {
    // Pflege P8: a size typed right after the shape was put down on a wall re-seats it, so that
    // its underside stays on the wall; inside this step, so that undo takes both together.
    const std::uint64_t before = m_history.document().revision();
    const bool reseated = reseatFresh();
    finishTransaction();
    if (m_freshSeat) {
        if (reseated) {
            m_freshSeat->revision = m_history.document().revision();
        } else if (m_changeStartRevision != m_freshSeat->revision) {
            m_freshSeat.reset(); // another command happened in between: the seat is forgotten
        }
    }
    if (reseated && m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
}

bool DocumentModel::reseatFresh() {
    if (!m_freshSeat || m_changeStartRevision != m_freshSeat->revision ||
        m_currentFeature != m_freshSeat->feature) {
        return false; // only a size of the shape that was just put down, nothing in between
    }
    const core::Feature* feature = m_history.document().findFeature(m_freshSeat->feature);
    const core::FeatureType* type = feature != nullptr ? m_registry.find(feature->type) : nullptr;
    if (type == nullptr || !feature->params.contains("rotX") || !feature->params.contains("rotY") ||
        !feature->params.contains("rotZ")) {
        return false;
    }
    // The sizes as they are now, worked out from the formulas as typed. A formula that uses a
    // named measure does not evaluate here: no re-seat then, never a guessed size.
    core::ResolvedParams params;
    for (const core::ParamSpec& spec : type->parameters()) {
        const auto found = feature->params.find(spec.name);
        const std::string& expression =
            found != feature->params.end() ? found->second.expression : spec.defaultExpression;
        const std::optional<double> value = core::evaluateExpression(
            expression, spec.kind, {}, m_history.document().settings().defaultUnitMillimetres);
        if (!value) {
            return false;
        }
        params[spec.name] = core::Quantity{*value, core::dimensionOf(spec.kind)};
    }
    for (const char* place : {"x", "y", "z"}) {
        const auto found = params.find(place);
        if (found != params.end()) {
            found->second.value = 0.0; // measured from the foot
        }
    }
    const geo::Point3d centre = type->bodyCentre(params);
    const auto angleOf = [&params](const char* name) {
        const auto found = params.find(name);
        return found != params.end() ? found->second.value : 0.0;
    };
    const geo::Angles hint{angleOf("rotX"), angleOf("rotY"), angleOf("rotZ")};
    writeSeat(m_freshSeat->feature,
              geo::seatOnFace(m_freshSeat->point, m_freshSeat->normal, centre, hint));
    return true;
}

void DocumentModel::cancelChange() {
    m_liveCutTimer.stop();
    m_history.cancelTransaction();
    m_heldPlace.reset();
    m_dragging = false;
    documentChanged();
}

std::optional<std::array<double, 3>> DocumentModel::currentPosition() const {
    const auto& steps = m_history.document().features();
    if (m_currentStep >= 0 && m_currentStep < static_cast<int>(steps.size()) &&
        combines(steps[static_cast<std::size_t>(m_currentStep)])) {
        return positionOfFeature(steps[static_cast<std::size_t>(m_currentStep)]);
    }
    std::array<double, 3> position{0.0, 0.0, 0.0};
    int found = 0;
    for (const QVariant& entry : m_stepValues) {
        const QVariantMap value = entry.toMap();
        const QString name = value[QStringLiteral("name")].toString();
        const int axis = name == QLatin1String("x")   ? 0
                         : name == QLatin1String("y") ? 1
                         : name == QLatin1String("z") ? 2
                                                      : -1;
        if (axis >= 0) {
            position[static_cast<std::size_t>(axis)] = value[QStringLiteral("value")].toDouble();
            ++found;
        }
    }
    if (found != 3) {
        return std::nullopt;
    }
    return position;
}

bool DocumentModel::beginMove() {
    const auto& features = m_history.document().features();
    if (!currentPosition() || m_currentStep < 0 ||
        m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    core::CommandDescription label{
        "moveBody", {{"type", feature.type}, {"number", std::to_string(feature.number)}}};
    if (!feature.outputs.empty()) {
        if (const core::Body* body = m_history.document().findBody(feature.outputs.front())) {
            label.values["name"] = body->name;
        }
    }
    holdCurrentPlace();
    m_history.beginTransaction(std::move(label));
    m_dragging = true;
    return true;
}

bool DocumentModel::moveCurrent(const std::array<std::optional<double>, 3>& position) {
    const auto& features = m_history.document().features();
    if (!currentPosition() || m_currentStep < 0 ||
        m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& current = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureId id = current.id;
    const std::uint64_t before = m_history.document().revision();
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    bool done = true;
    if (combines(current)) {
        // A combined body: every part moves by the same distance, so the first part ends where
        // the person put it (the others keep their distance to it).
        std::vector<const core::Feature*> forms;
        collectForms(current, forms);
        const auto anchor = forms.empty() ? std::nullopt : liveValues(*forms.front());
        if (!anchor) {
            return false;
        }
        for (const core::Feature* form : forms) {
            const auto from = liveValues(*form);
            if (!from) {
                done = false;
                continue;
            }
            for (std::size_t axis = 0; axis < 3; ++axis) {
                if (position[axis]) {
                    const double target = (*from)[axis] + (*position[axis] - (*anchor)[axis]);
                    done = m_history.execute(core::makeSetFeatureValue(
                               form->id, kNames[axis],
                               QString::number(target, 'g', 12).toStdString())) &&
                           done;
                }
            }
        }
        if (m_history.document().revision() != before) {
            documentChanged();
            scheduleLiveCuts();
        }
        return done;
    }
    for (std::size_t axis = 0; axis < 3; ++axis) {
        if (position[axis]) {
            // 12 digits: snapped numbers read back as typed ("12.5", not "12.5000000001").
            done =
                m_history.execute(core::makeSetFeatureValue(
                    id, kNames[axis], QString::number(*position[axis], 'g', 12).toStdString())) &&
                done;
        }
    }
    if (m_history.document().revision() != before) {
        documentChanged();
        scheduleLiveCuts();
    }
    return done;
}

bool DocumentModel::groupCanTurn(const core::Feature& step) const {
    std::vector<const core::Feature*> forms;
    collectForms(step, forms);
    return !forms.empty() && std::all_of(forms.begin(), forms.end(), [](const core::Feature* form) {
        return form->params.contains("rotX") && form->params.contains("rotY") &&
               form->params.contains("rotZ");
    });
}

std::optional<geo::Angles> DocumentModel::currentTurn() const {
    const auto& steps = m_history.document().features();
    if (m_currentStep >= 0 && m_currentStep < static_cast<int>(steps.size()) &&
        combines(steps[static_cast<std::size_t>(m_currentStep)])) {
        // A combined body has no turn of its own: it is turned from "not turned" by the amount
        // dragged, all its parts about the middle of the whole.
        return groupCanTurn(steps[static_cast<std::size_t>(m_currentStep)])
                   ? std::optional<geo::Angles>(geo::Angles{})
                   : std::nullopt;
    }
    geo::Angles angles;
    int found = 0;
    for (const QVariant& entry : m_stepValues) {
        const QVariantMap value = entry.toMap();
        const QString name = value[QStringLiteral("name")].toString();
        double* target = name == QLatin1String("rotX")   ? &angles.x
                         : name == QLatin1String("rotY") ? &angles.y
                         : name == QLatin1String("rotZ") ? &angles.z
                                                         : nullptr;
        if (target != nullptr) {
            *target = value[QStringLiteral("value")].toDouble();
            ++found;
        }
    }
    if (found != 3) {
        return std::nullopt;
    }
    return angles;
}

std::optional<geo::Point3d> DocumentModel::currentTurnCentre() const {
    const auto& features = m_history.document().features();
    if (m_currentStep >= 0 && m_currentStep < static_cast<int>(features.size()) &&
        combines(features[static_cast<std::size_t>(m_currentStep)])) {
        const auto box = currentBodyBounds();
        if (!box || !currentTurn()) {
            return std::nullopt;
        }
        return geo::Point3d{(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                            (box->min.z + box->max.z) / 2.0};
    }
    if (!currentTurn() || m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size()) ||
        !m_result) {
        return std::nullopt;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureType* type = m_registry.find(feature.type);
    const core::FeatureState* state = m_result->state(feature.id);
    if (type == nullptr || state == nullptr || !state->description) {
        return std::nullopt;
    }
    if (isUnturnedPlace(feature)) { // `anchorPlace` writes it down when the turn begins
        if (const auto box = boundsOfFeature(feature)) {
            return geo::Point3d{(box->min.x + box->max.x) / 2.0, (box->min.y + box->max.y) / 2.0,
                                (box->min.z + box->max.z) / 2.0};
        }
    }
    return type->bodyCentre(state->params);
}

bool DocumentModel::beginTurn() {
    const auto& features = m_history.document().features();
    if (!currentTurn() || m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    m_turnGroup.clear();
    if (combines(feature)) {
        const auto centre = currentTurnCentre();
        std::vector<const core::Feature*> forms;
        collectForms(feature, forms);
        if (!centre || !m_result) {
            return false;
        }
        for (const core::Feature* form : forms) {
            const core::FeatureType* type = m_registry.find(form->type);
            const core::FeatureState* state = m_result->state(form->id);
            if (type == nullptr || state == nullptr || !state->description) {
                m_turnGroup.clear();
                return false;
            }
            TurnStart start;
            start.id = form->id;
            static constexpr const char* kPlace[3] = {"x", "y", "z"};
            static constexpr const char* kTurn[3] = {"rotX", "rotY", "rotZ"};
            for (std::size_t i = 0; i < 3; ++i) {
                start.place[i] = form->params.at(kPlace[i]);
                start.turn[i] = form->params.at(kTurn[i]);
                start.placeValue[i] = state->params.at(kPlace[i]).value;
            }
            start.turnValue = core::FeatureType::turnOf(state->params);
            // The middle of the part before its turn, minus its foot.
            core::ResolvedParams atOrigin = state->params;
            for (const char* name : kPlace) {
                atOrigin.at(name).value = 0.0;
            }
            start.centreOffset = type->bodyCentre(atOrigin);
            m_turnGroup.push_back(std::move(start));
        }
        m_turnGroupCentre = *centre;
    }
    core::CommandDescription label{
        "rotateBody", {{"type", feature.type}, {"number", std::to_string(feature.number)}}};
    if (!feature.outputs.empty()) {
        if (const core::Body* body = m_history.document().findBody(feature.outputs.front())) {
            label.values["name"] = body->name;
        }
    }
    const core::FeatureId turned = feature.id;
    holdCurrentPlace();
    m_history.beginTransaction(std::move(label));
    anchorPlace(turned);
    m_dragging = true;
    return true;
}

bool DocumentModel::turnCurrent(const geo::Angles& angles) {
    if (!m_turnGroup.empty() && m_history.inTransaction()) {
        // Every part turns about the same point by the same amount: its own turn changes, and
        // its place so that its middle goes where the turn takes it.
        const std::uint64_t before = m_history.document().revision();
        const bool back = angles.isZero(); // back to the start: as typed
        static constexpr const char* kPlace[3] = {"x", "y", "z"};
        static constexpr const char* kTurn[3] = {"rotX", "rotY", "rotZ"};
        bool done = true;
        for (const TurnStart& part : m_turnGroup) {
            const geo::Angles turned = geo::anglesOf(
                geo::rotationOf(angles) * geo::rotationOf(part.turnValue), part.turnValue);
            const geo::Point3d middle{part.placeValue[0] + part.centreOffset.x,
                                      part.placeValue[1] + part.centreOffset.y,
                                      part.placeValue[2] + part.centreOffset.z};
            const geo::Point3d moved = geo::rotatedAbout(middle, m_turnGroupCentre, angles);
            const double foot[3] = {part.placeValue[0] + moved.x - middle.x,
                                    part.placeValue[1] + moved.y - middle.y,
                                    part.placeValue[2] + moved.z - middle.z};
            const double turnNow[3] = {turned.x, turned.y, turned.z};
            const double turnWas[3] = {part.turnValue.x, part.turnValue.y, part.turnValue.z};
            for (std::size_t i = 0; i < 3; ++i) {
                const bool same = back || std::abs(turnNow[i] - turnWas[i]) < 1e-9;
                done = m_history.execute(core::makeSetFeatureValue(
                           part.id, kTurn[i],
                           same ? part.turn[i].expression : core::numberText(turnNow[i]))) &&
                       done;
                const bool stays = back || std::abs(foot[i] - part.placeValue[i]) < 1e-9;
                done = m_history.execute(core::makeSetFeatureValue(
                           part.id, kPlace[i],
                           stays ? part.place[i].expression : core::numberText(foot[i]))) &&
                       done;
            }
        }
        if (m_history.document().revision() != before) {
            documentChanged();
            scheduleLiveCuts();
        }
        return done;
    }
    const auto& features = m_history.document().features();
    const auto present = currentTurn();
    if (!present || m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureId id = features[static_cast<std::size_t>(m_currentStep)].id;
    const std::uint64_t before = m_history.document().revision();
    const struct {
        const char* name;
        double wanted;
        double now;
    } values[3] = {{"rotX", angles.x, present->x},
                   {"rotY", angles.y, present->y},
                   {"rotZ", angles.z, present->z}};
    bool done = true;
    for (const auto& value : values) {
        if (std::abs(value.wanted - value.now) > 1e-9) {
            // 12 digits: a snapped 45 reads back as "45", not "45.0000000001".
            done = m_history.execute(valueCommand(
                       id, value.name, QString::number(value.wanted, 'g', 12).toStdString())) &&
                   done;
        }
    }
    if (m_history.document().revision() != before) {
        documentChanged();
        scheduleLiveCuts();
    }
    return done;
}

std::optional<geo::Bounds> DocumentModel::boundsOfFeature(const core::Feature& feature) const {
    if (feature.outputs.empty() || !m_result) {
        return std::nullopt;
    }
    const auto found = m_result->bodies.find(feature.outputs.front());
    if (found == m_result->bodies.end() || found->second.stale) {
        return std::nullopt; // the last result of a step that fails now
    }
    try {
        if (found->second.isFree()) {
            return m_meshKernel != nullptr
                       ? std::optional<geo::Bounds>(m_meshKernel->bounds(found->second.mesh))
                       : std::nullopt;
        }
        return m_kernel->exactBounds(found->second.solid);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

std::optional<geo::Bounds> DocumentModel::currentBodyBounds() const {
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return std::nullopt;
    }
    return boundsOfFeature(features[static_cast<std::size_t>(m_currentStep)]);
}

std::optional<geo::Bounds> DocumentModel::placingBodyBounds() const {
    if (!m_placing) {
        return std::nullopt;
    }
    const core::Feature* feature = m_history.document().findFeature(m_placingFeature);
    return feature != nullptr ? boundsOfFeature(*feature) : std::nullopt;
}

std::optional<DocumentModel::ScaleStart>
DocumentModel::scaleStartOf(const core::Feature& feature) const {
    const core::FeatureType* type = m_registry.find(feature.type);
    const core::FeatureState* state = m_result ? m_result->state(feature.id) : nullptr;
    if (type == nullptr || state == nullptr || !state->description) {
        return std::nullopt;
    }
    ScaleStart start;
    start.id = feature.id;
    for (const std::string& name : type->sizeParameters()) {
        const auto value = feature.params.find(name);
        if (value != feature.params.end() && state->params.contains(name)) {
            start.sizes.emplace_back(name, value->second);
        }
    }
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto value = feature.params.find(kNames[axis]);
        const auto worked = state->params.find(kNames[axis]);
        if (value == feature.params.end() || worked == state->params.end()) {
            return std::nullopt;
        }
        start.place[axis] = value->second;
        start.placeValue[axis] = worked->second.value;
    }
    if (start.sizes.empty()) {
        return std::nullopt;
    }
    start.params = state->params;
    return start;
}

bool DocumentModel::canScale() const {
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureType* type =
        m_registry.find(features[static_cast<std::size_t>(m_currentStep)].type);
    return type != nullptr && !type->sizeParameters().empty();
}

bool DocumentModel::beginScale() {
    const auto& features = m_history.document().features();
    if (!currentPosition() || m_currentStep < 0 ||
        m_currentStep >= static_cast<int>(features.size()) || !m_result) {
        return false;
    }
    const core::Feature& feature = features[static_cast<std::size_t>(m_currentStep)];
    // A combined body is made larger as every part it is made of, holes included.
    std::vector<const core::Feature*> forms;
    if (combines(feature)) {
        collectForms(feature, forms);
    } else {
        forms.push_back(&feature);
    }
    std::vector<ScaleStart> starts;
    for (const core::Feature* form : forms) {
        auto start = scaleStartOf(*form);
        if (!start) {
            return false; // a part that has no sizes (a part of a split) cannot be made larger
        }
        starts.push_back(std::move(*start));
    }
    if (starts.empty()) {
        return false;
    }
    m_scale = starts.front();
    m_scaleGroup = std::move(starts);
    core::CommandDescription label{
        "scaleBody",
        {{"type", feature.type}, {"number", std::to_string(feature.number)}, {"value", "100"}}};
    if (!feature.outputs.empty()) {
        if (const core::Body* body = m_history.document().findBody(feature.outputs.front())) {
            label.values["name"] = body->name;
        }
    }
    holdCurrentPlace();
    m_history.beginTransaction(std::move(label));
    m_dragging = true;
    return true;
}

bool DocumentModel::acceptsScaleOf(const ScaleStart& start, double factor) const {
    const core::Feature* feature = m_history.document().findFeature(start.id);
    const core::FeatureType* type = feature != nullptr ? m_registry.find(feature->type) : nullptr;
    if (type == nullptr) {
        return false;
    }
    core::ResolvedParams params = start.params;
    for (const auto& [name, value] : start.sizes) {
        core::Quantity& quantity = params.at(name);
        const double scaled = quantity.value * factor;
        if ((quantity.value > 0.0 && scaled < kSmallestSize) || scaled > kLargestSize) {
            return false;
        }
        quantity.value = scaled;
    }
    return !type->validate(params).has_value();
}

bool DocumentModel::acceptsScale(double factor) const {
    if (!m_scale || !std::isfinite(factor) || !(factor > 0.0)) {
        return false;
    }
    return std::all_of(m_scaleGroup.begin(), m_scaleGroup.end(),
                       [&](const ScaleStart& start) { return acceptsScaleOf(start, factor); });
}

bool DocumentModel::applyScale(const ScaleStart& start, double factor, const geo::Point3d& anchor) {
    const core::FeatureId id = start.id;
    const bool unchanged = std::abs(factor - 1.0) < 1e-12; // back to the start: as typed
    bool done = true;
    for (const auto& [name, value] : start.sizes) {
        const std::optional<std::string> text =
            unchanged ? value.expression
                      : core::scaledExpression(value.expression, value.kind, factor);
        done = text && m_history.execute(core::makeSetFeatureValue(id, name, *text)) && done;
    }
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    const double from[3] = {anchor.x, anchor.y, anchor.z};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const double place = start.placeValue[axis];
        // Grown about its own place on this axis (the bed under a body): the value stays as it
        // was typed, a formula included.
        const double fixed = std::abs(from[axis] - place) < 1e-6 ? place : from[axis];
        const double wanted = fixed + factor * (place - fixed);
        const std::string text = unchanged || std::abs(wanted - place) < 1e-9
                                     ? start.place[axis].expression
                                     : core::numberText(wanted);
        done = m_history.execute(core::makeSetFeatureValue(id, kNames[axis], text)) && done;
    }
    return done;
}

bool DocumentModel::scaleCurrent(double factor, const geo::Point3d& anchor) {
    if (!m_scale || !m_history.inTransaction() || !std::isfinite(factor) || !(factor > 0.0)) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    bool done = true;
    for (const ScaleStart& start : m_scaleGroup) {
        if (m_history.document().findFeature(start.id) == nullptr) {
            return false;
        }
        done = applyScale(start, factor, anchor) && done;
    }
    m_history.setTransactionValue("value", core::numberText(factor * 100.0));
    if (m_history.document().revision() != before) {
        documentChanged();
        scheduleLiveCuts();
    }
    return done;
}

QStringList DocumentModel::fontStyles(const QString& family) const {
    QStringList names;
    for (const geo::FontStyle style : m_kernel->fontStyles(family.toStdString())) {
        names.push_back(QString::fromLatin1(geo::fontStyleName(style)));
    }
    return names;
}

bool DocumentModel::setStepText(int index, const QString& name, const QString& text) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::FeatureId id = features[static_cast<std::size_t>(index)].id;
    const std::uint64_t before = m_history.document().revision();
    // A file from before this kind of step got the text does not have it.
    const core::FeatureType* type = m_registry.find(features[static_cast<std::size_t>(index)].type);
    const std::vector<core::TextFieldSpec> specs =
        type != nullptr ? type->texts() : std::vector<core::TextFieldSpec>{};
    const auto spec = std::find_if(specs.begin(), specs.end(), [&](const core::TextFieldSpec& one) {
        return one.name == name.toStdString();
    });
    if (!m_history.execute(
            spec != specs.end()
                ? core::makeSetFeatureTextOr(id, name.toStdString(), text.toStdString(),
                                             spec->defaultValue)
                : core::makeSetFeatureText(id, name.toStdString(), text.toStdString()))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    return true;
}

namespace {

/// The sketch whose body a step that makes a body from sketches may join or cut: the one it names
/// in "sketch", or for a loft the first of its profiles that lies on a body. Null when none does.
const core::Feature* sketchOnBodyOf(const core::Document& document, const core::Feature& step) {
    std::vector<core::FeatureId> sketches;
    if (step.type == "extrude" || step.type == "sweep") {
        if (const auto word = step.texts.find("sketch"); word != step.texts.end()) {
            sketches.push_back(core::FeatureId{word->second});
        }
    } else if (step.type == "loft") {
        if (const auto word = step.texts.find("sections"); word != step.texts.end()) {
            if (const auto sections = core::decodeLoftSections(word->second)) {
                for (const core::LoftSection& section : *sections) {
                    sketches.push_back(section.sketch);
                }
            }
        }
    }
    for (const core::FeatureId& id : sketches) {
        const core::Feature* sketch = document.findFeature(id);
        if (sketch != nullptr && sketch->inputs.size() == 1) {
            return sketch;
        }
    }
    return nullptr;
}

} // namespace

bool DocumentModel::canCycleExtrudeMode(int index) const {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    return sketchOnBodyOf(m_history.document(), features[static_cast<std::size_t>(index)]) !=
           nullptr;
}

QString DocumentModel::cycleExtrudeMode(int index) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return {};
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    // The body a sketch lies on (the one the pull may join to or cut from), if there is one.
    const core::Feature* sketch = sketchOnBodyOf(m_history.document(), step);
    if (sketch == nullptr) {
        return {};
    }
    const core::BodyId target = sketch->inputs.front();
    const auto word = step.texts.find("mode");
    const std::string now = word != step.texts.end() ? word->second : "new";
    // New body, then joined, then cut out, then new again (decision 3 of AP-2.3).
    const std::string next = now == "new" ? "merge" : now == "merge" ? "subtract" : "new";
    // The distance follows the mode as it does when it is typed: negative cuts into the body.
    const auto distance = step.params.find("distance");
    std::string distanceText;
    if (distance != step.params.end() && isPlainNumber(distance->second.expression)) {
        const double value = std::abs(
            core::evaluateExpression(distance->second.expression, core::QuantityKind::length)
                .value_or(0.0));
        if (value > 0.0) {
            distanceText =
                QString::number(next == "subtract" ? -value : value, 'g', 15).toStdString();
        }
    }
    const core::FeatureId id = step.id;
    const core::BodyId result = step.outputs.empty() ? core::BodyId{} : step.outputs.front();
    m_history.beginTransaction({"setText", {{"name", "mode"}}});
    bool ok =
        m_history.execute(core::makeSetFeatureText(id, "mode", next)) &&
        m_history.execute(core::makeSetFeatureInputs(
            id, next == "new" ? std::vector<core::BodyId>{} : std::vector<core::BodyId>{target}));
    // Joined to a hole or cutting into it, the result is that hole; on its own it is material.
    const core::Body* onto = m_history.document().findBody(target);
    if (ok && onto != nullptr && onto->hole && !result.value.empty()) {
        ok = m_history.execute(core::makeSetBodyHole(result, next != "new"));
    }
    if (ok && !distanceText.empty()) {
        ok = m_history.execute(core::makeSetFeatureValue(id, "distance", distanceText));
    }
    if (!ok) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return QString::fromStdString(next);
}

void DocumentModel::setBodyHole(int index, bool hole) {
    const auto& bodies = m_history.document().bodies();
    if (index < 0 || index >= static_cast<int>(bodies.size())) {
        return;
    }
    const std::uint64_t before = m_history.document().revision();
    const core::Body& body = bodies[static_cast<std::size_t>(index)];
    core::CommandDescription label{hole ? "holeBody" : "solidBody", {{"name", body.name}}};
    if (const core::Feature* maker = m_history.document().findFeature(body.createdBy)) {
        label.values["type"] = maker->type;
        label.values["number"] = std::to_string(maker->number);
    }
    // A hole cuts what it touches, a body that is none any more stops cutting: the cuts change
    // with the mark, in the same step.
    if (executeWithCuts(core::makeSetBodyHole(body.id, hole), std::move(label)) &&
        m_history.document().revision() != before) {
        documentChanged();
    }
}

// --- putting shapes down ---------------------------------------------------------------------

bool DocumentModel::setValueQuietly(const core::FeatureId& id, const char* name, double value) {
    // 'g' with enough digits: the number reads back exactly, and "." is understood everywhere.
    return m_history.execute(valueCommand(id, name, QString::number(value, 'g', 15).toStdString()));
}

std::unique_ptr<core::Command> DocumentModel::valueCommand(const core::FeatureId& id,
                                                           const std::string& name,
                                                           std::string expression) const {
    const core::Feature* step = m_history.document().findFeature(id);
    const core::FeatureType* type = step != nullptr ? m_registry.find(step->type) : nullptr;
    if (type != nullptr && !step->params.contains(name)) {
        for (const core::ParamSpec& spec : type->parameters()) {
            if (spec.name == name) {
                return core::makeSetFeatureValueOr(id, name, std::move(expression),
                                                   {spec.defaultExpression, spec.kind});
            }
        }
    }
    return core::makeSetFeatureValue(id, name, std::move(expression));
}

bool DocumentModel::isUnturnedPlace(const core::Feature& feature) const {
    const core::FeatureState* state = m_result ? m_result->state(feature.id) : nullptr;
    return feature.type == "place" && state != nullptr && state->description &&
           core::FeatureType::turnOf(state->params).isZero();
}

void DocumentModel::anchorPlace(const core::FeatureId& id) {
    const core::Feature* step = m_history.document().findFeature(id);
    if (step == nullptr || !isUnturnedPlace(*step)) {
        return;
    }
    const auto box = boundsOfFeature(*step);
    const auto foot = positionOfFeature(*step);
    if (!box || !foot) {
        return;
    }
    const auto rounded = [](double value) { return std::round(value * 1e3) / 1e3 + 0.0; };
    setValueQuietly(id, "anchorX", rounded((box->min.x + box->max.x) / 2.0 - (*foot)[0]));
    setValueQuietly(id, "anchorY", rounded((box->min.y + box->max.y) / 2.0 - (*foot)[1]));
    setValueQuietly(id, "anchorZ", rounded((box->min.z + box->max.z) / 2.0 - (*foot)[2]));
}

namespace {

// The middle of the box round a freshly made shape minus its foot, worked out from the values a
// new step starts with (all of them plain numbers). Where the shape turns about.
geo::Point3d centreOffsetOfDefaults(const core::FeatureType& type) {
    core::ResolvedParams params;
    for (const core::ParamSpec& spec : type.parameters()) {
        const double value =
            core::evaluateExpression(spec.defaultExpression, spec.kind).value_or(0.0);
        params[spec.name] = core::Quantity{value, core::dimensionOf(spec.kind)};
    }
    for (const char* place : {"x", "y", "z"}) {
        const auto found = params.find(place);
        if (found != params.end()) {
            found->second.value = 0.0; // measured from the foot
        }
    }
    return type.bodyCentre(params);
}

} // namespace

int DocumentModel::startPlacing(const QString& type, bool asHole, double x, double y, double z) {
    const core::FeatureType* featureType = m_registry.find(type.toStdString());
    if (featureType == nullptr) {
        return -1;
    }
    if (m_placing) {
        cancelPlacing();
    }
    // Everything until finishPlacing is one step: "Sphere added".
    m_history.beginTransaction({"addFeature", {{"type", type.toStdString()}}});
    core::FeatureDraft draft = core::defaultDraft(*featureType);
    if (const auto* generator = dynamic_cast<const core::GeneratorType*>(featureType);
        generator != nullptr && draft.params.contains("clearance")) {
        // The play of the printer in use (AP-4.8: a gear turns as printed on this one), as far as
        // the shape allows it.
        double play = printerClearance();
        for (const core::ValueLimits& limit : generator->limits(generator->defaults())) {
            if (limit.name == "clearance") {
                play = std::clamp(play, limit.min, limit.max);
            }
        }
        draft.params["clearance"].expression = QString::number(play, 'g', 6).toStdString();
    }
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        m_history.cancelTransaction();
        return -1;
    }
    setValueQuietly(*id, "x", x);
    setValueQuietly(*id, "y", y);
    setValueQuietly(*id, "z", z);
    if (const core::Feature* made = m_history.document().findFeature(*id);
        made != nullptr && made->outputs.size() > 1) {
        // A box and its lid: each can be moved by a step of its own, as after a split (ADR-0010).
        const std::vector<core::BodyId> parts = made->outputs;
        for (const core::BodyId& part : parts) {
            core::FeatureDraft place = core::defaultDraft(*m_registry.find("place"));
            place.inputs = {part};
            if (!m_history.addFeature(std::move(place))) {
                m_history.cancelTransaction();
                return -1;
            }
        }
    }
    if (asHole) {
        const core::Feature* feature = m_history.document().findFeature(*id);
        if (feature != nullptr && !feature->outputs.empty()) {
            m_history.execute(core::makeSetBodyHole(feature->outputs.front(), true));
        }
    }
    m_placing = true;
    m_placingFeature = *id;
    m_placingZ = z;
    m_placingSurface.clear();
    m_placingOnFace = false;
    m_freshSeat.reset();
    m_placingCentre = centreOffsetOfDefaults(*featureType);
    const int step = stepIndexOf(*id);
    m_currentFeature = *id;
    documentChanged();
    emit placingChanged();
    return step;
}

void DocumentModel::placeAt(double x, double y, double z, const QString& surfaceBody) {
    if (!m_placing) {
        return;
    }
    const core::Feature* feature = m_history.document().findFeature(m_placingFeature);
    if (feature == nullptr) {
        return;
    }
    const bool turns = feature->params.contains("rotX") && feature->params.contains("rotY") &&
                       feature->params.contains("rotZ");
    const std::uint64_t before = m_history.document().revision();
    setValueQuietly(m_placingFeature, "x", x);
    setValueQuietly(m_placingFeature, "y", y);
    setValueQuietly(m_placingFeature, "z", z);
    if (m_placingOnFace) {
        // Back from a wall onto a flat place: the shape stands up again.
        if (turns) {
            for (const char* angle : {"rotX", "rotY", "rotZ"}) {
                setValueQuietly(m_placingFeature, angle, 0.0);
            }
        }
        m_placingOnFace = false;
    }
    m_placingZ = z;
    m_placingSurface = surfaceBody;
    if (m_history.document().revision() != before) {
        documentChanged();
    }
}

void DocumentModel::placeOnFace(const geo::Point3d& point, const geo::Point3d& normal) {
    if (!m_placing) {
        return;
    }
    const core::Feature* feature = m_history.document().findFeature(m_placingFeature);
    if (feature == nullptr || !feature->params.contains("rotX") ||
        !feature->params.contains("rotY") || !feature->params.contains("rotZ")) {
        return;
    }
    const std::uint64_t before = m_history.document().revision();
    m_placingSeatPoint = point;
    m_placingSeatNormal = normal;
    writeSeat(m_placingFeature, geo::seatOnFace(point, normal, m_placingCentre));
    m_placingOnFace = true;
    // The work plane is a height; a wall does not move it.
    m_placingZ = m_workplaneZ;
    m_placingSurface = m_workplaneBody;
    if (m_history.document().revision() != before) {
        documentChanged();
    }
}

bool DocumentModel::finishPlacing() {
    if (!m_placing) {
        return false;
    }
    const bool onFace = m_placingOnFace; // read before anything resets it
    finishTransaction();
    m_placing = false;
    const int placedStep = stepIndexOf(m_placingFeature);
    const core::Feature* placed = m_history.document().findFeature(m_placingFeature);
    const QString placedType = placed != nullptr ? toQString(placed->type) : QString();
    m_workplaneZ = m_placingZ;
    m_workplaneBody = m_placingSurface;
    emit historyChanged();
    emit placingChanged();
    emit workplaneChanged();
    if (placed == nullptr || m_history.document().groupOf(placed->id) == nullptr) {
        emit shapePlaced(placedStep, placedType); // a part has no size to type at once
    }
    // Pflege P8: while nothing else happens, a typed size keeps the underside on the wall.
    if (onFace) {
        m_freshSeat = FreshSeat{m_placingFeature, m_placingSeatPoint, m_placingSeatNormal,
                                m_history.document().revision()};
    } else {
        m_freshSeat.reset();
    }
    return true;
}

void DocumentModel::cancelPlacing() {
    if (!m_placing) {
        return;
    }
    m_liveCutTimer.stop();
    m_history.cancelTransaction();
    m_placing = false;
    m_freshSeat.reset();
    documentChanged();
    emit placingChanged();
}

// --- changing bodies that are already there (AP-1.6e) ---

namespace {

// The text of a value moved by `by` mm: a plain number is a plain number again, a formula stays a
// formula that is moved ("(Width / 2) + 10").
std::string movedExpression(const std::string& expression, double by) {
    if (isPlainNumber(expression)) {
        const double now =
            core::evaluateExpression(expression, core::QuantityKind::length).value_or(0.0);
        return QString::number(now + by, 'g', 12).toStdString();
    }
    return "(" + expression + ") + (" + QString::number(by, 'g', 12).toStdString() + ")";
}

} // namespace

const core::Body* DocumentModel::findBody(const QString& bodyId) const {
    for (const core::Body& body : m_history.document().bodies()) {
        if (toQString(body.id.value) == bodyId) {
            return &body;
        }
    }
    return nullptr;
}

std::optional<geo::Bounds> DocumentModel::bodyBounds(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    return body != nullptr ? shownBounds(body->id) : std::nullopt;
}

std::optional<double> DocumentModel::bodyVolume(const QString& bodyId) const {
    if (const auto free = freeBodyReport(bodyId)) {
        return free->volume;
    }
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result) {
        return std::nullopt;
    }
    const auto found = m_result->bodies.find(body->id);
    if (found == m_result->bodies.end() || found->second.isFree()) {
        return std::nullopt;
    }
    try {
        return m_kernel->measure(found->second.solid).volume;
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

bool DocumentModel::isFreeForm(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result) {
        return false;
    }
    const auto found = m_result->bodies.find(body->id);
    return found != m_result->bodies.end() && found->second.isFree();
}

std::optional<geo::MeshReport> DocumentModel::freeBodyReport(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result || m_meshKernel == nullptr) {
        return std::nullopt;
    }
    const auto found = m_result->bodies.find(body->id);
    if (found == m_result->bodies.end() || found->second.stale || !found->second.isFree()) {
        return std::nullopt;
    }
    try {
        return m_meshKernel->report(found->second.mesh);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

QVariantMap DocumentModel::boundsOfBodies(const QStringList& bodyIds) const {
    std::optional<geo::Bounds> total;
    for (const QString& id : bodyIds) {
        const auto box = bodyBounds(id);
        if (!box) {
            continue;
        }
        if (!total) {
            total = box;
            continue;
        }
        total->min = {std::min(total->min.x, box->min.x), std::min(total->min.y, box->min.y),
                      std::min(total->min.z, box->min.z)};
        total->max = {std::max(total->max.x, box->max.x), std::max(total->max.y, box->max.y),
                      std::max(total->max.z, box->max.z)};
    }
    QVariantMap map;
    map[QStringLiteral("valid")] = total.has_value();
    if (total) {
        map[QStringLiteral("min")] = QVariantList{total->min.x, total->min.y, total->min.z};
        map[QStringLiteral("max")] = QVariantList{total->max.x, total->max.y, total->max.z};
    }
    return map;
}

// x, y and z as they are written in the step now (the last calculation may still be behind a
// drag); a value that is a formula is taken from the last calculation.
std::optional<std::array<double, 3>> DocumentModel::liveValues(const core::Feature& step) const {
    const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
    std::array<double, 3> values{};
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto given = step.params.find(kNames[axis]);
        if (given == step.params.end()) {
            return std::nullopt;
        }
        if (const auto number =
                core::evaluateExpression(given->second.expression, given->second.kind)) {
            values[axis] = *number;
        } else if (state != nullptr && state->params.contains(kNames[axis])) {
            values[axis] = state->params.at(kNames[axis]).value;
        } else {
            return std::nullopt;
        }
    }
    return values;
}

void DocumentModel::collectForms(const core::Feature& step,
                                 std::vector<const core::Feature*>& out) const {
    if (step.params.contains("x") && step.params.contains("y") && step.params.contains("z")) {
        if (std::find(out.begin(), out.end(), &step) == out.end()) {
            out.push_back(&step);
        }
        return;
    }
    if (!combines(step)) {
        return;
    }
    for (const core::BodyId& input : step.inputs) {
        const core::Body* body = m_history.document().findBody(input);
        const core::Feature* maker =
            body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
        if (maker != nullptr && maker != &step) {
            collectForms(*maker, out);
        }
    }
}

std::optional<std::array<double, 3>>
DocumentModel::positionOfFeature(const core::Feature& feature) const {
    if (combines(feature)) {
        std::vector<const core::Feature*> forms;
        collectForms(feature, forms);
        return forms.empty() ? std::nullopt : positionOfFeature(*forms.front());
    }
    const core::FeatureState* state = m_result ? m_result->state(feature.id) : nullptr;
    std::array<double, 3> position{};
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        const auto given = feature.params.find(kNames[axis]);
        if (given == feature.params.end()) {
            return std::nullopt; // this step has no place
        }
        if (state != nullptr) {
            const auto found = state->params.find(kNames[axis]);
            if (found != state->params.end()) {
                position[axis] = found->second.value;
                continue;
            }
        }
        const auto value = core::evaluateExpression(given->second.expression, given->second.kind);
        if (!value) {
            return std::nullopt;
        }
        position[axis] = *value;
    }
    return position;
}

bool DocumentModel::moveBodiesBy(
    const std::vector<std::pair<QString, std::array<double, 3>>>& moves, const char* key) {
    struct Mover {
        core::FeatureId id;
        std::array<double, 3> from;
        std::array<double, 3> delta;
        std::string type;
        std::string name;
    };
    std::vector<Mover> movers;
    std::set<std::string> done;
    // Holes that are shown with a body that was laid down come after the bodies: what moves that
    // body takes them along already.
    auto ordered = moves;
    std::stable_partition(ordered.begin(), ordered.end(), [this](const auto& move) {
        const core::Body* body = findBody(move.first);
        return body == nullptr || !shownPlace(body->id).moved();
    });
    for (auto& [bodyId, delta] : ordered) {
        const core::Body* body = findBody(bodyId);
        if (const core::ShownPlace place =
                body != nullptr ? shownPlace(body->id) : core::ShownPlace{};
            place.moved()) {
            for (const Mover& mover : movers) {
                if (mover.id == place.steps.back()) {
                    for (std::size_t axis = 0; axis < 3; ++axis) {
                        delta[axis] -= mover.delta[axis];
                    }
                }
            }
            const geo::Point3d own =
                geo::applyToDirection(core::inverseOf(place.move), {delta[0], delta[1], delta[2]});
            delta = {own.x, own.y, own.z};
            for (double& along : delta) {
                along = std::abs(along) < 1e-9 ? 0.0 : along;
            }
        }
        const core::Feature* feature =
            body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
        // A step that makes several bodies would move them all: left alone.
        if (feature == nullptr || feature->outputs.size() != 1 ||
            (delta[0] == 0.0 && delta[1] == 0.0 && delta[2] == 0.0)) {
            continue;
        }
        // A combined body moves as the parts it is made of, its holes with it.
        std::vector<const core::Feature*> forms;
        collectForms(*feature, forms);
        for (const core::Feature* form : forms) {
            const auto from = positionOfFeature(*form);
            if (from && done.insert(form->id.value).second) {
                movers.push_back({form->id, *from, delta, feature->type, body->name});
            }
        }
    }
    if (movers.empty()) {
        return false;
    }
    core::CommandDescription label{
        key, {{"count", std::to_string(movers.size())}, {"type", movers.front().type}}};
    if (movers.size() == 1 && !movers.front().name.empty()) {
        label.values["name"] = movers.front().name;
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction(std::move(label));
    static constexpr const char* kNames[3] = {"x", "y", "z"};
    bool ok = true;
    for (const Mover& mover : movers) {
        for (std::size_t axis = 0; axis < 3; ++axis) {
            if (mover.delta[axis] != 0.0) {
                ok = m_history.execute(core::makeSetFeatureValue(
                         mover.id, kNames[axis],
                         QString::number(mover.from[axis] + mover.delta[axis], 'g', 12)
                             .toStdString())) &&
                     ok;
            }
        }
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return ok;
}

bool DocumentModel::dropToBed(const QStringList& bodyIds) {
    std::vector<std::pair<QString, std::array<double, 3>>> moves;
    for (const QString& id : bodyIds) {
        const auto bounds = bodyBounds(id);
        if (bounds && std::abs(bounds->min.z) >= 1e-6) {
            moves.push_back({id, {0.0, 0.0, -bounds->min.z}});
        }
    }
    return moveBodiesBy(moves, "dropBody");
}

bool DocumentModel::canDropToBed(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    const core::Feature* feature =
        body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
    if (feature == nullptr || feature->outputs.size() != 1) {
        return false;
    }
    std::vector<const core::Feature*> forms;
    collectForms(*feature, forms);
    return !forms.empty() &&
           std::all_of(forms.begin(), forms.end(), [this](const core::Feature* form) {
               const auto height = form->params.find("z");
               return height != form->params.end() && isPlainNumber(height->second.expression) &&
                      positionOfFeature(*form).has_value();
           });
}

std::optional<DocumentModel::ShellWall>
DocumentModel::shellWallAt(const QString& bodyId, const std::set<std::uint32_t>& faces,
                           double measured) const {
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result) {
        return std::nullopt;
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end() || made->second.stale) {
        return std::nullopt;
    }
    const auto& steps = m_history.document().features();
    std::optional<ShellWall> found;
    for (std::size_t i = 0; i < steps.size(); ++i) {
        const core::Feature& step = steps[i];
        if (step.type != "shell" || step.suppressed) {
            continue;
        }
        // Its inner faces carry its name, in whatever body they are now.
        const std::string inner = core::elementName(step, "inner");
        const bool here = std::any_of(
            made->second.faces.begin(), made->second.faces.end(), [&](const core::BodyFace& face) {
                return faces.contains(face.faceId) && face.name.starts_with(inner);
            });
        if (!here) {
            continue;
        }
        if (found) {
            return std::nullopt; // two hollows meet here
        }
        for (const char* name : {"thickness", "wallThickness"}) {
            const auto given = step.params.find(name);
            if (given == step.params.end() || !isPlainNumber(given->second.expression)) {
                continue;
            }
            const auto value =
                core::evaluateExpression(given->second.expression, given->second.kind);
            if (value && *value > 0.0 && std::abs(*value - measured) <= 0.03) {
                found = ShellWall{static_cast<int>(i), QString::fromLatin1(name), *value};
                break;
            }
        }
        if (!found) {
            return std::nullopt; // thin for another reason
        }
    }
    return found;
}

bool DocumentModel::alignBodies(const QStringList& bodyIds, int axis, const QString& to) {
    interaction::AlignTo where = interaction::AlignTo::centre;
    if (to == QLatin1String("min")) {
        where = interaction::AlignTo::min;
    } else if (to == QLatin1String("max")) {
        where = interaction::AlignTo::max;
    } else if (to != QLatin1String("centre")) {
        return false;
    }
    std::vector<QString> ids;
    std::vector<interaction::Box3> boxes;
    for (const QString& id : bodyIds) {
        const auto bounds = bodyBounds(id);
        const core::Body* body = findBody(id);
        const core::Feature* feature =
            body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
        // Only bodies that can be moved and are calculated take part.
        if (bounds && feature != nullptr && positionOfFeature(*feature)) {
            ids.push_back(id);
            boxes.push_back({{bounds->min.x, bounds->min.y, bounds->min.z},
                             {bounds->max.x, bounds->max.y, bounds->max.z}});
        }
    }
    const auto offsets = interaction::alignOffsets(boxes, axis, where);
    std::vector<std::pair<QString, std::array<double, 3>>> moves;
    for (std::size_t i = 0; i < ids.size(); ++i) {
        moves.push_back({ids[i], offsets[i]});
    }
    return moveBodiesBy(moves, "alignBodies");
}

void DocumentModel::writeSeat(const core::FeatureId& id, const geo::Seat& seat) {
    setValueQuietly(id, "x", seat.foot.x);
    setValueQuietly(id, "y", seat.foot.y);
    setValueQuietly(id, "z", seat.foot.z);
    setValueQuietly(id, "rotX", seat.turn.x);
    setValueQuietly(id, "rotY", seat.turn.y);
    setValueQuietly(id, "rotZ", seat.turn.z);
}

bool DocumentModel::seatBodyOnFace(const QString& bodyId, const geo::Point3d& point,
                                   const geo::Point3d& normal) {
    const core::Body* body = findBody(bodyId);
    const core::Feature* feature =
        body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
    const core::FeatureType* type = feature != nullptr ? m_registry.find(feature->type) : nullptr;
    const core::FeatureState* state =
        feature != nullptr && m_result ? m_result->state(feature->id) : nullptr;
    if (type == nullptr || state == nullptr || feature->outputs.size() != 1 ||
        feature->type == "place" || // no foot of its own
        !positionOfFeature(*feature) || !feature->params.contains("rotX") ||
        !feature->params.contains("rotY") || !feature->params.contains("rotZ")) {
        return false;
    }
    // The shape turns about the middle of its box: measured from its foot, before the turn.
    core::ResolvedParams params = state->params;
    for (const char* place : {"x", "y", "z"}) {
        const auto found = params.find(place);
        if (found != params.end()) {
            found->second.value = 0.0;
        }
    }
    const geo::Point3d centre = type->bodyCentre(params);
    geo::Angles hint;
    for (const auto& [name, angle] :
         {std::pair{"rotX", &hint.x}, std::pair{"rotY", &hint.y}, std::pair{"rotZ", &hint.z}}) {
        const auto found = state->params.find(name);
        if (found != state->params.end()) {
            *angle = found->second.value;
        }
    }
    const geo::Transform3 back = core::inverseOf(shownPlace(body->id).move);
    const geo::Seat seat =
        geo::seatOnFace(geo::apply(back, point), geo::applyToDirection(back, normal), centre, hint);
    holdPlace(body->id);
    core::CommandDescription label{"seatBody", {{"type", feature->type}}};
    if (!body->name.empty()) {
        label.values["name"] = body->name;
    }
    const std::uint64_t before = m_history.document().revision();
    const core::FeatureId id = feature->id;
    m_history.beginTransaction(std::move(label));
    writeSeat(id, seat);
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

bool DocumentModel::isShownBody(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    return body != nullptr && !m_history.document().consumerOf(body->id);
}

bool DocumentModel::isCalculatedBody(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    return body != nullptr && m_result && m_result->bodies.contains(body->id);
}

QString DocumentModel::orientBody(const QString& bodyId, const std::array<double, 9>& rotation,
                                  const std::array<double, 3>& down, double lift) {
    const core::Body* body = findBody(bodyId);
    const core::Feature* feature =
        body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
    const core::FeatureType* type = feature != nullptr ? m_registry.find(feature->type) : nullptr;
    const core::FeatureState* state =
        feature != nullptr && m_result ? m_result->state(feature->id) : nullptr;
    if (type == nullptr || state == nullptr || !state->description || !isShownBody(bodyId) ||
        m_history.inTransaction()) {
        return {};
    }
    const auto specs = type->parameters();
    const auto has = [&specs](const char* name) {
        return std::any_of(specs.begin(), specs.end(),
                           [name](const core::ParamSpec& spec) { return spec.name == name; });
    };
    // A relief on a face has no place of its own, although its kind of step knows these values.
    const bool own = feature->outputs.size() == 1 && positionOfFeature(*feature) && has("rotX") &&
                     has("rotY") && has("rotZ");
    geo::Point3d foot;
    geo::Point3d pivot;
    geo::Angles now;
    if (own && !isUnturnedPlace(*feature)) {
        const auto position = *positionOfFeature(*feature);
        foot = {position[0], position[1], position[2]};
        now = core::FeatureType::turnOf(state->params);
        pivot = type->bodyCentre(state->params); // the middle of the box before the turn (ADR-0010)
    } else {
        const auto made = m_result->bodies.find(body->id);
        if (made == m_result->bodies.end() || made->second.stale) {
            return {};
        }
        geo::Bounds box;
        try {
            if (made->second.isFree() && m_meshKernel == nullptr) {
                return {};
            }
            box = made->second.isFree() ? m_meshKernel->bounds(made->second.mesh)
                                        : m_kernel->exactBounds(made->second.solid);
        } catch (const geo::GeometryError&) {
            return {};
        }
        const auto middle = [](double low, double high) {
            return std::round((low + high) / 2.0 * 1e3) / 1e3 + 0.0;
        };
        pivot = {middle(box.min.x, box.max.x), middle(box.min.y, box.max.y),
                 middle(box.min.z, box.max.z)};
        if (own) {
            const auto position = *positionOfFeature(*feature);
            foot = {position[0], position[1], position[2]};
        }
    }
    geo::Matrix3 turn;
    for (std::size_t r = 0; r < 3; ++r) {
        for (std::size_t c = 0; c < 3; ++c) {
            turn.m[r][c] = rotation[r * 3 + c];
        }
    }
    // Hundredths of a degree: readable numbers; at 100 mm lever the rounding moves a point by
    // less than 0.02 mm.
    geo::Angles next = geo::anglesOf(turn * geo::rotationOf(now), now);
    for (double* angle : {&next.x, &next.y, &next.z}) {
        *angle = std::round(*angle * 100.0) / 100.0 + 0.0; // never "-0"
    }
    // The suggestion's lift is for a turn about the origin; about `pivot` it is shorter by the
    // height the pivot itself ends at.
    const double pivotEnds = pivot.x * down[0] + pivot.y * down[1] + pivot.z * down[2];
    const double z = std::round((foot.z + lift - pivotEnds - pivot.z) * 1e3) / 1e3 + 0.0;

    core::CommandDescription label{"orientBody", {{"type", feature->type}}};
    if (!body->name.empty()) {
        label.values["name"] = body->name;
    }
    const std::uint64_t before = m_history.document().revision();
    const core::Body looks = *body;
    core::FeatureId id = feature->id;
    const bool chosen = id == m_currentFeature;
    m_history.beginTransaction(std::move(label));
    core::BodyId result = looks.id;
    if (own) {
        anchorPlace(id);
    } else {
        core::FeatureDraft place = core::defaultDraft(*m_registry.find("place"));
        place.inputs = {looks.id};
        const auto added = m_history.addFeature(std::move(place));
        const core::Feature* step = added ? m_history.document().findFeature(*added) : nullptr;
        if (step == nullptr || step->outputs.empty()) {
            m_history.cancelTransaction();
            return {};
        }
        id = *added;
        result = step->outputs.front();
        setValueQuietly(id, "anchorX", pivot.x);
        setValueQuietly(id, "anchorY", pivot.y);
        setValueQuietly(id, "anchorZ", pivot.z);
        core::carryBody(m_history, looks, result);
    }
    setValueQuietly(id, "rotX", next.x);
    setValueQuietly(id, "rotY", next.y);
    setValueQuietly(id, "rotZ", next.z);
    setValueQuietly(id, "z", z);
    if (own) {
        finishTransaction();
    } else if (!finishBodyEdit({looks.id})) {
        return {};
    }
    if (chosen) {
        m_currentFeature = id;
    }
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return toQString(result.value);
}

bool DocumentModel::copyBodies(const QStringList& bodyIds) {
    std::vector<ClipboardEntry> entries;
    std::set<std::string> taken;
    for (const QString& id : bodyIds) {
        const core::Body* body = findBody(id);
        const core::Feature* feature =
            body != nullptr ? m_history.document().findFeature(body->createdBy) : nullptr;
        if (feature == nullptr) {
            continue;
        }
        // Steps that work on other bodies need those: not before combining exists (AP-1.7).
        if (!feature->inputs.empty() || feature->outputs.size() != 1) {
            return false;
        }
        if (!taken.insert(feature->id.value).second) {
            continue;
        }
        ClipboardEntry entry;
        entry.draft.type = feature->type;
        entry.draft.typeVersion = feature->typeVersion;
        entry.draft.label = feature->label;
        entry.draft.params = feature->params;
        entry.draft.texts = feature->texts;
        entry.draft.newBodies = 1;
        entry.name = body->name;
        entry.color = body->color;
        entry.hole = body->hole;
        entries.push_back(std::move(entry));
    }
    if (entries.empty()) {
        return false;
    }
    m_clipboard = std::move(entries);
    m_pasted = 0;
    if (QClipboard* clipboard = systemClipboard()) {
        m_publishedClipboard = clipboardToJson(m_clipboard);
        auto* data = new QMimeData; // the clipboard takes it over
        data->setData(QString::fromLatin1(clipboardMimeType),
                      QByteArray::fromStdString(m_publishedClipboard));
        clipboard->setMimeData(data);
    }
    emit clipboardChanged();
    return true;
}

bool DocumentModel::systemClipboardHasBodies() const {
    const QClipboard* clipboard = systemClipboard();
    return clipboard != nullptr && clipboard->mimeData() != nullptr &&
           clipboard->mimeData()->hasFormat(QString::fromLatin1(clipboardMimeType));
}

// Something another Fission359 copied: pasted like our own copy. Our own copy is not read back.
void DocumentModel::takeSystemClipboard() {
    const QClipboard* clipboard = systemClipboard();
    if (clipboard == nullptr || !systemClipboardHasBodies()) {
        return;
    }
    const std::string text =
        clipboard->mimeData()->data(QString::fromLatin1(clipboardMimeType)).toStdString();
    if (text == m_publishedClipboard) {
        return;
    }
    std::vector<ClipboardEntry> parts = clipboardFromJson(text);
    if (!parts.empty()) {
        m_clipboard = std::move(parts);
        m_publishedClipboard = text;
        m_pasted = 0;
    }
}

QStringList DocumentModel::pasteBodies() {
    QStringList created;
    takeSystemClipboard();
    if (m_clipboard.empty()) {
        return created;
    }
    ++m_pasted;
    const double by = kPasteOffset * m_pasted;
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"pasteBodies",
                                {{"count", std::to_string(m_clipboard.size())},
                                 {"type", m_clipboard.front().draft.type}}});
    for (const ClipboardEntry& entry : m_clipboard) {
        core::FeatureDraft draft = entry.draft;
        for (const char* place : {"x", "y"}) {
            const auto found = draft.params.find(place);
            if (found != draft.params.end()) {
                found->second.expression = movedExpression(found->second.expression, by);
            }
        }
        const auto id = m_history.addFeature(std::move(draft));
        const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
        if (feature == nullptr || feature->outputs.empty()) {
            continue;
        }
        const core::BodyId body = feature->outputs.front();
        if (!entry.name.empty()) {
            m_history.execute(core::makeSetBodyName(body, entry.name));
        }
        m_history.execute(core::makeSetBodyColor(body, entry.color));
        if (entry.hole) {
            m_history.execute(core::makeSetBodyHole(body, true));
        }
        created.push_back(toQString(body.value));
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return created;
}

// --- named measures (AP-2.9) -------------------------------------------------------------------

namespace {

QString kindWord(core::QuantityKind kind) {
    switch (kind) {
    case core::QuantityKind::angle:
        return QStringLiteral("angle");
    case core::QuantityKind::plain:
        return QStringLiteral("plain");
    case core::QuantityKind::length:
        break;
    }
    return QStringLiteral("length");
}

std::optional<core::QuantityKind> kindFromWord(const QString& word) {
    if (word == QLatin1String("length")) {
        return core::QuantityKind::length;
    }
    if (word == QLatin1String("angle")) {
        return core::QuantityKind::angle;
    }
    if (word == QLatin1String("plain")) {
        return core::QuantityKind::plain;
    }
    return std::nullopt;
}

// The name made of what a person typed: letters, digits and _ only, not starting with a digit.
std::string nameFrom(const QString& text) {
    std::string name;
    for (const char c : text.toUtf8().toStdString()) {
        const auto u = static_cast<unsigned char>(c);
        if (std::isalnum(u) != 0 || u == '_' || u >= 0x80) {
            name += c;
        }
    }
    if (name.empty() || (std::isdigit(static_cast<unsigned char>(name.front())) != 0)) {
        name.insert(0, "M");
    }
    return name;
}

// A mistake in a formula for the message catalogue: { code, subject, path }.
QVariantMap expressionErrorMap(const core::ExpressionError& error) {
    QStringList path;
    for (const std::string& step : error.path) {
        path << toQString(step);
    }
    return {{QStringLiteral("code"), QString::fromLatin1(expressionCodeName(error.code))},
            {QStringLiteral("subject"), toQString(error.subject)},
            {QStringLiteral("path"), path}};
}

// Whether measure `at` is another one held back by a limit, "min(Wish, ...)", and the limit counts
// right now: then its comment, which says why, is worth showing.
bool heldBack(const std::vector<core::Parameter>& parameters,
              const std::vector<core::MeasureResult>& results, std::size_t at) {
    const std::string_view text = parameters[at].expression;
    constexpr std::string_view kStart = "min(";
    if (!text.starts_with(kStart)) {
        return false;
    }
    const std::string_view rest = text.substr(kStart.size());
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        const std::string& name = parameters[i].name;
        if (i != at && rest.size() > name.size() && rest.starts_with(name) &&
            (rest[name.size()] == ',' || rest[name.size()] == ';')) {
            return results[i].value && results[at].value->value < results[i].value->value - 1e-9;
        }
    }
    return false;
}

} // namespace

void DocumentModel::rebuildMeasures() {
    const core::Document& document = m_history.document();
    const auto& parameters = document.parameters();
    // The values come from the last calculation: only while it knows these very measures.
    const bool known =
        m_result != nullptr && m_result->measures.results.size() == parameters.size();
    QVariantList list;
    for (std::size_t i = 0; i < parameters.size(); ++i) {
        const core::Parameter& parameter = parameters[i];
        QVariantMap entry;
        entry[QStringLiteral("index")] = static_cast<int>(i);
        entry[QStringLiteral("name")] = toQString(parameter.name);
        entry[QStringLiteral("expression")] = toQString(parameter.expression);
        entry[QStringLiteral("comment")] = toQString(parameter.comment);
        entry[QStringLiteral("kind")] = kindWord(parameter.kind);
        entry[QStringLiteral("unit")] =
            parameter.kind == core::QuantityKind::length  ? QStringLiteral("mm")
            : parameter.kind == core::QuantityKind::angle ? QStringLiteral("\u00B0")
                                                          : QString();
        bool valid = false;
        if (known) {
            const core::MeasureResult& result = m_result->measures.results[i];
            if (result.name == parameter.name && result.value) {
                valid = true;
                entry[QStringLiteral("value")] = result.value->value;
            } else if (result.name == parameter.name && result.error) {
                entry[QStringLiteral("error")] = expressionErrorMap(*result.error);
            }
        }
        entry[QStringLiteral("valid")] = valid;
        entry[QStringLiteral("limited")] =
            valid && heldBack(parameters, m_result->measures.results, i);
        const core::Document::MeasureUse use = document.usesOfParameter(parameter.name);
        QVariantList steps;
        QVariantList numbers;
        for (const std::size_t step : use.steps) {
            steps.push_back(static_cast<int>(step));
            numbers.push_back(document.features()[step].number);
        }
        QStringList byMeasures;
        for (const std::size_t other : use.measures) {
            byMeasures << toQString(parameters[other].name);
        }
        entry[QStringLiteral("usedIn")] = steps;
        entry[QStringLiteral("usedInNumbers")] = numbers;
        entry[QStringLiteral("usedByMeasures")] = byMeasures;
        if (parameter.slider) {
            QVariantMap slider;
            slider[QStringLiteral("min")] = parameter.slider->min;
            slider[QStringLiteral("max")] = parameter.slider->max;
            slider[QStringLiteral("step")] = parameter.slider->step;
            entry[QStringLiteral("slider")] = slider;
        }
        list.push_back(entry);
    }
    if (m_numbers != nullptr) {
        QStringList names;
        for (const core::Parameter& parameter : parameters) {
            names << toQString(parameter.name);
        }
        m_numbers->setMeasureNames(names);
    }
    if (list != m_measureList) {
        m_measureList = list;
        emit measuresChanged();
    }
    rebuildVariants();
}

void DocumentModel::rebuildVariants() {
    const core::Document& document = m_history.document();
    QVariantList list;
    for (std::size_t i = 0; i < document.variants().size(); ++i) {
        // Also the variants that are not shown: a formula that stopped working is told at once
        // and not only when the person switches to it.
        const core::MeasureResolution resolved = core::resolveMeasures(
            document.measureDefinitions(i), document.settings().defaultUnitMillimetres);
        QVariantList problems;
        for (const core::MeasureResult& result : resolved.results) {
            if (result.error) {
                QVariantMap problem = expressionErrorMap(*result.error);
                problem[QStringLiteral("measure")] = toQString(result.name);
                problems.push_back(problem);
            }
        }
        QVariantMap entry;
        entry[QStringLiteral("index")] = static_cast<int>(i);
        entry[QStringLiteral("name")] = toQString(document.variants()[i].name);
        entry[QStringLiteral("active")] = document.activeVariant() == i;
        entry[QStringLiteral("problems")] = problems;
        list.push_back(entry);
    }
    if (list != m_variantList) {
        m_variantList = list;
        emit variantsChanged();
    }
}

bool DocumentModel::changeVariants(std::unique_ptr<core::Command> command) {
    if (m_history.inTransaction()) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(std::move(command))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged();
        emit historyChanged();
    }
    return true;
}

QString DocumentModel::addVariant(const QString& base) {
    const core::Document& document = m_history.document();
    QStringList names;
    for (int n = 1; names.size() < (document.variants().empty() ? 2 : 1); ++n) {
        const QString name = base.trimmed() + QLatin1Char(' ') + QString::number(n);
        if (!document.indexOfVariant(name.toStdString())) {
            names << name;
        }
    }
    const bool added = changeVariants(
        core::makeAddVariant(names.last().toStdString(), names.first().toStdString()));
    return added ? names.last() : QString();
}

QString DocumentModel::renameVariant(int index, const QString& name) {
    const std::string typed = name.trimmed().toStdString();
    if (index < 0 || typed.empty()) {
        return QStringLiteral("invalidName");
    }
    const auto other = m_history.document().indexOfVariant(typed);
    if (other && *other != static_cast<std::size_t>(index)) {
        return QStringLiteral("duplicateName");
    }
    return changeVariants(core::makeRenameVariant(static_cast<std::size_t>(index), typed))
               ? QString()
               : QStringLiteral("invalidName");
}

bool DocumentModel::removeVariant(int index) {
    return index >= 0 && changeVariants(core::makeRemoveVariant(static_cast<std::size_t>(index)));
}

bool DocumentModel::activateVariant(int index) {
    return index >= 0 && changeVariants(core::makeActivateVariant(static_cast<std::size_t>(index)));
}

QString DocumentModel::addMeasure(const QString& name, const QString& expression,
                                  const QString& kind) {
    const std::string typed = name.toStdString();
    const auto quantity = kindFromWord(kind);
    if (!core::isValidMeasureName(typed) || !quantity) {
        return QStringLiteral("invalidName");
    }
    if (m_history.document().findParameter(typed) != nullptr) {
        return QStringLiteral("duplicateName");
    }
    if (!m_history.execute(
            core::makeAddParameter({typed, expression.toStdString(), *quantity, ""}))) {
        return QStringLiteral("invalidName");
    }
    rebuildMeasures();
    documentChanged(); // its value is worked out by the calculation
    emit historyChanged();
    return {};
}

QString DocumentModel::suggestMeasureName(const QString& base) const {
    const std::string stem = nameFrom(base);
    std::string name = stem;
    for (int n = 2; m_history.document().findParameter(name) != nullptr; ++n) {
        name = stem + std::to_string(n);
    }
    return toQString(name);
}

QVariantMap DocumentModel::measureUses(const QString& name) const {
    const core::Document& document = m_history.document();
    const core::Document::MeasureUse use = document.usesOfParameter(name.toStdString());
    QVariantList steps;
    QVariantList numbers;
    for (const std::size_t step : use.steps) {
        steps.push_back(static_cast<int>(step));
        numbers.push_back(document.features()[step].number);
    }
    QStringList measures;
    for (const std::size_t other : use.measures) {
        measures << toQString(document.parameters()[other].name);
    }
    QStringList variants;
    for (const std::size_t variant : use.variants) {
        variants << toQString(document.variants()[variant].name);
    }
    return {{QStringLiteral("steps"), steps},
            {QStringLiteral("numbers"), numbers},
            {QStringLiteral("measures"), measures},
            {QStringLiteral("variants"), variants}};
}

bool DocumentModel::removeMeasure(const QString& name) {
    if (!m_history.execute(core::makeRemoveParameter(name.toStdString()))) {
        return false;
    }
    rebuildMeasures();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::setMeasureExpression(const QString& name, const QString& expression) {
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(
            core::makeSetParameterExpression(name.toStdString(), expression.toStdString()))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged();
    }
    return true;
}

bool DocumentModel::setMeasureComment(const QString& name, const QString& comment) {
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(
            core::makeSetParameterComment(name.toStdString(), comment.toStdString()))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged(false); // a comment is no geometry
    }
    return true;
}

QString DocumentModel::renameMeasure(const QString& name, const QString& newName) {
    const std::string typed = newName.toStdString();
    if (!core::isValidMeasureName(typed)) {
        return QStringLiteral("invalidName");
    }
    const auto other = m_history.document().indexOfParameter(typed);
    const auto own = m_history.document().indexOfParameter(name.toStdString());
    if (other && own && *other != *own) {
        return QStringLiteral("duplicateName");
    }
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(core::makeRenameMeasureEverywhere(name.toStdString(), typed))) {
        return QStringLiteral("invalidName");
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged();
        emit historyChanged();
    }
    return {};
}

bool DocumentModel::setMeasureSlider(const QString& name, double min, double max, double step) {
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(
            core::makeSetParameterSlider(name.toStdString(), core::SliderRange{min, max, step}))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged(false);
        emit historyChanged();
    }
    return true;
}

bool DocumentModel::clearMeasureSlider(const QString& name) {
    const std::uint64_t before = m_history.document().revision();
    if (!m_history.execute(core::makeSetParameterSlider(name.toStdString(), std::nullopt))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged(false);
        emit historyChanged();
    }
    return true;
}

QString DocumentModel::saveStepValueAsMeasure(int stepIndex, const QString& field,
                                              const QString& suggestedName) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return {};
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const auto value = step.params.find(field.toStdString());
    if (value == step.params.end()) {
        return {};
    }
    const QString name = suggestMeasureName(suggestedName);
    // The measure takes the formula as it stands (a number keeps its unit and its commas).
    std::string expression = value->second.expression;
    if (expression.empty()) {
        expression = "0";
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"saveMeasure", {{"name", name.toStdString()}}});
    const bool added = m_history.execute(core::makeAddParameter(
        {name.toStdString(), expression, value->second.kind, std::string()}));
    const bool replaced = added && m_history.execute(core::makeSetFeatureValue(
                                       step.id, field.toStdString(), name.toStdString()));
    if (!replaced) {
        m_history.cancelTransaction();
        return {};
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        rebuildMeasures();
        documentChanged();
    }
    emit historyChanged();
    return name;
}

QString DocumentModel::addImportedFile(const QString& fileName, std::vector<std::uint8_t> bytes,
                                       bool iges, const std::vector<ImportedBodyInfo>& bodies) {
    if (bodies.empty() || m_registry.find("import") == nullptr) {
        return {};
    }
    std::vector<core::ImportedPart> parts;
    for (std::size_t i = 0; i < bodies.size(); ++i) {
        core::FeatureDraft draft = core::defaultDraft(*m_registry.find("import"));
        draft.params["part"].expression = std::to_string(i + 1);
        draft.texts["format"] = iges ? "iges" : "step";
        parts.push_back({std::move(draft), bodies[i].name, bodies[i].color});
    }
    const std::uint64_t before = m_history.document().revision();
    const std::size_t steps = m_history.document().features().size();
    if (!m_history.execute(
            core::makeImportFile(fileName.toStdString(), std::move(bytes), std::move(parts)))) {
        return {};
    }
    QString asset;
    const auto& features = m_history.document().features();
    if (features.size() > steps) {
        asset = toQString(features[steps].texts.at("asset"));
    }
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return asset;
}

QString DocumentModel::addImportedSketch(const QString& fileName, std::vector<std::uint8_t> bytes,
                                         core::SketchData sketch) {
    const core::FeatureType* type = m_registry.find("sketch");
    if (type == nullptr || sketch.elements.empty() || !sketch.consistent()) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.sketch = std::move(sketch);
    std::vector<core::ImportedPart> parts;
    parts.push_back({std::move(draft), {}, std::nullopt});
    const std::uint64_t before = m_history.document().revision();
    const std::size_t steps = m_history.document().features().size();
    if (!m_history.execute(
            core::makeImportFile(fileName.toStdString(), std::move(bytes), std::move(parts)))) {
        return {};
    }
    QString asset;
    const auto& features = m_history.document().features();
    if (features.size() > steps) {
        asset = toQString(features[steps].texts.at("asset"));
    }
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return asset;
}

namespace {

// The radius a relief needs when the one it has is too small for its shape and width (a little more
// than the smallest that works); nothing when it fits.
std::optional<double> radiusForRelief(const core::FeatureType& type, const core::Feature& step,
                                      core::ResolvedParams params, const core::AssetMap& assets) {
    type.addDerived(step, assets, params);
    const auto issue = type.validate(params);
    if (!issue || issue->subject != "radius") {
        return std::nullopt;
    }
    const auto smallest = issue->numbers.find("minRadius");
    return smallest != issue->numbers.end() ? std::optional(std::ceil(smallest->second * 1.25))
                                            : std::nullopt;
}

// A length as a value of a step: to a millionth of a millimetre, never with an exponent.
std::string lengthText(double value) {
    QString text = QString::number(value, 'f', 6);
    while (text.endsWith(QLatin1Char('0'))) {
        text.chop(1);
    }
    if (text.endsWith(QLatin1Char('.'))) {
        text.chop(1);
    }
    return text == QLatin1String("-0") ? "0" : text.toStdString();
}

// How many millimetres one of the unit is; 0 for a word that is no unit of a mesh.
double millimetresOf(const std::string& unit) {
    static const std::map<std::string, double> kUnits{
        {"mm", 1.0}, {"cm", 10.0}, {"in", 25.4}, {"m", 1000.0}, {"um", 0.001}};
    const auto known = kUnits.find(unit);
    return known != kUnits.end() ? known->second : 0.0;
}

} // namespace

QString DocumentModel::addPictureRelief(const QString& fileName, std::vector<std::uint8_t> picture,
                                        const QString& use, const QString& shape, double size) {
    const core::FeatureType* type = m_registry.find("heightmap");
    if (type == nullptr || !(size > 0.0)) {
        return {};
    }
    const bool lithophane = use == QLatin1String("lithophane");
    const auto text = [](double value) { return QString::number(value, 'g', 12).toStdString(); };
    // Thicknesses are whole layers of the printer.
    const double layer = printerLayerHeight() > 0.0 ? printerLayerHeight() : 0.2;
    const auto layers = [layer](double thickness) {
        return std::max(1.0, std::round(thickness / layer)) * layer;
    };
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.texts["use"] = lithophane ? "lithophane" : "relief";
    draft.texts["shape"] = shape.toStdString();
    draft.texts["invert"] = lithophane ? "true" : "false"; // against the light, dark is thick
    draft.params["pointSpacing"].expression = text(nozzle() / 2.0);
    if (lithophane) {
        draft.params["minThickness"].expression = text(layers(2.0 * nozzle()));
        draft.params["maxThickness"].expression = text(layers(8.0 * nozzle()));
        draft.params["frameWidth"].expression = "3";
    } else {
        draft.params["maxThickness"].expression = text(layers(2.0));
    }
    if (shape == QLatin1String("cylinder")) {
        draft.params["radius"].expression = text(size / 2.0);
    } else {
        draft.params["width"].expression = text(size);
        core::ResolvedParams params;
        for (const core::ParamSpec& spec : type->parameters()) {
            params[spec.name] = core::Quantity{
                core::evaluateExpression(draft.params.at(spec.name).expression, spec.kind)
                    .value_or(0.0),
                core::dimensionOf(spec.kind)};
        }
        core::Feature step;
        step.texts = draft.texts;
        step.texts["asset"] = "picture";
        const core::AssetMap assets{{"picture", std::make_shared<const core::Bytes>(picture)}};
        if (const auto radius = radiusForRelief(*type, step, std::move(params), assets)) {
            draft.params["radius"].expression = text(*radius);
        }
    }
    std::vector<core::ImportedPart> parts;
    parts.push_back({std::move(draft), {}, std::nullopt});
    const std::size_t steps = m_history.document().features().size();
    if (!m_history.execute(
            core::makeImportFile(fileName.toStdString(), std::move(picture), std::move(parts)))) {
        return {};
    }
    documentChanged();
    const auto& features = m_history.document().features();
    return features.size() > steps && !features[steps].outputs.empty()
               ? toQString(features[steps].outputs.front().value)
               : QString();
}

namespace {

geo::Point3d alongFace(const core::SketchPlane& plane, double a, double b) {
    const geo::Point3d u = plane.uAxis();
    const geo::Point3d v = plane.vAxis();
    return {a * u.x + b * v.x, a * u.y + b * v.y, a * u.z + b * v.z};
}

} // namespace

std::optional<DocumentModel::ReliefFace> DocumentModel::reliefFace(const QString& bodyId,
                                                                   int faceNumber) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || !m_result || usedUp(target->id)) {
        return std::nullopt;
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end() || made->second.isFree() ||
        !faceIsFlat(bodyId, faceNumber)) {
        return std::nullopt;
    }
    try {
        const auto number = static_cast<std::uint32_t>(faceNumber);
        const core::BodyLooks looks =
            core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
        const auto found =
            std::find_if(looks.faces.begin(), looks.faces.end(),
                         [&](const core::NamedLook& face) { return face.id == number; });
        if (found == looks.faces.end()) {
            return std::nullopt;
        }
        auto ref = core::makeRef(
            looks, core::ElementKind::face, found->id,
            core::placementOf(m_history.document(), m_registry, m_result->features, found->name));
        if (!ref) {
            return std::nullopt; // without a name it could not be found again
        }
        // Upright: the top of the picture points up on a wall, away from the front lying down.
        const geo::FlatFace face = m_kernel->flatFace(made->second.solid, number);
        const core::SketchPlane plane =
            core::planeOnFace(face.centre, face.normal, face.longestEdge);
        const bool wall = std::abs(face.normal.z) < 0.7;
        double turn = 0.0;
        double best = -2.0;
        constexpr double kQuarters[4][3] = {
            {0.0, 0.0, 1.0}, {90.0, -1.0, 0.0}, {180.0, 0.0, -1.0}, {270.0, 1.0, 0.0}};
        for (const auto& [degrees, a, b] : kQuarters) {
            const geo::Point3d top = alongFace(plane, a, b);
            const double fits = wall ? top.z : top.y;
            if (fits > best + 1e-6) {
                best = fits;
                turn = degrees;
            }
        }
        return ReliefFace{target->id, std::move(*ref), turn};
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

QVariantMap DocumentModel::reliefRoom(const QString& bodyId, int faceNumber) const {
    QVariantMap room{{QStringLiteral("ok"), false}};
    const auto where = reliefFace(bodyId, faceNumber);
    if (!where || !m_scene) {
        return room;
    }
    const auto drawn = std::ranges::find_if(m_scene->bodies, [&](const render::RenderBody& body) {
        return body.id == where->body.value;
    });
    if (drawn == m_scene->bodies.end()) {
        return room;
    }
    const auto number = static_cast<std::uint32_t>(faceNumber);
    const geo::FlatFace face = m_kernel->flatFace(m_result->bodies.at(where->body).solid, number);
    const core::SketchPlane plane = core::planeOnFace(face.centre, face.normal, face.longestEdge);
    const geo::Point3d u = plane.uAxis();
    const geo::Point3d v = plane.vAxis();
    // From the middle of the face, where the picture starts, to the nearer end.
    double low[2] = {0.0, 0.0};
    double high[2] = {0.0, 0.0};
    const geo::TriangleMesh& mesh = drawn->geometry();
    for (std::size_t i = 0; i < mesh.indices.size(); ++i) {
        if (mesh.faceIds[i / 3] != number) {
            continue;
        }
        const geo::Point3f& p = mesh.positions[mesh.indices[i]];
        const geo::Point3d d{p.x - face.centre.x, p.y - face.centre.y, p.z - face.centre.z};
        const double at[2] = {d.x * u.x + d.y * u.y + d.z * u.z, d.x * v.x + d.y * v.y + d.z * v.z};
        for (int k = 0; k < 2; ++k) {
            low[k] = std::min(low[k], at[k]);
            high[k] = std::max(high[k], at[k]);
        }
    }
    const double sizes[2] = {2.0 * std::min(-low[0], high[0]), 2.0 * std::min(-low[1], high[1])};
    if (!(sizes[0] > 0.0) || !(sizes[1] > 0.0)) {
        return room;
    }
    const bool lying = where->turn == 90.0 || where->turn == 270.0;
    room[QStringLiteral("ok")] = true;
    room[QStringLiteral("body")] = bodyId;
    room[QStringLiteral("face")] = faceNumber;
    room[QStringLiteral("width")] = sizes[lying ? 1 : 0];
    room[QStringLiteral("height")] = sizes[lying ? 0 : 1];
    return room;
}

QString DocumentModel::addFaceRelief(const QString& fileName, std::vector<std::uint8_t> picture,
                                     const ReliefFace& where, const QString& side, double width) {
    const core::FeatureType* type = m_registry.find("heightmap");
    const core::Body* target = m_history.document().findBody(where.body);
    // The body may have been changed while the picture was read: the face is found by its name.
    if (type == nullptr || !(width > 0.0) || target == nullptr || usedUp(where.body)) {
        return {};
    }
    const double layer = printerLayerHeight() > 0.0 ? printerLayerHeight() : 0.2;
    core::FeatureDraft draft = core::defaultDraft(*type);
    for (const char* name : {"x", "y", "z", "rotX", "rotY", "rotZ"}) {
        draft.params.erase(name); // its place is the one on the face: it moves with the body
    }
    draft.texts["side"] = side == QLatin1String("engraved") ? "engraved" : "raised";
    draft.params["width"].expression = lengthText(width);
    draft.params["maxThickness"].expression =
        lengthText(std::max(1.0, std::round(1.0 / layer)) * layer);
    draft.params["pointSpacing"].expression = lengthText(nozzle() / 2.0);
    draft.params["turn"].expression = lengthText(where.turn);
    draft.inputs = {where.body};
    draft.refs["face"] = {where.face};
    draft.newBodies = 1;
    std::vector<core::ImportedPart> parts;
    parts.push_back({std::move(draft), target->name, target->color});
    const core::Body before = *target;
    auto put = core::makeImportFile(fileName.toStdString(), std::move(picture), std::move(parts));
    m_history.beginTransaction(put->describe());
    if (!m_history.execute(std::move(put))) {
        m_history.cancelTransaction();
        return {};
    }
    const std::vector<core::BodyId> now = core::bodyNow(m_history.document(), before.id);
    if (now.size() != 1 || now.front() == before.id) {
        m_history.cancelTransaction();
        return {};
    }
    core::carryBody(m_history, before, now.front());
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(now.front().value);
}

QVariantList DocumentModel::reliefHandles(const core::Feature& feature,
                                          const core::FeatureState& state) const {
    QVariantList handles;
    const auto number = [&](const char* name) {
        const auto found = state.params.find(name);
        return found == state.params.end() ? 0.0 : found->second.value;
    };
    const auto lies = state.refs.find("face");
    const auto body =
        feature.inputs.empty() ? m_result->bodies.end() : m_result->bodies.find(feature.inputs[0]);
    if (lies == state.refs.end() || lies->second.empty() || lies->second.front().id == 0 ||
        body == m_result->bodies.end() || body->second.isFree() || !(number("width") > 0.0)) {
        return handles;
    }
    try {
        const geo::FlatFace face = m_kernel->flatFace(body->second.solid, lies->second.front().id);
        const core::SketchPlane plane =
            core::planeOnFace(face.centre, face.normal, face.longestEdge);
        const geo::Point3d middle = plane.toWorld({number("u"), number("v")});
        const double turn = number("turn") * std::numbers::pi / 180.0;
        const geo::Point3d right = alongFace(plane, std::cos(turn), std::sin(turn));
        const auto side = feature.texts.find("side");
        const bool engraved = side != feature.texts.end() && side->second == "engraved";
        const double thick = number("maxThickness");
        const double half = number("width") / 2.0;
        const auto put = [&](const char* name, const geo::Point3d& from, double along, double rise,
                             const geo::Point3d& way, double travel) {
            QVariantMap entry;
            entry[QStringLiteral("parameter")] = QString::fromLatin1(name);
            entry[QStringLiteral("kind")] = QStringLiteral("distance");
            entry[QStringLiteral("role")] = QStringLiteral("size");
            entry[QStringLiteral("x")] = middle.x + along * from.x + rise * face.normal.x;
            entry[QStringLiteral("y")] = middle.y + along * from.y + rise * face.normal.y;
            entry[QStringLiteral("z")] = middle.z + along * from.z + rise * face.normal.z;
            entry[QStringLiteral("dx")] = way.x;
            entry[QStringLiteral("dy")] = way.y;
            entry[QStringLiteral("dz")] = way.z;
            entry[QStringLiteral("sign")] = 1.0;
            entry[QStringLiteral("travel")] = travel;
            entry[QStringLiteral("rise")] = 0.0;
            entry[QStringLiteral("riseDx")] = 0.0;
            entry[QStringLiteral("riseDy")] = 0.0;
            entry[QStringLiteral("riseDz")] = 1.0;
            entry[QStringLiteral("extent")] = 0.0;
            entry[QStringLiteral("value")] = number(name);
            handles.push_back(entry);
        };
        const geo::Point3d left{-right.x, -right.y, -right.z};
        const geo::Point3d& out = face.normal;
        const geo::Point3d in{-out.x, -out.y, -out.z};
        const double top = engraved ? 0.0 : thick;
        put("width", right, half, top, right, 0.5);
        put("width", left, half, top, left, 0.5);
        put("maxThickness", right, 0.0, engraved ? -thick : thick, engraved ? in : out, 1.0);
        // The place: two dots half way out, each along its way of the face.
        const geo::Point3d u = plane.uAxis();
        const geo::Point3d v = plane.vAxis();
        put("u", u, half / 2.0, top, u, 1.0);
        put("v", v, half / 2.0, top, v, 1.0);
    } catch (const geo::GeometryError&) {
        handles.clear();
    }
    return handles;
}

bool DocumentModel::setReliefWord(int stepIndex, const QString& name, const QString& value) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    core::Feature step = features[static_cast<std::size_t>(stepIndex)]; // a copy to try it out
    const core::FeatureType* type = m_registry.find(step.type);
    if (type == nullptr || step.type != "heightmap") {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"changeRelief", {}});
    if (!m_history.execute(
            core::makeSetFeatureText(step.id, name.toStdString(), value.toStdString()))) {
        m_history.cancelTransaction();
        return false;
    }
    step.texts[name.toStdString()] = value.toStdString();
    const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
    if (name == QLatin1String("shape") && state != nullptr && state->params.contains("radius")) {
        if (const auto radius =
                radiusForRelief(*type, step, state->params, m_history.document().assets())) {
            m_history.execute(core::makeSetFeatureValue(
                step.id, "radius", QString::number(*radius, 'g', 12).toStdString()));
        }
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

QStringList DocumentModel::addImportedMeshes(const QString& fileName,
                                             std::vector<ImportedMeshInfo> bodies) {
    const core::FeatureType* type = m_registry.find("importMesh");
    if (type == nullptr || bodies.empty()) {
        return {};
    }
    geo::Bounds all = bodies.front().box;
    for (const ImportedMeshInfo& body : bodies) {
        all.min = {std::min(all.min.x, body.box.min.x), std::min(all.min.y, body.box.min.y),
                   std::min(all.min.z, body.box.min.z)};
        all.max = {std::max(all.max.x, body.box.max.x), std::max(all.max.y, body.box.max.y),
                   std::max(all.max.z, body.box.max.z)};
    }
    const std::uint64_t before = m_history.document().revision();
    const std::string asset =
        QFileInfo(fileName).completeBaseName().toStdString() + geo::kMeshFileExtension;
    QStringList assets;
    m_history.beginTransaction(
        {"importFile",
         {{"file", fileName.toStdString()}, {"count", std::to_string(bodies.size())}}});
    for (ImportedMeshInfo& body : bodies) {
        core::FeatureDraft draft = core::defaultDraft(*type);
        draft.params["x"].expression = lengthText(-(all.min.x + all.max.x) / 2.0);
        draft.params["y"].expression = lengthText(-(all.min.y + all.max.y) / 2.0);
        draft.params["z"].expression = lengthText(-all.min.z);
        draft.params["anchorX"].expression = lengthText((body.box.min.x + body.box.max.x) / 2.0);
        draft.params["anchorY"].expression = lengthText((body.box.min.y + body.box.max.y) / 2.0);
        draft.params["anchorZ"].expression = lengthText((body.box.min.z + body.box.max.z) / 2.0);
        std::vector<core::ImportedPart> parts;
        parts.push_back({std::move(draft), body.name, body.color});
        if (!m_history.execute(
                core::makeImportFile(asset, std::move(body.file), std::move(parts)))) {
            m_history.cancelTransaction();
            return {};
        }
        assets << toQString(m_history.document().features().back().texts.at("asset"));
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return assets;
}

bool DocumentModel::setMeshUnit(const QStringList& assets, const QString& unit) {
    const std::string word = unit.toStdString();
    const double wanted = millimetresOf(word);
    if (wanted == 0.0) {
        return false;
    }
    struct Change {
        core::FeatureId step;
        std::string value; // empty: the unit itself
        std::string text;
    };
    std::vector<Change> changes;
    QString file;
    for (const core::Feature& feature : m_history.document().features()) {
        const auto asset = feature.texts.find("asset");
        if (feature.type != "importMesh" || asset == feature.texts.end() ||
            !assets.contains(toQString(asset->second))) {
            continue;
        }
        const auto given = feature.texts.find("unit");
        const double present = millimetresOf(given != feature.texts.end() ? given->second : "mm");
        if (present == 0.0 || present == wanted) {
            continue;
        }
        file = toQString(asset->second);
        changes.push_back({feature.id, {}, word});
        for (const char* name : {"x", "y", "z", "anchorX", "anchorY", "anchorZ"}) {
            const auto value = feature.params.find(name);
            if (value == feature.params.end() || !isPlainNumber(value->second.expression)) {
                continue;
            }
            const QString number = toQString(value->second.expression)
                                       .trimmed()
                                       .replace(QLatin1Char(','), QLatin1Char('.'))
                                       .remove(QLatin1Char(' '));
            changes.push_back({feature.id, name, lengthText(number.toDouble() * wanted / present)});
        }
    }
    if (changes.empty()) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"importUnit", {{"file", file.toStdString()}}});
    for (const Change& change : changes) {
        m_history.execute(change.value.empty()
                              ? core::makeSetFeatureText(change.step, "unit", change.text)
                              : core::makeSetFeatureValue(change.step, change.value, change.text));
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

bool DocumentModel::setImportUnitFactor(const QString& asset, double factor) {
    const std::string name = asset.toStdString();
    std::vector<core::FeatureId> steps;
    for (const core::Feature& feature : m_history.document().features()) {
        const auto found = feature.texts.find("asset");
        if (feature.type == "import" && found != feature.texts.end() && found->second == name) {
            steps.push_back(feature.id);
        }
    }
    if (steps.empty()) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"importUnit", {{"file", name}}});
    for (const core::FeatureId& id : steps) {
        m_history.execute(core::makeSetFeatureValue(id, "unitFactor", std::to_string(factor)));
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

QVariantMap DocumentModel::cutLabel(int bodyIndex) const {
    QVariantMap label;
    label[QStringLiteral("valid")] = false;
    const auto& bodies = m_history.document().bodies();
    if (bodyIndex < 0 || bodyIndex >= static_cast<int>(bodies.size()) || !m_result) {
        return label;
    }
    const core::Body& hole = bodies[static_cast<std::size_t>(bodyIndex)];
    const auto bounds = bodyBounds(toQString(hole.id.value));
    const auto targets = core::cutTargetsOf(m_history.document(), *m_result, m_registry, *m_kernel,
                                            hole.id, m_meshKernel.get());
    if (!hole.hole || !hole.visible || !bounds || targets.empty()) {
        return label;
    }
    QVariantList list;
    for (const core::CutTarget& target : targets) {
        QVariantMap entry;
        entry[QStringLiteral("index")] = bodyIndexOf(toQString(target.root.value));
        entry[QStringLiteral("cut")] = target.cutNow;
        list.push_back(entry);
    }
    label[QStringLiteral("valid")] = true;
    label[QStringLiteral("x")] = (bounds->min.x + bounds->max.x) / 2.0;
    label[QStringLiteral("y")] = (bounds->min.y + bounds->max.y) / 2.0;
    label[QStringLiteral("z")] = bounds->max.z;
    label[QStringLiteral("targets")] = list;
    return label;
}

bool DocumentModel::setCutTarget(int holeIndex, int rootIndex, bool cut) {
    const auto& bodies = m_history.document().bodies();
    const auto count = static_cast<int>(bodies.size());
    if (holeIndex < 0 || holeIndex >= count || rootIndex < 0 || rootIndex >= count ||
        !bodies[static_cast<std::size_t>(holeIndex)].hole) {
        return false;
    }
    const core::Body& hole = bodies[static_cast<std::size_t>(holeIndex)];
    const core::BodyId root = bodies[static_cast<std::size_t>(rootIndex)].id;
    std::vector<core::BodyId> exceptions = hole.cutExceptions;
    const auto found = std::find(exceptions.begin(), exceptions.end(), root);
    if (cut && found != exceptions.end()) {
        exceptions.erase(found);
    } else if (!cut && found == exceptions.end()) {
        exceptions.push_back(root);
    }
    core::CommandDescription label{"cutTargets", {{"name", hole.name}}};
    if (const core::Feature* maker = m_history.document().findFeature(hole.createdBy)) {
        label.values["type"] = maker->type;
        label.values["number"] = std::to_string(maker->number);
    }
    const std::uint64_t before = m_history.document().revision();
    if (!executeWithCuts(core::makeSetBodyCutExceptions(hole.id, std::move(exceptions)),
                         std::move(label))) {
        return false;
    }
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    return true;
}

bool DocumentModel::repairsDock() const {
    const core::Feature* step =
        repairing() ? m_history.document().findFeature(m_repairFeature) : nullptr;
    return step != nullptr && step->type == core::kDockType;
}

QString DocumentModel::repairKind() const {
    if (repairsDock()) {
        return QStringLiteral("any"); // a part goes on a face, an edge or a tip
    }
    return m_repairElementKind == core::ElementKind::edge ? QStringLiteral("edge")
                                                          : QStringLiteral("face");
}

bool DocumentModel::startRepair(int stepIndex) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size()) || !m_result) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const core::FeatureState* state = m_result->state(step.id);
    if (state == nullptr || !state->issue ||
        state->issue->code != core::FeatureIssueCode::referenceNeedsHelp) {
        return false;
    }
    const auto slot = step.refs.find(state->issue->subject);
    if (slot == step.refs.end() || state->issue->refIndex >= slot->second.size() ||
        state->issue->subject == core::kDatumSlot) {
        return false; // a helper plane is chosen in the panel, not by a click on a body
    }
    m_repairFeature = step.id;
    m_repairSlot = state->issue->subject;
    m_repairIndex = state->issue->refIndex;
    m_repairElementKind = slot->second[m_repairIndex].kind;
    if (repairsDock()) {
        rebuildScene();
    }
    emit repairChanged();
    return true;
}

void DocumentModel::cancelRepair() {
    if (!repairing()) {
        return;
    }
    const bool dock = repairsDock();
    m_repairFeature = {};
    m_repairSlot.clear();
    if (dock) {
        rebuildScene();
    }
    emit repairChanged();
}

bool DocumentModel::completeRepair(const QString& bodyId, const QString& kind, int number) {
    if (!repairing() || !m_result || number <= 0 ||
        (kind != repairKind() && repairKind() != QLatin1String("any"))) {
        return false;
    }
    const core::Feature* step = m_history.document().findFeature(m_repairFeature);
    // The body the reference points into: mostly the first input, for an edge taken over into a
    // sketch the body of that edge (AP-2.1f).
    const core::FeatureType* type = step != nullptr ? m_registry.find(step->type) : nullptr;
    const std::optional<std::size_t> input =
        type != nullptr ? type->refInput(*step, m_repairSlot, m_repairIndex) : std::nullopt;
    if (step == nullptr || !input || *input >= step->inputs.size() ||
        toQString(step->inputs[*input].value) != bodyId) {
        return false; // only the body the reference points into
    }
    const auto body = m_result->bodies.find(step->inputs[*input]);
    const auto slot = step->refs.find(m_repairSlot);
    if (body == m_result->bodies.end() || slot == step->refs.end() ||
        m_repairIndex >= slot->second.size()) {
        return false;
    }
    std::optional<core::PersistentRef> picked;
    if (step->type == core::kDockType) {
        if (const auto spot = dockSpot(bodyId, kind, number)) {
            picked = spot->ref;
        }
    } else {
        try {
            const core::BodyLooks looks =
                core::describeBody(body->second.faces, m_kernel->signatures(body->second.solid));
            const auto& list =
                m_repairElementKind == core::ElementKind::face ? looks.faces : looks.edges;
            for (const core::NamedLook& entry : list) {
                if (entry.id == static_cast<std::uint32_t>(number)) {
                    picked = core::makeRef(looks, m_repairElementKind, entry.id,
                                           core::placementOf(m_history.document(), m_registry,
                                                             m_result->features, entry.name));
                }
            }
        } catch (const geo::GeometryError&) {
            return false;
        }
    }
    if (!picked) {
        return false; // without a name it could not be found again after the next change
    }
    std::vector<core::PersistentRef> refs = slot->second;
    refs[m_repairIndex] = std::move(*picked);
    core::CommandDescription label{"pickAgain", {{"type", step->type}}};
    if (!executeWithCuts(core::makeSetFeatureRefs(step->id, m_repairSlot, std::move(refs)),
                         std::move(label))) {
        return false;
    }
    cancelRepair();
    documentChanged();
    return true;
}

QVariantMap DocumentModel::repairGhost() const {
    QVariantMap ghost;
    ghost[QStringLiteral("valid")] = false;
    if (!repairing() || !m_result) {
        return ghost;
    }
    const core::Feature* step = m_history.document().findFeature(m_repairFeature);
    if (step == nullptr) {
        return ghost;
    }
    const auto slot = step->refs.find(m_repairSlot);
    if (slot == step->refs.end() || m_repairIndex >= slot->second.size()) {
        return ghost;
    }
    const core::PersistentRef& ref = slot->second[m_repairIndex];
    const core::RefGhost drawn = core::ghostOf(
        ref, core::placementOf(m_history.document(), m_registry, m_result->features, ref.name));
    QVariantList points;
    for (const geo::Point3d& point : drawn.points) {
        QVariantMap entry;
        entry[QStringLiteral("x")] = point.x;
        entry[QStringLiteral("y")] = point.y;
        entry[QStringLiteral("z")] = point.z;
        points.push_back(entry);
    }
    ghost[QStringLiteral("valid")] = !points.isEmpty();
    ghost[QStringLiteral("kind")] = m_repairElementKind == core::ElementKind::edge
                                        ? QStringLiteral("edge")
                                        : QStringLiteral("face");
    ghost[QStringLiteral("points")] = points;
    return ghost;
}

namespace {
constexpr double kPrintPegLength = 8.0; ///< how far a peg reaches into the other part (mm)
}

QVariantMap DocumentModel::splitPlane() const {
    QVariantMap plane;
    plane[QStringLiteral("valid")] = false;
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size()) || !m_result) {
        return plane;
    }
    const core::Feature& step = features[static_cast<std::size_t>(m_currentStep)];
    const core::FeatureState* state = m_result->state(step.id);
    const auto input =
        step.inputs.empty() ? m_result->bodies.end() : m_result->bodies.find(step.inputs.front());
    if (step.type != "split" || core::datumRefOf(step) != nullptr || state == nullptr ||
        !state->description || input == m_result->bodies.end() || state->params.empty()) {
        return plane;
    }
    geo::Bounds box;
    try {
        box = m_kernel->bounds(input->second.solid);
    } catch (const geo::GeometryError&) {
        return plane;
    }
    const int axis = static_cast<int>(std::lround(state->params.at("axis").value));
    const double at = state->params.at("position").value;
    if (axis < 0 || axis > 2) {
        return plane;
    }
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const double high[3] = {box.max.x, box.max.y, box.max.z};
    const double margin = 0.12 * box.diagonal();
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;
    QVariantList corners;
    for (const auto& [cu, cv] :
         {std::pair{-1, -1}, std::pair{1, -1}, std::pair{1, 1}, std::pair{-1, 1}}) {
        double point[3] = {0.0, 0.0, 0.0};
        point[axis] = at;
        point[u] = cu < 0 ? low[u] - margin : high[u] + margin;
        point[v] = cv < 0 ? low[v] - margin : high[v] + margin;
        QVariantMap corner;
        corner[QStringLiteral("x")] = point[0];
        corner[QStringLiteral("y")] = point[1];
        corner[QStringLiteral("z")] = point[2];
        corners.push_back(corner);
    }
    plane[QStringLiteral("valid")] = true;
    plane[QStringLiteral("corners")] = corners;
    // The connectors, to be left out with a click: { x, y, z, number, on }.
    const auto connector = step.texts.find("connector");
    if (connector != step.texts.end() && connector->second != "none") {
        const auto word = step.texts.find("without");
        const auto without =
            features::parseWithout(word != step.texts.end() ? word->second : std::string())
                .value_or(std::vector<int>{});
        QVariantList connectors;
        for (const core::DecidedPlace& place : state->places) {
            connectors.push_back(
                QVariantMap{{QStringLiteral("x"), place.at.x},
                            {QStringLiteral("y"), place.at.y},
                            {QStringLiteral("z"), place.at.z},
                            {QStringLiteral("number"), place.number},
                            {QStringLiteral("fits"), place.used},
                            {QStringLiteral("on"), std::find(without.begin(), without.end(),
                                                             place.number) == without.end()}});
        }
        plane[QStringLiteral("connectors")] = connectors;
        plane[QStringLiteral("anchor")] =
            QVariantMap{{QStringLiteral("x"), axis == 0 ? at : (low[0] + high[0]) / 2.0},
                        {QStringLiteral("y"), axis == 1 ? at : (low[1] + high[1]) / 2.0},
                        {QStringLiteral("z"), axis == 2 ? at : (low[2] + high[2]) / 2.0}};
    }
    return plane;
}

bool DocumentModel::setSplitAxis(int stepIndex, int axis) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size()) || axis < 0 || axis > 2 ||
        !m_result) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const auto input =
        step.inputs.empty() ? m_result->bodies.end() : m_result->bodies.find(step.inputs.front());
    if (step.type != "split" || input == m_result->bodies.end()) {
        return false;
    }
    geo::Bounds box;
    try {
        box = m_kernel->exactBounds(input->second.solid);
    } catch (const geo::GeometryError&) {
        return false;
    }
    const double size[3] = {box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z};
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;
    const auto text = [](double value) { return QString::number(value, 'g', 12).toStdString(); };
    const core::FeatureId id = step.id;
    // The plane goes to the middle of the body on the new axis (where it surely cuts).
    m_history.beginTransaction({"setValue", {{"field", "axis"}}});
    bool done = m_history.execute(core::makeSetFeatureValue(id, "axis", std::to_string(axis)));
    done = m_history.execute(
               core::makeSetFeatureValue(id, "position", text(low[axis] + size[axis] / 2.0))) &&
           done;
    done =
        m_history.execute(core::makeSetFeatureValue(id, "anchorU", text(low[u] + size[u] / 2.0))) &&
        done;
    done =
        m_history.execute(core::makeSetFeatureValue(id, "anchorV", text(low[v] + size[v] / 2.0))) &&
        done;
    finishTransaction();
    documentChanged();
    return done;
}

int DocumentModel::splitBody(const QString& bodyId) {
    const auto box = bodyBounds(bodyId);
    if (!box) {
        return -1;
    }
    // Across the longest side, in the middle: halving is what most people want first.
    const double size[3] = {box->max.x - box->min.x, box->max.y - box->min.y,
                            box->max.z - box->min.z};
    const double low[3] = {box->min.x, box->min.y, box->min.z};
    int axis = 0;
    for (int i = 1; i < 3; ++i) {
        axis = size[i] > size[axis] + 1e-9 ? i : axis;
    }
    const int u = axis == 0 ? 1 : 0;
    const int v = axis == 2 ? 1 : 2;
    features::PrintCut cut;
    cut.axis = axis;
    cut.position = low[axis] + size[axis] / 2.0;
    cut.anchor = {low[u] + size[u] / 2.0, low[v] + size[v] / 2.0};
    return splitBodyWith(bodyId, "none", {cut});
}

std::vector<features::PrintCut> DocumentModel::printCuts(const QString& bodyId) const {
    const core::Body* body = findBody(bodyId);
    const auto box = bodyBounds(bodyId);
    if (body == nullptr || !box || !m_result || usedUp(body->id)) {
        return {};
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end() || made->second.isFree()) {
        return {};
    }
    const services::PrinterProfile& printer = currentPrinter();
    try {
        const geo::Bounds exact = m_kernel->exactBounds(made->second.solid);
        // Only for the size of the parts: a coarse mesh will do.
        const geo::TriangleMesh mesh = m_kernel->tessellate(made->second.solid, {0.2, 0.35});
        return features::planPrintCuts(mesh, exact, {printer.bedX, printer.bedY, printer.bedZ},
                                       kPrintPegLength, printerClearance())
            .value_or(std::vector<features::PrintCut>{});
    } catch (const geo::GeometryError&) {
        return {};
    }
}

int DocumentModel::printPartCount(const QString& bodyId) const {
    const std::size_t cuts = printCuts(bodyId).size();
    return cuts == 0 ? 0 : static_cast<int>(cuts) + 1;
}

int DocumentModel::splitForPrint(const QString& bodyId) {
    // Pegs are the way to join parts without glue; the diameter follows the thinnest side of the
    // cut, so that the pegs always fit.
    return splitBodyWith(bodyId, "pegs", printCuts(bodyId));
}

bool DocumentModel::exceedsBed(const QString& bodyId) const {
    const auto box = bodyBounds(bodyId);
    if (!box) {
        return false;
    }
    const services::PrinterProfile& printer = currentPrinter();
    const double size[3] = {box->max.x - box->min.x, box->max.y - box->min.y,
                            box->max.z - box->min.z};
    return size[0] > printer.bedX + 1e-6 || size[1] > printer.bedY + 1e-6 ||
           size[2] > printer.bedZ + 1e-6;
}

int DocumentModel::splitBodyWith(const QString& bodyId, const std::string& connector,
                                 const std::vector<features::PrintCut>& cuts) {
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || cuts.empty() || usedUp(body->id)) {
        return -1;
    }
    const auto number = [](double value) {
        return core::Value{QString::number(value, 'g', 12).toStdString(),
                           core::QuantityKind::length};
    };
    core::CommandDescription label{connector == "none" ? "splitBody" : "splitForPrint",
                                   {{"name", body->name}}};
    if (const core::Feature* maker = m_history.document().findFeature(body->createdBy)) {
        label.values["type"] = maker->type;
        label.values["number"] = std::to_string(maker->number);
    }
    const core::BodyId edited = body->id;
    std::vector<core::BodyId> parts{edited};
    std::optional<core::FeatureId> first;
    m_history.beginTransaction(std::move(label));
    for (const features::PrintCut& cut : cuts) {
        core::FeatureDraft draft = core::defaultDraft(*m_registry.find("split"));
        draft.inputs = {parts.at(cut.part)};
        draft.params["axis"] = {std::to_string(cut.axis), core::QuantityKind::plain};
        draft.params["position"] = number(cut.position);
        draft.params["anchorU"] = number(cut.anchor[0]);
        draft.params["anchorV"] = number(cut.anchor[1]);
        if (connector != "none") {
            draft.texts["connector"] = connector;
            draft.params["pegDiameter"] = number(cut.diameter);
            draft.params["pegLength"] = number(kPrintPegLength);
            draft.params["pegCount"] = {std::to_string(cut.pegs), core::QuantityKind::plain};
            draft.params["clearance"] = number(printerClearance()); // the play is the printer's
        }
        const auto split = m_history.addFeature(std::move(draft));
        const core::Feature* step = split ? m_history.document().findFeature(*split) : nullptr;
        if (step == nullptr || step->outputs.size() != 2) {
            m_history.cancelTransaction();
            return -1;
        }
        const core::Body whole = *m_history.document().findBody(parts[cut.part]);
        for (const core::BodyId& output : std::vector<core::BodyId>(step->outputs)) {
            core::Body part = whole;
            part.name.clear(); // the halves are called after their step
            core::carryBody(m_history, part, output);
        }
        step = m_history.document().findFeature(*split);
        parts[cut.part] = step->outputs[0];
        parts.insert(parts.begin() + static_cast<std::ptrdiff_t>(cut.part) + 1, step->outputs[1]);
        first = first ? first : split;
    }
    // Each part gets a step of its own that puts it where it is wanted: a part cannot be moved
    // through the split, which makes two bodies (ADR-0010 point 3).
    for (const core::BodyId& part : parts) {
        core::FeatureDraft place = core::defaultDraft(*m_registry.find("place"));
        place.inputs = {part};
        if (!carryOntoPlace(part, m_history.addFeature(std::move(place)))) {
            m_history.cancelTransaction();
            return -1;
        }
    }
    if (!finishBodyEdit({edited})) {
        return -1;
    }
    m_currentFeature = *first;
    documentChanged();
    return stepIndexOf(*first);
}

QString DocumentModel::combineBodies(const QStringList& bodyIds, const QString& mode) {
    if (bodyIds.size() < 2 ||
        (mode != QLatin1String("merge") && mode != QLatin1String("subtract") &&
         mode != QLatin1String("intersect"))) {
        return {};
    }
    std::vector<core::BodyId> inputs;
    for (const QString& id : bodyIds) {
        const core::Body* body = findBody(id);
        if (body == nullptr || std::find(inputs.begin(), inputs.end(), body->id) != inputs.end() ||
            usedUp(body->id)) {
            return {};
        }
        inputs.push_back(body->id);
    }
    const core::Body target = *findBody(bodyIds.front());
    const std::vector<core::BodyId> edited = inputs;
    const bool staysHole = resultIsHole(edited, mode);

    core::FeatureDraft draft = core::defaultDraft(*m_registry.find("combine"));
    draft.texts["mode"] = mode.toStdString();
    draft.inputs = std::move(inputs);
    draft.newBodies = 1;

    m_history.beginTransaction(
        {"combineBodies",
         {{"mode", mode.toStdString()}, {"count", std::to_string(bodyIds.size())}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    core::carryBody(m_history, target, result, staysHole);
    if (!finishBodyEdit(edited)) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(result.value);
}

namespace {
// A point on an edge and the way from it into the body, between its two faces (against the sum
// of their normals; all 0 when the faces are not flat or cancel out).
struct EdgeAnchor {
    geo::Point3d point;
    geo::Point3d way;
};

EdgeAnchor edgeAnchorOf(const geo::BodySignatures& signs, std::uint32_t id) {
    EdgeAnchor result;
    if (id < 1 || id > signs.edges.size()) {
        return result;
    }
    const geo::ElementSignature& edge = signs.edges[id - 1];
    geo::Point3d sum;
    for (const std::uint32_t face : edge.faces) {
        if (face < 1 || face > signs.faces.size()) {
            continue;
        }
        const geo::ElementSignature& side = signs.faces[face - 1];
        if (side.shape == geo::SignatureShape::plane && side.hasDirection) {
            sum = {sum.x - side.direction.x, sum.y - side.direction.y, sum.z - side.direction.z};
        }
    }
    const double length = std::hypot(sum.x, sum.y, sum.z);
    result.point = edge.centroid;
    if (length > 1e-9) {
        result.way = {sum.x / length, sum.y / length, sum.z / length};
    }
    return result;
}
} // namespace

// The grip of a rounding or a bevel stands on its first edge as that edge is now, not where it
// was when the step was made. Only for showing: the values of the step stay as they are.
void DocumentModel::followBlendEdge(const core::Feature& feature, const core::FeatureState& state,
                                    core::ResolvedParams& params) const {
    const auto found = state.refs.find("edges");
    if (found == state.refs.end() || feature.inputs.size() != 1 || !m_result) {
        return;
    }
    const auto first = std::find_if(found->second.begin(), found->second.end(),
                                    [](const core::ResolvedRef& ref) { return ref.id != 0; });
    const auto body = m_result->bodies.find(feature.inputs.front());
    if (first == found->second.end() || body == m_result->bodies.end()) {
        return;
    }
    EdgeAnchor spot;
    try {
        spot = edgeAnchorOf(m_kernel->signatures(body->second.solid), first->id);
    } catch (const geo::GeometryError&) {
        return; // the grip stays where the step was made
    }
    if (std::hypot(spot.way.x, spot.way.y, spot.way.z) < 0.5) {
        return;
    }
    const std::pair<const char*, double> values[]{
        {"anchorX", spot.point.x}, {"anchorY", spot.point.y}, {"anchorZ", spot.point.z},
        {"anchorDx", spot.way.x},  {"anchorDy", spot.way.y},  {"anchorDz", spot.way.z}};
    for (const auto& [name, value] : values) {
        const auto param = params.find(name);
        if (param != params.end()) {
            param->second.value = value;
        }
    }
}

// Shift+click while a rounding or a bevel is chosen in the recipe: an edge of the body the step
// works on is taken along, a rounding of this step (its strip or an edge beside it) is taken out.
// The empty answer means that the click is not about this step and chooses as usual.
QString DocumentModel::editBlendEdges(const QString& bodyId, const QString& kind, int number) {
    const auto& features = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(features.size()) || !m_result ||
        number <= 0 || (kind != QLatin1String("edge") && kind != QLatin1String("face"))) {
        return {};
    }
    const core::Feature& step = features[static_cast<std::size_t>(m_currentStep)];
    if ((step.type != "fillet" && step.type != "chamfer") || step.suppressed ||
        step.inputs.size() != 1 || step.outputs.empty()) {
        return {};
    }
    // The clicked body must be what the step made, or what later steps made of that.
    const core::BodyId shown{bodyId.toStdString()};
    core::BodyId made = step.outputs.front();
    while (made != shown) {
        const auto consumer = m_history.document().consumerOf(made);
        const core::Feature* next =
            consumer ? m_history.document().findFeature(*consumer) : nullptr;
        if (next == nullptr || next->outputs.empty()) {
            return {};
        }
        made = next->outputs.front();
    }
    if (m_calculating) {
        return QStringLiteral("busy"); // the numbers of the elements may be about to change
    }
    const core::FeatureState* state = m_result->state(step.id);
    const auto slot = step.refs.find("edges");
    const auto input = m_result->bodies.find(step.inputs.front());
    const auto clicked = m_result->bodies.find(shown);
    if (state == nullptr || state->status == core::FeatureStatus::warning ||
        slot == step.refs.end() || input == m_result->bodies.end() ||
        clicked == m_result->bodies.end()) {
        return {};
    }
    const auto resolved = state->refs.find("edges");
    if (resolved == state->refs.end() || resolved->second.size() != slot->second.size()) {
        return {};
    }
    std::vector<core::PersistentRef> refs = slot->second;
    QString outcome;
    try {
        const core::BodyLooks now =
            core::describeBody(clicked->second.faces, m_kernel->signatures(clicked->second.solid));
        const core::ElementKind what =
            kind == QLatin1String("edge") ? core::ElementKind::edge : core::ElementKind::face;
        const auto& list = what == core::ElementKind::edge ? now.edges : now.faces;
        const auto hit = std::find_if(list.begin(), list.end(), [&](const core::NamedLook& entry) {
            return entry.id == static_cast<std::uint32_t>(number);
        });
        if (hit == list.end() || hit->name.empty()) {
            return {};
        }
        const core::BodyLooks before =
            core::describeBody(input->second.faces, m_kernel->signatures(input->second.solid));
        const auto old = std::find_if(
            before.edges.begin(), before.edges.end(), [&](const core::NamedLook& edge) {
                return what == core::ElementKind::edge && edge.name == hit->name;
            });
        // The strips of this step are named after their edge: "F2/fillet/round[<edge>]".
        const std::string prefix =
            core::elementName(step, step.type == "fillet" ? "round[" : "bevel[");
        std::vector<std::size_t> touched;
        for (std::size_t i = 0; i < resolved->second.size(); ++i) {
            const std::string& edge = resolved->second[i].element;
            if (!edge.empty() &&
                (hit->name == edge || hit->name.find(prefix + edge + "]") != std::string::npos)) {
                touched.push_back(i);
            }
        }
        if (touched.size() > 1) {
            return QStringLiteral("ambiguous");
        }
        if (touched.size() == 1) {
            if (refs.size() == 1) {
                return QStringLiteral("last");
            }
            refs.erase(refs.begin() + static_cast<std::ptrdiff_t>(touched.front()));
            outcome = QStringLiteral("removed");
        } else if (old != before.edges.end()) {
            auto ref = core::makeRef(
                before, core::ElementKind::edge, old->id,
                core::placementOf(m_history.document(), m_registry, m_result->features, old->name));
            if (!ref) {
                return QStringLiteral("unknown");
            }
            refs.push_back(std::move(*ref));
            outcome = QStringLiteral("added");
        } else {
            return what == core::ElementKind::edge ? QStringLiteral("unknown") : QString();
        }
    } catch (const geo::GeometryError&) {
        return QStringLiteral("unknown");
    }
    const core::FeatureId id = step.id;
    core::CommandDescription label{"editEdges",
                                   {{"type", step.type}, {"count", std::to_string(refs.size())}}};
    if (!executeWithCuts(core::makeSetFeatureRefs(id, "edges", std::move(refs)),
                         std::move(label))) {
        return QStringLiteral("unknown");
    }
    documentChanged();
    return outcome;
}

QString DocumentModel::blendEdges(const QString& bodyId, const QVariantList& edgeNumbers,
                                  const QString& kind) {
    const std::string type = kind.toStdString();
    const core::FeatureType* stepType = m_registry.find(type);
    const core::Body* target = findBody(bodyId);
    if ((type != "fillet" && type != "chamfer") || stepType == nullptr || target == nullptr ||
        edgeNumbers.isEmpty() || !m_result || usedUp(target->id)) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::vector<core::PersistentRef> refs;
    double shortest = 1e30;
    geo::Point3d anchor;
    geo::Point3d way; // from the first edge into the body, between its two faces
    bool anchored = false;
    try {
        const core::BodyLooks looks =
            core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
        for (const QVariant& number : edgeNumbers) {
            const auto found = std::find_if(
                looks.edges.begin(), looks.edges.end(),
                [&](const core::NamedLook& edge) { return edge.id == number.toUInt(); });
            if (found == looks.edges.end()) {
                return {};
            }
            auto ref = core::makeRef(looks, core::ElementKind::edge, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return {}; // without a name it could not be found again after the next change
            }
            if (!anchored) {
                const EdgeAnchor spot =
                    edgeAnchorOf(m_kernel->signatures(made->second.solid), found->id);
                anchor = spot.point;
                way = spot.way;
                anchored = true;
            }
            refs.push_back(std::move(*ref));
            shortest = std::min(shortest, found->look.size);
        }
    } catch (const geo::GeometryError&) {
        return {};
    }
    // A size that fits the shortest edge, in steps of 0.1 mm: 2 mm at most, never below 0.1.
    const double size = std::max(0.1, std::floor(std::min(2.0, 0.3 * shortest) * 10.0) / 10.0);

    core::FeatureDraft draft = core::defaultDraft(*stepType);
    draft.params.at(type == "fillet" ? "radius" : "distance").expression =
        QString::number(size, 'f', 1).toStdString();
    const auto setValue = [&](const char* name, double number) {
        // Plain digits (no exponent, no "-0"): the number field reads these everywhere.
        const double rounded = std::abs(number) < 5e-7 ? 0.0 : number;
        draft.params.at(name).expression = QString::number(rounded, 'f', 6).toStdString();
    };
    setValue("anchorX", anchor.x);
    setValue("anchorY", anchor.y);
    setValue("anchorZ", anchor.z);
    setValue("anchorDx", way.x);
    setValue("anchorDy", way.y);
    setValue("anchorDz", way.z);
    draft.inputs = {target->id};
    draft.refs["edges"] = std::move(refs);
    draft.newBodies = 1;
    const core::Body before = *target;

    m_history.beginTransaction({type == "fillet" ? "roundEdges" : "bevelEdges",
                                {{"count", std::to_string(edgeNumbers.size())}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    core::carryBody(m_history, before, result);
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(result.value);
}

namespace {

// A number as plain digits (no exponent, no "-0"): the number field reads these everywhere.
std::string digits(double number) {
    const double rounded = std::abs(number) < 5e-7 ? 0.0 : number;
    return QString::number(rounded, 'f', 6).toStdString();
}

bool alongAnAxis(const geo::Point3d& way) {
    const double parts[3] = {std::abs(way.x), std::abs(way.y), std::abs(way.z)};
    return std::count_if(parts, parts + 3, [](double part) { return part > 1.0 - 1e-9; }) == 1;
}

// Where a grip stands on a round face, and the way it looks out: half way up, at the front where
// it can.
std::pair<geo::Point3d, geo::Point3d> frontOf(const geo::RoundFace& face) {
    const geo::Point3d axis = face.axis;
    geo::Point3d out{axis.y * axis.x, axis.y * axis.y - 1.0, axis.y * axis.z};
    if (std::hypot(out.x, out.y, out.z) <= 0.1) { // the axis runs from front to back
        out = {1.0 - axis.x * axis.x, -axis.x * axis.y, -axis.x * axis.z};
    }
    const double length = std::hypot(out.x, out.y, out.z);
    out = {out.x / length, out.y / length, out.z / length};
    const double half = 0.5 * face.length;
    return {{face.base.x + half * axis.x + face.radius * out.x,
             face.base.y + half * axis.y + face.radius * out.y,
             face.base.z + half * axis.z + face.radius * out.z},
            out};
}

// Where round the axis a lettering goes: where the face was clicked, else to the front, or to the
// middle of a face that does not go all the way round.
geo::Point3d letteringSide(const geo::RoundFace& face, const QVariantList& clicked) {
    const auto dot = [](const geo::Point3d& a, const geo::Point3d& b) {
        return a.x * b.x + a.y * b.y + a.z * b.z;
    };
    if (clicked.size() == 3) {
        const geo::Point3d point{clicked[0].toDouble(), clicked[1].toDouble(),
                                 clicked[2].toDouble()};
        const geo::Point3d from{point.x - face.base.x, point.y - face.base.y,
                                point.z - face.base.z};
        const double along = dot(from, face.axis);
        const double away = std::sqrt(std::max(0.0, dot(from, from) - along * along));
        // An old click may lie somewhere else by now. (The picture of a face is a little flat.)
        if (std::abs(away - face.radius) < 0.02 * face.radius + 0.1 && along > -0.1 &&
            along < face.length + 0.1) {
            return point;
        }
    }
    if (face.full) {
        return frontOf(face).first;
    }
    const geo::Point3d& a = face.axis;
    const geo::Point3d& r = face.reference;
    const geo::Point3d side{a.y * r.z - a.z * r.y, a.z * r.x - a.x * r.z, a.x * r.y - a.y * r.x};
    const double c = std::cos(face.middle);
    const double s = std::sin(face.middle);
    return {face.base.x + c * r.x + s * side.x, face.base.y + c * r.y + s * side.y,
            face.base.z + c * r.z + s * side.z};
}

} // namespace

QString DocumentModel::addFaceStep(const QString& bodyId, const std::string& type,
                                   const std::vector<std::uint32_t>& faceNumbers, const char* slot,
                                   const std::map<std::string, double>& values,
                                   const std::string& transaction, bool allowNone,
                                   const std::map<std::string, std::string>& texts,
                                   ProjectFile file, const StepExtras& extras) {
    const core::FeatureType* stepType = m_registry.find(type);
    const core::Body* target = findBody(bodyId);
    if (stepType == nullptr || target == nullptr || (faceNumbers.empty() && !allowNone) ||
        !m_result || usedUp(target->id)) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::vector<core::PersistentRef> refs;
    try {
        const core::BodyLooks looks =
            faceNumbers.empty()
                ? core::BodyLooks{}
                : core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
        for (const std::uint32_t number : faceNumbers) {
            const auto found =
                std::find_if(looks.faces.begin(), looks.faces.end(),
                             [&](const core::NamedLook& face) { return face.id == number; });
            if (found == looks.faces.end()) {
                return {};
            }
            auto ref = core::makeRef(looks, core::ElementKind::face, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return {}; // without a name it could not be found again after the next change
            }
            refs.push_back(std::move(*ref));
        }
    } catch (const geo::GeometryError&) {
        return {};
    }

    core::FeatureDraft draft = core::defaultDraft(*stepType);
    for (const auto& [name, number] : values) {
        draft.params.at(name).expression = digits(number);
    }
    for (const auto& [name, text] : texts) {
        draft.texts[name] = text;
    }
    draft.inputs = {target->id};
    if (!refs.empty()) {
        draft.refs[slot] = std::move(refs);
    }
    draft.newBodies = 1;
    const core::Body before = *target;

    m_history.beginTransaction({transaction, {{"count", std::to_string(faceNumbers.size())}}});
    const std::size_t steps = m_history.document().features().size();
    if (file.name.empty()) {
        m_history.addFeature(std::move(draft));
    } else {
        std::vector<core::ImportedPart> parts;
        parts.push_back({std::move(draft), {}, {}});
        m_history.execute(
            core::makeImportFile(std::move(file.name), std::move(file.bytes), std::move(parts)));
    }
    const auto& features = m_history.document().features();
    const core::Feature* feature = features.size() > steps ? &features.back() : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    const core::FeatureId stepId = feature->id;
    core::carryBody(m_history, before, result);
    if (extras) {
        extras(*m_history.document().findFeature(stepId), result);
    }
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(result.value);
}

QString DocumentModel::pushFace(const QString& bodyId, int faceNumber) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::map<std::string, double> values;
    std::string type = "pushFace";
    std::string transaction = "pushFace";
    try {
        const auto number = static_cast<std::uint32_t>(faceNumber);
        const geo::FaceAnchor anchor = m_kernel->faceAnchor(made->second.solid, number);
        values = {{"anchorX", anchor.point.x}, {"anchorY", anchor.point.y},
                  {"anchorZ", anchor.point.z}, {"anchorDx", anchor.way.x},
                  {"anchorDy", anchor.way.y},  {"anchorDz", anchor.way.z}};
        // A flat outer face of a body with details (rounds, holes, text) stretches the body:
        // the details stay as they are (rule 11). Without details the wall just moves.
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        const bool flat = number <= looks.faces.size() &&
                          looks.faces[number - 1].shape == geo::SignatureShape::plane;
        const bool details = std::any_of(looks.faces.begin(), looks.faces.end(),
                                         [](const geo::ElementSignature& face) {
                                             return face.shape != geo::SignatureShape::plane;
                                         });
        if (flat && details && alongAnAxis(anchor.way)) {
            const double near = anchor.point.x * anchor.way.x + anchor.point.y * anchor.way.y +
                                anchor.point.z * anchor.way.z;
            if (const auto cut = m_kernel->plainCut(made->second.solid, anchor.way, near)) {
                type = "stretch";
                transaction = "stretchBody";
                values["position"] = *cut;
                values["distance"] = 10.0;
            }
        }
    } catch (const geo::GeometryError&) {
        return {}; // the kernel cannot move this kind of face
    }
    return addFaceStep(bodyId, type, {static_cast<std::uint32_t>(faceNumber)}, "face", values,
                       transaction);
}

QString DocumentModel::addSketch(const QString& bodyId, int faceNumber) {
    const core::FeatureType* type = m_registry.find("sketch");
    if (type == nullptr) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    if (!bodyId.isEmpty()) {
        const core::Body* target = findBody(bodyId);
        if (target == nullptr || faceNumber < 1 || !m_result ||
            m_history.document().consumerOf(target->id) || !faceIsFlat(bodyId, faceNumber)) {
            return {};
        }
        const auto made = m_result->bodies.find(target->id);
        if (made == m_result->bodies.end()) {
            return {};
        }
        try {
            const core::BodyLooks looks =
                core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
            const auto found = std::find_if(
                looks.faces.begin(), looks.faces.end(), [&](const core::NamedLook& face) {
                    return face.id == static_cast<std::uint32_t>(faceNumber);
                });
            if (found == looks.faces.end()) {
                return {};
            }
            auto ref = core::makeRef(looks, core::ElementKind::face, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return {}; // without a name it could not be found again after the next change
            }
            draft.refs["plane"] = {std::move(*ref)};
        } catch (const geo::GeometryError&) {
            return {};
        }
        draft.inputs = {target->id};
    }
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(id->value);
}

QString DocumentModel::addExtrude(const QString& sketchStep, const QString& regionId, double u,
                                  double v) {
    const core::FeatureType* type = m_registry.find("extrude");
    if (type == nullptr || !m_result) {
        return {};
    }
    const core::SketchResult* sketch = nullptr;
    for (const auto& [id, made] : m_result->sketches) {
        if (toQString(id.value) == sketchStep) {
            sketch = &made;
            break;
        }
    }
    if (sketch == nullptr || !sketch->plane) {
        return {};
    }
    const core::SketchPlane& plane = *sketch->plane;
    const geo::Point3d origin = plane.origin();
    const geo::Point3d uAxis = plane.uAxis();
    const geo::Point3d vAxis = plane.vAxis();
    const geo::Point3d p{origin.x + u * uAxis.x + v * vAxis.x, origin.y + u * uAxis.y + v * vAxis.y,
                         origin.z + u * uAxis.z + v * vAxis.z};
    const geo::Point3d n{uAxis.y * vAxis.z - uAxis.z * vAxis.y,
                         uAxis.z * vAxis.x - uAxis.x * vAxis.z,
                         uAxis.x * vAxis.y - uAxis.y * vAxis.x};

    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.texts["sketch"] = sketchStep.toStdString();
    draft.texts["region"] = regionId.toStdString();
    const std::map<std::string, double> values{
        {"insideU", u},    {"insideV", v},    {"anchorX", p.x},
        {"anchorY", p.y},  {"anchorZ", p.z},  {"anchorDx", n.x},
        {"anchorDy", n.y}, {"anchorDz", n.z}, {"distance", 10.0}};
    for (const auto& [name, number] : values) {
        draft.params.at(name).expression = digits(number);
    }
    draft.newBodies = 1;
    std::optional<core::Body> joined;

    // A sketch on a face of a body that nothing uses yet: the pull joins that body (a negative
    // distance then cuts it, see setStepValue).
    if (const core::Feature* sketchFeature =
            m_history.document().findFeature(core::FeatureId{sketchStep.toStdString()})) {
        if (sketchFeature->inputs.size() == 1) {
            const core::Body* target = findBody(toQString(sketchFeature->inputs.front().value));
            if (target != nullptr && !m_history.document().consumerOf(target->id)) {
                draft.texts["mode"] = "merge";
                draft.inputs = {target->id};
                joined = *target;
            }
        }
    }

    m_history.beginTransaction({"extrude", {}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId made = feature->outputs.front();
    if (joined) {
        core::carryBody(m_history, *joined, made);
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return toQString(made.value);
}

QString DocumentModel::addRevolve(const QString& sketchStep, const QString& regionId, double u,
                                  double v) {
    const core::FeatureType* type = m_registry.find("revolve");
    if (type == nullptr || !m_result) {
        return {};
    }
    const bool known = std::ranges::any_of(m_result->sketches, [&](const auto& entry) {
        return toQString(entry.first.value) == sketchStep && entry.second.plane;
    });
    if (!known) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.texts["sketch"] = sketchStep.toStdString();
    draft.texts["region"] = regionId.toStdString();
    draft.params.at("insideU").expression = digits(u);
    draft.params.at("insideV").expression = digits(v);
    draft.newBodies = 1;
    m_history.beginTransaction({"revolve", {}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return toQString(feature->outputs.front().value);
}

namespace {

/// The chains of the sketch steps before position `before` of the recipe that a sweep of the
/// region of `profileStep` around the point (u, v) can follow (AP-2.3f).
std::vector<features::SweepPathOption> sweepOptionsOf(
    const core::Document& document, const geo::GeometryKernel& kernel,
    const std::function<std::optional<core::SketchResult>(const core::FeatureId&)>& sketchOf,
    const core::FeatureId& profileStep, double u, double v, std::size_t before) {
    const std::optional<core::SketchResult> profile = sketchOf(profileStep);
    if (!profile || !profile->plane) {
        return {};
    }
    std::vector<std::pair<core::FeatureId, core::SketchResult>> others;
    const auto& features = document.features();
    for (std::size_t i = 0; i < features.size() && i < before; ++i) {
        const core::Feature& feature = features[i];
        if (feature.type != "sketch" || feature.suppressed || feature.id == profileStep) {
            continue;
        }
        if (std::optional<core::SketchResult> made = sketchOf(feature.id)) {
            others.emplace_back(feature.id, std::move(*made));
        }
    }
    const core::SketchPlane& plane = *profile->plane;
    const geo::SketchFrame frame{plane.origin(), plane.uAxis(), plane.vAxis()};
    return features::sweepPathOptions(kernel, features::sketchCurvesOf(profile->data).curves,
                                      {u, v}, frame, others);
}

std::string joinIds(const std::vector<std::string>& ids) {
    std::string out;
    for (const std::string& id : ids) {
        out += (out.empty() ? "" : ",") + id;
    }
    return out;
}

} // namespace

QString DocumentModel::addSweep(const QString& sketchStep, const QString& regionId, double u,
                                double v) {
    const core::FeatureType* type = m_registry.find("sweep");
    if (type == nullptr || !m_result) {
        return {};
    }
    const core::FeatureId profile{sketchStep.toStdString()};
    const std::vector<features::SweepPathOption> options = sweepOptionsOf(
        m_history.document(), *m_kernel,
        [this](const core::FeatureId& id) { return sketchResult(toQString(id.value)); }, profile, u,
        v, m_history.document().features().size());
    if (options.empty()) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.texts["sketch"] = sketchStep.toStdString();
    draft.texts["region"] = regionId.toStdString();
    draft.texts["path"] = options.front().sketch.value;
    draft.texts["pathElements"] = joinIds(options.front().elements);
    draft.params.at("insideU").expression = digits(u);
    draft.params.at("insideV").expression = digits(v);
    draft.newBodies = 1;
    m_history.beginTransaction({"sweep", {}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return toQString(feature->outputs.front().value);
}

bool DocumentModel::canSweep(const QString& sketchStep, const QString& regionId, double u,
                             double v) const {
    if (!m_result || regionId.isEmpty()) {
        return false;
    }
    return !sweepOptionsOf(
                m_history.document(), *m_kernel,
                [this](const core::FeatureId& id) { return sketchResult(toQString(id.value)); },
                core::FeatureId{sketchStep.toStdString()}, u, v,
                m_history.document().features().size())
                .empty();
}

QVariantList DocumentModel::sweepPaths(int index) const {
    QVariantList list;
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || !m_result) {
        return list;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "sweep") {
        return list;
    }
    const auto text = [&](const char* name) {
        const auto found = step.texts.find(name);
        return found == step.texts.end() ? std::string() : found->second;
    };
    const auto number = [&](const char* name) {
        const auto found = step.params.find(name);
        return found == step.params.end()
                   ? 0.0
                   : core::evaluateExpression(found->second.expression, core::QuantityKind::length)
                         .value_or(0.0);
    };
    const std::vector<features::SweepPathOption> options = sweepOptionsOf(
        m_history.document(), *m_kernel,
        [this](const core::FeatureId& id) { return sketchResult(toQString(id.value)); },
        core::FeatureId{text("sketch")}, number("insideU"), number("insideV"),
        static_cast<std::size_t>(index));
    for (const features::SweepPathOption& option : options) {
        int sketchNumber = 0;
        for (const core::Feature& other : features) {
            if (other.type == "sketch") {
                ++sketchNumber;
            }
            if (other.id == option.sketch) {
                break;
            }
        }
        QVariantMap entry;
        entry[QStringLiteral("sketch")] = toQString(option.sketch.value);
        entry[QStringLiteral("sketchNumber")] = sketchNumber;
        entry[QStringLiteral("elements")] = toQString(joinIds(option.elements));
        entry[QStringLiteral("lines")] = static_cast<int>(option.elements.size());
        entry[QStringLiteral("closed")] = option.closed;
        entry[QStringLiteral("chosen")] =
            option.sketch.value == text("path") && joinIds(option.elements) == text("pathElements");
        list.push_back(entry);
    }
    return list;
}

bool DocumentModel::setSweepPath(int index, const QString& sketch, const QString& elements) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    // The path is a sketch that comes before the sweep in the recipe.
    const auto before = features.begin() + index;
    const bool earlier = std::any_of(features.begin(), before, [&](const core::Feature& other) {
        return other.type == "sketch" && other.id.value == sketch.toStdString();
    });
    if (step.type != "sweep" || !earlier || elements.isEmpty()) {
        return false;
    }
    const core::FeatureId id = step.id;
    // Only the words that change: a command that changes nothing counts as failed.
    std::vector<std::pair<std::string, std::string>> changes;
    for (const auto& [name, value] :
         {std::pair<std::string, std::string>{"path", sketch.toStdString()},
          std::pair<std::string, std::string>{"pathElements", elements.toStdString()}}) {
        const auto now = step.texts.find(name);
        if (now == step.texts.end() || now->second != value) {
            changes.emplace_back(name, value);
        }
    }
    if (changes.empty()) {
        return true;
    }
    m_history.beginTransaction({"setText", {{"name", "path"}}});
    for (const auto& [name, value] : changes) {
        if (!m_history.execute(core::makeSetFeatureText(id, name, value))) {
            m_history.cancelTransaction();
            return false;
        }
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

namespace {

/// The sketch steps before position `before` of the recipe as profiles of a loft, in the order of
/// the recipe: each with its first area without a hole.
std::vector<features::LoftProfileOption> loftOptionsOf(
    const core::Document& document, const geo::GeometryKernel& kernel,
    const std::function<std::optional<core::SketchResult>(const core::FeatureId&)>& sketchOf,
    std::size_t before) {
    std::vector<features::LoftProfileOption> options;
    const auto& features = document.features();
    for (std::size_t i = 0; i < features.size() && i < before; ++i) {
        const core::Feature& feature = features[i];
        if (feature.type != "sketch" || feature.suppressed) {
            continue;
        }
        if (const std::optional<core::SketchResult> made = sketchOf(feature.id)) {
            if (auto option = features::loftProfileOption(kernel, feature.id, *made)) {
                options.push_back(std::move(*option));
            }
        }
    }
    return options;
}

/// The position of the step `id` in the recipe (its end when there is none).
std::size_t positionOf(const core::Document& document, const core::FeatureId& id) {
    const auto& features = document.features();
    const auto found = std::ranges::find(features, id, &core::Feature::id);
    return static_cast<std::size_t>(found - features.begin());
}

/// The profiles a new loft from the area `regionId` of `profileStep` starts with.
std::vector<features::LoftProfileOption>
newLoftOf(const core::Document& document, const geo::GeometryKernel& kernel,
          const std::function<std::optional<core::SketchResult>(const core::FeatureId&)>& sketchOf,
          const core::FeatureId& profileStep, const std::string& regionId) {
    const std::optional<core::SketchResult> profile = sketchOf(profileStep);
    if (!profile || regionId.empty()) {
        return {};
    }
    const std::optional<features::LoftProfileOption> chosen =
        features::loftProfileOption(kernel, profileStep, *profile, regionId);
    if (!chosen) {
        return {};
    }
    std::vector<features::LoftProfileOption> others =
        loftOptionsOf(document, kernel, sketchOf, document.features().size());
    std::erase_if(others, [&](const features::LoftProfileOption& option) {
        return option.section.sketch == profileStep;
    });
    const std::size_t at = positionOf(document, profileStep);
    const auto chosenAt = std::ranges::count_if(others, [&](const auto& option) {
        return positionOf(document, option.section.sketch) < at;
    });
    std::vector<features::LoftProfileOption> taken =
        features::firstLoftProfiles(*chosen, others, static_cast<std::size_t>(chosenAt));
    return taken.size() < 2 ? std::vector<features::LoftProfileOption>{} : taken;
}

} // namespace

QString DocumentModel::addLoft(const QString& sketchStep, const QString& regionId, double u,
                               double v) {
    const core::FeatureType* type = m_registry.find("loft");
    if (type == nullptr || !m_result) {
        return {};
    }
    const std::vector<features::LoftProfileOption> profiles = newLoftOf(
        m_history.document(), *m_kernel,
        [this](const core::FeatureId& id) { return sketchResult(toQString(id.value)); },
        core::FeatureId{sketchStep.toStdString()}, regionId.toStdString());
    if (profiles.empty()) {
        return {};
    }
    std::vector<core::LoftSection> sections;
    for (const features::LoftProfileOption& profile : profiles) {
        sections.push_back(profile.section);
        // The chosen area keeps the point the person gave.
        if (profile.section.sketch.value == sketchStep.toStdString()) {
            sections.back().inside = {u, v};
        }
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.texts["sections"] = core::encodeLoftSections(sections);
    draft.newBodies = 1;
    m_history.beginTransaction({"loft", {}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return toQString(feature->outputs.front().value);
}

bool DocumentModel::canLoft(const QString& sketchStep, const QString& regionId) const {
    if (!m_result) {
        return false;
    }
    return !newLoftOf(
                m_history.document(), *m_kernel,
                [this](const core::FeatureId& id) { return sketchResult(toQString(id.value)); },
                core::FeatureId{sketchStep.toStdString()}, regionId.toStdString())
                .empty();
}

QVariantList DocumentModel::loftProfiles(int index) const {
    QVariantList list;
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || !m_result) {
        return list;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    const auto word = step.texts.find("sections");
    if (step.type != "loft" || word == step.texts.end()) {
        return list;
    }
    const std::vector<core::LoftSection> sections =
        core::decodeLoftSections(word->second).value_or(std::vector<core::LoftSection>{});
    const auto sketchOf = [this](const core::FeatureId& id) {
        return sketchResult(toQString(id.value));
    };
    int sketchNumber = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(index); ++i) {
        const core::Feature& feature = features[i];
        if (feature.type != "sketch") {
            continue;
        }
        ++sketchNumber;
        const auto taken = std::ranges::find(sections, feature.id, &core::LoftSection::sketch);
        const bool chosen = taken != sections.end();
        std::optional<features::LoftProfileOption> option;
        if (const std::optional<core::SketchResult> made = sketchOf(feature.id);
            made && !feature.suppressed) {
            // The area the step has, or the one it would take.
            option = features::loftProfileOption(*m_kernel, feature.id, *made,
                                                 chosen ? taken->region : std::string());
        }
        // A chosen sketch is listed even when its area is gone: it can still be taken out.
        if (!option && !chosen) {
            continue;
        }
        QVariantMap entry;
        entry[QStringLiteral("sketch")] = toQString(feature.id.value);
        entry[QStringLiteral("sketchNumber")] = sketchNumber;
        entry[QStringLiteral("regionNumber")] = option ? static_cast<int>(option->regionNumber) : 0;
        entry[QStringLiteral("chosen")] = chosen;
        list.push_back(entry);
    }
    return list;
}

bool DocumentModel::setLoftProfile(int index, const QString& sketch, bool on) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    const auto word = step.texts.find("sections");
    if (step.type != "loft" || word == step.texts.end()) {
        return false;
    }
    auto sections = core::decodeLoftSections(word->second);
    if (!sections) {
        return false;
    }
    const core::FeatureId sketchId{sketch.toStdString()};
    const auto taken = std::ranges::find(*sections, sketchId, &core::LoftSection::sketch);
    if (on == (taken != sections->end())) {
        return true;
    }
    if (!on) {
        if (sections->size() <= 2) {
            return false;
        }
        sections->erase(taken);
    } else {
        // Only a sketch that comes before the loft in the recipe.
        const std::size_t at = positionOf(m_history.document(), sketchId);
        const std::optional<core::SketchResult> made = sketchResult(sketch);
        if (at >= static_cast<std::size_t>(index) || features[at].type != "sketch" || !made) {
            return false;
        }
        const auto option = features::loftProfileOption(*m_kernel, sketchId, *made);
        if (!option) {
            return false;
        }
        // In front of the first profile that comes later in the recipe.
        const auto later = std::ranges::find_if(*sections, [&](const core::LoftSection& other) {
            return positionOf(m_history.document(), other.sketch) > at;
        });
        sections->insert(later, option->section);
    }
    const core::FeatureId id = step.id;
    if (!m_history.execute(
            core::makeSetFeatureText(id, "sections", core::encodeLoftSections(*sections)))) {
        return false;
    }
    documentChanged();
    emit historyChanged();
    return true;
}

QString DocumentModel::faceNameOf(const QString& bodyId, int faceNumber) const {
    const core::Body* body = findBody(bodyId);
    if (body != nullptr && m_result) {
        const auto made = m_result->bodies.find(body->id);
        if (made != m_result->bodies.end()) {
            for (const core::BodyFace& face : made->second.faces) {
                if (static_cast<int>(face.faceId) == faceNumber) {
                    return toQString(face.name);
                }
            }
        }
    }
    return {};
}

int DocumentModel::faceNumberOf(const QString& bodyId, const QString& name) const {
    const core::Body* body = findBody(bodyId);
    if (body != nullptr && m_result && !name.isEmpty()) {
        const auto made = m_result->bodies.find(body->id);
        if (made != m_result->bodies.end()) {
            for (const core::BodyFace& face : made->second.faces) {
                if (toQString(face.name) == name) {
                    return static_cast<int>(face.faceId);
                }
            }
        }
    }
    return 0;
}

bool DocumentModel::faceIsFlat(const QString& bodyId, int faceNumber) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return false;
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return false;
    }
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        return static_cast<std::size_t>(faceNumber) <= looks.faces.size() &&
               looks.faces[static_cast<std::size_t>(faceNumber) - 1].shape ==
                   geo::SignatureShape::plane;
    } catch (const geo::GeometryError&) {
        return false;
    }
}

bool DocumentModel::faceIsRound(const QString& bodyId, int faceNumber) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return false;
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return false;
    }
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        return static_cast<std::size_t>(faceNumber) <= looks.faces.size() &&
               looks.faces[static_cast<std::size_t>(faceNumber) - 1].shape ==
                   geo::SignatureShape::cylinder;
    } catch (const geo::GeometryError&) {
        return false;
    }
}

bool DocumentModel::removeSketchIfEmpty(const QString& stepId) {
    const core::Feature* step =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr || !step->sketch || !step->sketch->elements.empty()) {
        return false;
    }
    const core::FeatureId id = step->id;
    if (!executeWithCuts(core::makeRemoveFeature(id), {"removeFeature", {{"type", "sketch"}}})) {
        return false;
    }
    documentChanged();
    emit historyChanged();
    return true;
}

QString DocumentModel::activeSketch() const {
    return toQString(m_activeSketch.value);
}

void DocumentModel::setActiveSketch(const QString& stepId) {
    const core::FeatureId next{stepId.toStdString()};
    if (next == m_activeSketch) {
        return;
    }
    m_activeSketch = next;
    rebuildLists();
    rebuildScene(); // the other bodies turn pale, or solid again
    emit activeSketchChanged();
}

int DocumentModel::stepIndexOfId(const QString& stepId) const {
    return stepIndexOf(core::FeatureId{stepId.toStdString()});
}

QString DocumentModel::stepIdAt(int index) const {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return {};
    }
    return toQString(features[static_cast<std::size_t>(index)].id.value);
}

std::optional<core::SketchResult> DocumentModel::sketchResult(const QString& stepId) const {
    if (!m_result) {
        return std::nullopt;
    }
    const core::FeatureId id{stepId.toStdString()};
    // A step that needs help shows its last good result, but nobody draws on that: the plane
    // may not be where the face is now (rule 6).
    const core::FeatureState* state = m_result->state(id);
    const auto found = m_result->sketches.find(id);
    if (state == nullptr || state->status != core::FeatureStatus::ok ||
        found == m_result->sketches.end()) {
        return std::nullopt;
    }
    return found->second;
}

std::vector<core::SketchElement> DocumentModel::sketchElements(const QString& stepId) const {
    const core::Feature* step =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr || !step->sketch) {
        return {};
    }
    return step->sketch->elements;
}

std::vector<core::SketchMeasure> DocumentModel::sketchMeasures(const QString& stepId) const {
    const core::Feature* step =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr || !step->sketch) {
        return {};
    }
    return step->sketch->measures;
}

std::vector<core::SketchRule> DocumentModel::sketchRules(const QString& stepId) const {
    const core::Feature* step =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr || !step->sketch) {
        return {};
    }
    return step->sketch->rules;
}

std::optional<std::vector<core::SketchPoint>>
DocumentModel::sketchSplineLine(const std::vector<core::SketchPoint>& through) const {
    constexpr double kTolerance = 0.005; // mm: well within the 0.01 mm of rule 12
    std::vector<geo::Point2d> points;
    points.reserve(through.size());
    for (const core::SketchPoint& point : through) {
        points.push_back({point.u, point.v});
    }
    try {
        const geo::SketchSplineCurve curve = m_kernel->sketchSpline(points, kTolerance);
        std::vector<core::SketchPoint> line;
        line.reserve(curve.polyline.size());
        for (const geo::Point2d& point : curve.polyline) {
            line.push_back({point.x, point.y});
        }
        return line;
    } catch (const geo::GeometryError& error) {
        qWarning().noquote() << "sketch: no curve through the points:" << error.what();
        return std::nullopt;
    }
}

bool DocumentModel::addSketchElements(const QString& stepId,
                                      const std::vector<core::SketchElement>& elements,
                                      const QString& kind, bool autoRules) {
    const core::FeatureId id{stepId.toStdString()};
    const core::Feature* step = m_history.document().findFeature(id);
    if (step == nullptr || !step->sketch || elements.empty()) {
        return false;
    }
    for (const core::SketchElement& element : elements) {
        // a curve the kernel cannot make is not added: the document never holds one it refuses
        if (element.kind == core::SketchElementKind::spline && !sketchSplineLine(element.points)) {
            return false;
        }
    }
    m_history.beginTransaction(
        {"addSketchElement",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)},
          {"kind", kind.toStdString()}}});
    for (const core::SketchElement& element : elements) {
        if (!m_history.execute(std::make_unique<core::AddSketchElementCommand>(
                id, element.kind, element.points, element.construction))) {
            m_history.cancelTransaction();
            documentChanged();
            return false;
        }
    }
    if (autoRules && m_sketchSolver != nullptr) {
        // The rules the drawing fulfils exactly (level, upright, joined ends, tangent arcs) come
        // with it, in the same step of the history; a rule the solver refuses is left out.
        const core::Feature* drawn = m_history.document().findFeature(id);
        if (drawn != nullptr && drawn->sketch &&
            drawn->sketch->elements.size() >= elements.size()) {
            std::vector<std::string> newIds;
            const auto& all = drawn->sketch->elements;
            for (std::size_t i = all.size() - elements.size(); i < all.size(); ++i) {
                newIds.push_back(all[i].id);
            }
            const std::vector<core::AutoRule> rules = core::autoSketchRules(*drawn->sketch, newIds);
            for (const core::AutoRule& rule : rules) {
                m_history.execute(
                    core::makeAddSketchRule(id, rule.kind, rule.elements, *m_sketchSolver));
            }
        }
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::applySketchEdit(const QString& stepId, const interaction::SketchEdit& edit,
                                    const QString& action) {
    const core::FeatureId id{stepId.toStdString()};
    const core::Feature* step = m_history.document().findFeature(id);
    if (step == nullptr || !step->sketch || edit.empty()) {
        return false;
    }
    m_history.beginTransaction(
        {action.toStdString(),
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)}}});
    bool done = true;
    for (const core::SketchPointMove& move : edit.moves) {
        done = done && m_history.execute(core::makeMoveSketchPoints(id, {move}));
    }
    for (const std::string& element : edit.removed) {
        done = done && m_history.execute(core::makeRemoveSketchElement(id, element));
    }
    for (const core::SketchElement& element : edit.added) {
        done = done && m_history.execute(std::make_unique<core::AddSketchElementCommand>(
                           id, element.kind, element.points, element.construction));
    }
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

// --- rules and measures of a sketch (AP-2.2b) -------------------------------------------

namespace {
/// A measure value must be > 0, except an angle or a signed distance along u or v (any sign,
/// zero allowed).
bool measureValueAllowed(const std::string& kind, double value) {
    return kind == "angle" || kind == "horizontalDistance" || kind == "verticalDistance" ||
           value > 0.0;
}
} // namespace

core::NamedMeasures DocumentModel::namedMeasureValues() const {
    core::NamedMeasures names;
    if (m_result) {
        for (const core::MeasureResult& measure : m_result->measures.results) {
            if (measure.value && measure.value->dimension == core::Dimension{1, 0}) {
                names[measure.name] = measure.value->value;
            }
        }
    }
    return names;
}

std::optional<double> DocumentModel::evaluateSketchValue(const QString& expression,
                                                         bool angle) const {
    return core::evaluateExpression(
        expression.toStdString(), angle ? core::QuantityKind::angle : core::QuantityKind::length,
        namedMeasureValues(), m_history.document().settings().defaultUnitMillimetres);
}

bool DocumentModel::addSketchRule(const QString& step, const QString& kind,
                                  const QStringList& elements) {
    if (m_sketchSolver == nullptr) {
        return false;
    }
    const core::FeatureId id{step.toStdString()};
    const core::Feature* feature = m_history.document().findFeature(id);
    if (feature == nullptr || !feature->sketch) {
        return false;
    }
    std::vector<std::string> refs;
    refs.reserve(elements.size());
    for (const QString& element : elements) {
        refs.push_back(element.toStdString());
    }
    m_history.beginTransaction(
        {"addSketchRule",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)}}});
    const bool done = m_history.execute(
        core::makeAddSketchRule(id, kind.toStdString(), std::move(refs), *m_sketchSolver));
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::addSketchMeasure(const QString& step, const QString& kind,
                                     const QStringList& elements, const QString& expression) {
    if (m_sketchSolver == nullptr) {
        return false;
    }
    const bool angle = kind == QStringLiteral("angle");
    const std::optional<double> value = evaluateSketchValue(expression, angle);
    if (!value || !measureValueAllowed(kind.toStdString(), *value)) {
        return false;
    }
    const core::FeatureId id{step.toStdString()};
    const core::Feature* feature = m_history.document().findFeature(id);
    if (feature == nullptr || !feature->sketch) {
        return false;
    }
    std::vector<std::string> refs;
    refs.reserve(elements.size());
    for (const QString& element : elements) {
        refs.push_back(element.toStdString());
    }
    m_history.beginTransaction(
        {"addSketchMeasure",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)}}});
    const bool done = m_history.execute(
        core::makeAddSketchMeasure(id, kind.toStdString(), std::move(refs),
                                   expression.toStdString(), *value, *m_sketchSolver));
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::setSketchMeasure(const QString& step, const QString& measureId,
                                     const QString& expression) {
    if (m_sketchSolver == nullptr) {
        return false;
    }
    const core::FeatureId id{step.toStdString()};
    const core::Feature* feature = m_history.document().findFeature(id);
    if (feature == nullptr || !feature->sketch) {
        return false;
    }
    const std::string measureIdText = measureId.toStdString();
    const core::SketchMeasure* measure = nullptr;
    for (const core::SketchMeasure& candidate : feature->sketch->measures) {
        if (candidate.id == measureIdText) {
            measure = &candidate;
            break;
        }
    }
    if (measure == nullptr) {
        return false;
    }
    const bool angle = measure->kind == "angle";
    const std::optional<double> value = evaluateSketchValue(expression, angle);
    if (!value || !measureValueAllowed(measure->kind, *value)) {
        return false;
    }
    m_history.beginTransaction(
        {"setSketchMeasure",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)}}});
    const bool done = m_history.execute(core::makeSetSketchMeasure(
        id, measureIdText, expression.toStdString(), *value, *m_sketchSolver));
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

bool DocumentModel::removeSketchConstraint(const QString& step, const QString& id) {
    const core::FeatureId featureId{step.toStdString()};
    const core::Feature* feature = m_history.document().findFeature(featureId);
    if (feature == nullptr || !feature->sketch) {
        return false;
    }
    m_history.beginTransaction(
        {"removeSketchConstraint",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(featureId).value_or(0) + 1)}}});
    const bool done =
        m_history.execute(core::makeRemoveSketchConstraint(featureId, id.toStdString()));
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

std::optional<core::SketchKaleidoscope>
DocumentModel::sketchKaleidoscope(const QString& stepId) const {
    const core::Feature* step =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (step == nullptr || !step->sketch) {
        return std::nullopt;
    }
    return step->sketch->kaleidoscope;
}

bool DocumentModel::setSketchKaleidoscope(const QString& stepId,
                                          const std::optional<core::SketchKaleidoscope>& mode) {
    const core::FeatureId featureId{stepId.toStdString()};
    const core::Feature* feature = m_history.document().findFeature(featureId);
    if (feature == nullptr || !feature->sketch) {
        return false;
    }
    m_history.beginTransaction(
        {"setSketchKaleidoscope",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(featureId).value_or(0) + 1)},
          {"n", std::to_string(mode ? mode->n : 0)},
          {"mirror", mode && mode->mirror ? "true" : "false"}}});
    if (!m_history.execute(core::makeSetSketchKaleidoscope(featureId, mode))) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

// --- taking over edges (AP-2.1f) --------------------------------------------------------

QStringList DocumentModel::takeableBodies(const QString& stepId) const {
    QStringList list;
    const core::Document& document = m_history.document();
    const auto sketchAt = document.indexOf(core::FeatureId{stepId.toStdString()});
    if (!m_result || !sketchAt) {
        return list;
    }
    for (const core::Body& body : document.bodies()) {
        const auto made = m_result->bodies.find(body.id);
        if (made == m_result->bodies.end() || document.consumerOf(body.id)) {
            continue;
        }
        const auto producedAt = document.indexOf(made->second.producer);
        if (producedAt && *producedAt < *sketchAt) {
            list << toQString(body.id.value);
        }
    }
    return list;
}

std::optional<DocumentModel::EdgesTaken> DocumentModel::takeOverEdges(const QString& stepId,
                                                                      const QString& bodyId,
                                                                      bool wholeFace, int number) {
    const core::FeatureId id{stepId.toStdString()};
    const core::Feature* step = m_history.document().findFeature(id);
    const core::Body* body = findBody(bodyId);
    if (step == nullptr || !step->sketch || body == nullptr || number < 1 || !m_result ||
        !takeableBodies(stepId).contains(bodyId)) {
        return std::nullopt;
    }
    const auto plane = sketchResult(stepId);
    const auto made = m_result->bodies.find(body->id);
    if (!plane || !plane->plane || made == m_result->bodies.end()) {
        return std::nullopt;
    }
    const core::SketchPlane& where = *plane->plane;
    const geo::SketchFrame frame{where.origin(), where.uAxis(), where.vAxis()};

    // Where the body sits among the step's inputs, and the references it has already.
    std::vector<core::BodyId> inputs = step->inputs;
    auto at = std::find(inputs.begin(), inputs.end(), body->id);
    if (at == inputs.end()) {
        inputs.push_back(body->id);
        at = inputs.end() - 1;
    }
    const auto inputIndex = static_cast<std::size_t>(at - inputs.begin());
    const std::string slot(core::kSketchEdgeSlot);
    std::vector<core::PersistentRef> refs;
    if (const auto found = step->refs.find(slot); found != step->refs.end()) {
        refs = found->second;
    }
    const auto taken = [&](const std::string& name) {
        return std::ranges::any_of(step->sketch->elements, [&](const core::SketchElement& e) {
            return e.link && e.link->input == inputIndex && e.link->ref < refs.size() &&
                   refs[e.link->ref].name == name;
        });
    };

    EdgesTaken outcome;
    struct Made {
        core::SketchElementKind kind = core::SketchElementKind::line;
        std::vector<core::SketchPoint> points;
        core::PersistentRef ref;
    };
    std::vector<Made> found;
    try {
        const geo::BodySignatures signatures = m_kernel->signatures(made->second.solid);
        const core::BodyLooks looks = core::describeBody(made->second.faces, signatures);
        std::vector<std::uint32_t> numbers;
        if (wholeFace) {
            for (const geo::ElementSignature& edge : signatures.edges) {
                if (edge.id != 0 &&
                    std::ranges::find(edge.faces, static_cast<std::uint32_t>(number)) !=
                        edge.faces.end()) {
                    numbers.push_back(edge.id);
                }
            }
        } else {
            numbers.push_back(static_cast<std::uint32_t>(number));
        }
        for (const std::uint32_t edge : numbers) {
            const auto look = std::ranges::find_if(
                looks.edges, [&](const core::NamedLook& entry) { return entry.id == edge; });
            if (look == looks.edges.end() || look->name.empty()) {
                ++outcome.skipped; // without a name it could not be found again
                continue;
            }
            if (taken(look->name) || std::ranges::any_of(found, [&](const Made& m) {
                    return m.ref.name == look->name;
                })) {
                ++outcome.already;
                continue;
            }
            geo::SketchEdgeShape shape;
            try {
                shape = m_kernel->projectEdgeToSketch(made->second.solid, edge, frame);
            } catch (const geo::GeometryError& error) {
                qWarning().noquote() << "sketch: an edge could not be projected:" << error.what();
                ++outcome.skipped;
                continue;
            }
            auto ref = core::makeRef(looks, core::ElementKind::edge, edge,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, look->name));
            if (shape.status != geo::SketchEdgeStatus::ok || !ref) {
                ++outcome.skipped;
                continue;
            }
            Made one;
            one.kind = shape.kind == geo::SketchCurveKind::line ? core::SketchElementKind::line
                       : shape.kind == geo::SketchCurveKind::circle
                           ? core::SketchElementKind::circle
                           : core::SketchElementKind::arc;
            for (const geo::Point2d& point : shape.points) {
                one.points.push_back({point.x, point.y});
            }
            one.ref = std::move(*ref);
            found.push_back(std::move(one));
        }
    } catch (const geo::GeometryError& error) {
        qWarning().noquote() << "sketch: the edges of the body could not be read:" << error.what();
        return std::nullopt;
    }
    if (found.empty()) {
        return outcome;
    }

    for (const Made& one : found) {
        refs.push_back(one.ref);
    }
    const std::size_t firstRef = refs.size() - found.size();
    m_history.beginTransaction(
        {"takeOverEdges",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)},
          {"count", std::to_string(found.size())}}});
    bool done = m_history.execute(core::makeSetFeatureInputs(id, inputs)) &&
                m_history.execute(core::makeSetFeatureRefs(id, slot, refs));
    for (std::size_t i = 0; done && i < found.size(); ++i) {
        done = m_history.execute(std::make_unique<core::AddSketchElementCommand>(
            id, found[i].kind, found[i].points, false, core::SketchLink{inputIndex, firstRef + i}));
    }
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return std::nullopt;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    outcome.taken = static_cast<int>(found.size());
    return outcome;
}

std::optional<DocumentModel::EdgesTaken> DocumentModel::takeOverNamed(const QString& stepId,
                                                                      const QString& name) {
    if (!m_result) {
        return std::nullopt;
    }
    const std::string wanted = name.toStdString();
    const bool isEdge = wanted.starts_with("edge[");
    for (const QString& bodyId : takeableBodies(stepId)) {
        const core::Body* body = findBody(bodyId);
        const auto made =
            body != nullptr ? m_result->bodies.find(body->id) : m_result->bodies.end();
        if (made == m_result->bodies.end()) {
            continue;
        }
        try {
            const core::BodyLooks looks =
                core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
            const auto& list = isEdge ? looks.edges : looks.faces;
            const auto hit = std::ranges::find_if(
                list, [&](const core::NamedLook& entry) { return entry.name == wanted; });
            if (hit != list.end()) {
                return takeOverEdges(stepId, bodyId, !isEdge, static_cast<int>(hit->id));
            }
        } catch (const geo::GeometryError&) {
            continue;
        }
    }
    return std::nullopt;
}

bool DocumentModel::unlinkSketchElements(const QString& stepId,
                                         const std::vector<std::string>& elementIds) {
    const core::FeatureId id{stepId.toStdString()};
    const core::Feature* step = m_history.document().findFeature(id);
    if (step == nullptr || !step->sketch) {
        return false;
    }
    std::vector<std::string> linked;
    for (const std::string& element : elementIds) {
        const core::SketchElement* found = step->sketch->find(element);
        if (found != nullptr && found->link) {
            linked.push_back(element);
        }
    }
    if (linked.empty()) {
        return false;
    }
    m_history.beginTransaction(
        {"unlinkSketchElement",
         {{"type", "sketch"},
          {"number", std::to_string(m_history.document().indexOf(id).value_or(0) + 1)},
          {"count", std::to_string(linked.size())}}});
    bool done = true;
    for (const std::string& element : linked) {
        done = done && m_history.execute(core::makeSetSketchLink(id, element, std::nullopt));
    }
    if (!done) {
        m_history.cancelTransaction();
        documentChanged();
        return false;
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

QString DocumentModel::removeFaces(const QString& bodyId, const QVariantList& faceNumbers) {
    std::vector<std::uint32_t> numbers;
    for (const QVariant& number : faceNumbers) {
        numbers.push_back(number.toUInt());
    }
    return addFaceStep(bodyId, "removeFaces", numbers, "faces", {}, "removeFaces");
}

QString DocumentModel::offsetFaces(const QString& bodyId, const QVariantList& faceNumbers) {
    std::vector<std::uint32_t> numbers;
    for (const QVariant& number : faceNumbers) {
        numbers.push_back(number.toUInt());
    }
    if (numbers.empty()) { // no face given: all of them (a fit for the whole body)
        const core::Body* body = findBody(bodyId);
        const auto made = body != nullptr && m_result ? m_result->bodies.find(body->id)
                                                      : decltype(m_result->bodies.end()){};
        if (body == nullptr || !m_result || made == m_result->bodies.end()) {
            return {};
        }
        for (std::size_t i = 1; i <= made->second.faces.size(); ++i) {
            numbers.push_back(static_cast<std::uint32_t>(i));
        }
    }
    return addFaceStep(bodyId, "offsetFaces", numbers, "faces", {}, "offsetFaces");
}

QString DocumentModel::tiltFace(const QString& bodyId, int faceNumber) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::map<std::string, double> values;
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        const auto number = static_cast<std::uint32_t>(faceNumber);
        if (number > looks.faces.size() ||
            looks.faces[number - 1].shape != geo::SignatureShape::plane) {
            return {};
        }
        const geo::ElementSignature& face = looks.faces[number - 1];
        // The hinge is the lowest edge of the face (the one with the smallest height, then the
        // smallest y and x), turned so that a positive angle leans the face outwards.
        const geo::ElementSignature* hinge = nullptr;
        for (const geo::ElementSignature& edge : looks.edges) {
            if (edge.id == 0 || !edge.hasDirection ||
                std::find(edge.faces.begin(), edge.faces.end(), number) == edge.faces.end()) {
                continue;
            }
            const auto key = [](const geo::ElementSignature& e) {
                return std::make_tuple(std::round(e.centroid.z * 1e6),
                                       std::round(e.centroid.y * 1e6),
                                       std::round(e.centroid.x * 1e6));
            };
            if (hinge == nullptr || key(edge) < key(*hinge)) {
                hinge = &edge;
            }
        }
        if (hinge == nullptr) {
            return {};
        }
        geo::Point3d axis = hinge->direction;
        const double length = std::hypot(axis.x, axis.y, axis.z);
        if (!(length > 1e-9)) {
            return {};
        }
        axis = {axis.x / length, axis.y / length, axis.z / length};
        const geo::Point3d far{face.centroid.x - hinge->centroid.x,
                               face.centroid.y - hinge->centroid.y,
                               face.centroid.z - hinge->centroid.z};
        const geo::Point3d swing{axis.y * far.z - axis.z * far.y, axis.z * far.x - axis.x * far.z,
                                 axis.x * far.y - axis.y * far.x};
        if (swing.x * face.direction.x + swing.y * face.direction.y + swing.z * face.direction.z <
            0.0) {
            axis = {-axis.x, -axis.y, -axis.z};
        }
        values = {{"pivotX", hinge->centroid.x},
                  {"pivotY", hinge->centroid.y},
                  {"pivotZ", hinge->centroid.z},
                  {"axisX", axis.x},
                  {"axisY", axis.y},
                  {"axisZ", axis.z}};
    } catch (const geo::GeometryError&) {
        return {};
    }
    return addFaceStep(bodyId, "tiltFace", {static_cast<std::uint32_t>(faceNumber)}, "face", values,
                       "tiltFace");
}

QString DocumentModel::addHelperPlane(const QString& bodyId, int faceNumber) {
    const core::FeatureType* type = m_registry.find("helperPlane");
    if (type == nullptr || !m_result) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    if (!bodyId.isEmpty()) {
        const core::Body* target = findBody(bodyId);
        if (target == nullptr || faceNumber < 1) {
            return {};
        }
        const auto made = m_result->bodies.find(target->id);
        if (made == m_result->bodies.end()) {
            return {};
        }
        try {
            const core::BodyLooks looks =
                core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
            const auto found = std::ranges::find_if(looks.faces, [&](const core::NamedLook& face) {
                return face.id == static_cast<std::uint32_t>(faceNumber);
            });
            const bool round = faceIsRound(bodyId, faceNumber);
            if (found == looks.faces.end() || (!round && !faceIsFlat(bodyId, faceNumber))) {
                return {};
            }
            auto ref = core::makeRef(looks, core::ElementKind::face, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return {};
            }
            draft.refs["plane"] = {std::move(*ref)};
            draft.inputs = {target->id};
            if (round) { // a plane that touches the wall, 0 degrees round the axis to start with
                draft.texts["mode"] = "tangent";
                draft.params.at("angle").expression = "0";
            }
        } catch (const geo::GeometryError&) {
            return {};
        }
    }
    m_history.beginTransaction({"helperPlane", {}});
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id)); // the panel shows its distance and its switch at once
    return toQString(id->value);
}

// A helper axis or point on a face of a body, or without a face (typed numbers).
QString DocumentModel::addHelperAxis(const QString& bodyId, int faceNumber) {
    const bool round = !bodyId.isEmpty() && faceIsRound(bodyId, faceNumber);
    const bool flat = !bodyId.isEmpty() && faceIsFlat(bodyId, faceNumber);
    if (!bodyId.isEmpty() && !round && !flat) {
        return {};
    }
    return addHelperDatum("helperAxis", bodyId, faceNumber, round ? "round" : "faceNormal");
}

QString DocumentModel::addHelperPoint(const QString& bodyId, int faceNumber) {
    if (!bodyId.isEmpty() && !faceIsFlat(bodyId, faceNumber)) {
        return {};
    }
    return addHelperDatum("helperPoint", bodyId, faceNumber, "faceCentre");
}

QString DocumentModel::addHelperDatum(const char* typeName, const QString& bodyId, int faceNumber,
                                      const char* faceMode) {
    const core::FeatureType* type = m_registry.find(typeName);
    if (type == nullptr || !m_result) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    if (!bodyId.isEmpty()) {
        const core::Body* target = findBody(bodyId);
        const auto made =
            target != nullptr ? m_result->bodies.find(target->id) : m_result->bodies.end();
        if (target == nullptr || faceNumber < 1 || made == m_result->bodies.end()) {
            return {};
        }
        try {
            const core::BodyLooks looks =
                core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
            const auto found = std::ranges::find_if(looks.faces, [&](const core::NamedLook& face) {
                return face.id == static_cast<std::uint32_t>(faceNumber);
            });
            if (found == looks.faces.end()) {
                return {};
            }
            auto ref = core::makeRef(looks, core::ElementKind::face, found->id,
                                     core::placementOf(m_history.document(), m_registry,
                                                       m_result->features, found->name));
            if (!ref) {
                return {};
            }
            draft.refs["face"] = {std::move(*ref)};
            draft.inputs = {target->id};
            draft.texts["mode"] = faceMode;
        } catch (const geo::GeometryError&) {
            return {};
        }
    }
    m_history.beginTransaction({typeName, {}});
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(id->value);
}

QString DocumentModel::addMidPlane(const QString& bodyId, int faceA, int faceB) {
    const core::FeatureType* type = m_registry.find("helperPlane");
    const core::Body* target = findBody(bodyId);
    if (type == nullptr || target == nullptr || !m_result || faceA < 1 || faceB < 1 ||
        faceA == faceB || !faceIsFlat(bodyId, faceA) || !faceIsFlat(bodyId, faceB)) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    try {
        const core::BodyLooks looks =
            core::describeBody(made->second.faces, m_kernel->signatures(made->second.solid));
        const auto refOf = [&](int number) -> std::optional<core::PersistentRef> {
            const auto found = std::ranges::find_if(looks.faces, [&](const core::NamedLook& face) {
                return face.id == static_cast<std::uint32_t>(number);
            });
            if (found == looks.faces.end()) {
                return std::nullopt;
            }
            return core::makeRef(looks, core::ElementKind::face, found->id,
                                 core::placementOf(m_history.document(), m_registry,
                                                   m_result->features, found->name));
        };
        auto first = refOf(faceA);
        auto second = refOf(faceB);
        if (!first || !second) {
            return {};
        }
        draft.refs["plane"] = {std::move(*first)};
        draft.refs["plane2"] = {std::move(*second)};
    } catch (const geo::GeometryError&) {
        return {};
    }
    draft.inputs = {target->id};
    draft.texts["mode"] = "midPlane";
    m_history.beginTransaction({"helperPlane", {}});
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        m_history.cancelTransaction();
        return {};
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(id->value);
}

QString DocumentModel::addPattern(const QString& bodyId, const QString& mode) {
    const core::FeatureType* type = m_registry.find("pattern");
    const core::Body* target = findBody(bodyId);
    if (type == nullptr || target == nullptr || !m_result ||
        (mode != QLatin1String("linear") && mode != QLatin1String("circular") &&
         mode != QLatin1String("grid")) ||
        usedUp(target->id)) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    geo::Bounds box;
    try {
        box = m_kernel->exactBounds(made->second.solid);
    } catch (const geo::GeometryError&) {
        return {};
    }
    const double width = box.max.x - box.min.x;
    const double centreX = (box.min.x + box.max.x) / 2.0;
    const double centreY = (box.min.y + box.max.y) / 2.0;
    const double centreZ = (box.min.z + box.max.z) / 2.0;
    const double gap = std::ceil(width + 5.0);
    // A body in the middle of the axis would lie on its own copies: the axis steps aside, by
    // the diagonal of the body and 5 mm, so that six copies in the circle do not touch.
    const double aside = std::ceil(std::hypot(width, box.max.y - box.min.y) + 5.0);
    const bool onAxis = std::hypot(centreX, centreY) < 1e-6;

    core::FeatureDraft draft = core::defaultDraft(*type);
    const auto set = [&](const char* name, double number) {
        draft.params.at(name).expression = digits(number);
    };
    set("spacing", gap);
    // The second way of a grid: as far apart as the body is deep, plus 5 mm.
    set("spacingB", std::ceil(box.max.y - box.min.y + 5.0));
    set("anchorX", centreX);
    set("anchorY", centreY);
    set("anchorZ", centreZ);
    set("axisX", onAxis ? -aside : 0.0);
    if (mode == QLatin1String("circular")) {
        set("count", 6.0);
    }
    draft.texts["mode"] = mode.toStdString();
    draft.inputs = {target->id};
    draft.newBodies = 1;
    const core::Body before = *target;

    m_history.beginTransaction({"pattern", {{"mode", mode.toStdString()}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    core::carryBody(m_history, before, result);
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(result.value);
}

QStringList DocumentModel::addKaleidoscope(const QStringList& bodyIds) {
    const core::FeatureType* type = m_registry.find("kaleidoscope");
    if (type == nullptr || !m_result || bodyIds.isEmpty()) {
        return {};
    }
    std::vector<core::Body> before;
    double low[3] = {0.0, 0.0, 0.0};
    double high[3] = {0.0, 0.0, 0.0};
    for (const QString& id : bodyIds) {
        const core::Body* target = findBody(id);
        if (target == nullptr || usedUp(target->id) ||
            std::ranges::any_of(before, [&](const core::Body& b) { return b.id == target->id; })) {
            return {};
        }
        const auto made = m_result->bodies.find(target->id);
        if (made == m_result->bodies.end()) {
            return {};
        }
        geo::Bounds box;
        try {
            box = m_kernel->exactBounds(made->second.solid);
        } catch (const geo::GeometryError&) {
            return {};
        }
        const double lo[3] = {box.min.x, box.min.y, box.min.z};
        const double hi[3] = {box.max.x, box.max.y, box.max.z};
        for (int i = 0; i < 3; ++i) {
            low[i] = before.empty() ? lo[i] : std::min(low[i], lo[i]);
            high[i] = before.empty() ? hi[i] : std::max(high[i], hi[i]);
        }
        before.push_back(*target);
    }
    // In the middle of the axis the copies would lie on each other: it steps aside, as in
    // `addPattern`.
    const bool onAxis = std::hypot(low[0] + high[0], low[1] + high[1]) < 2e-6;
    const double aside = std::ceil(std::hypot(high[0] - low[0], high[1] - low[1]) + 5.0);
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.params.at("axisX").expression = digits(onAxis ? -aside : 0.0);
    draft.params.at("anchor").expression = digits(std::ceil(high[2] + 5.0));
    for (const core::Body& body : before) {
        draft.inputs.push_back(body.id);
    }
    draft.newBodies = static_cast<int>(before.size());
    const std::vector<core::BodyId> edited = draft.inputs;

    m_history.beginTransaction({"kaleidoscope", {{"count", std::to_string(before.size())}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.size() != before.size()) {
        m_history.cancelTransaction();
        return {};
    }
    const std::vector<core::BodyId> outputs = feature->outputs;
    QStringList results;
    for (std::size_t i = 0; i < outputs.size(); ++i) {
        core::carryBody(m_history, before[i], outputs[i]);
    }
    for (const core::BodyId& output : outputs) {
        core::BodyId shown = output;
        if (outputs.size() > 1) { // each can be moved by a step of its own, as after a mirror
            core::FeatureDraft place = core::defaultDraft(*m_registry.find("place"));
            place.inputs = {output};
            const auto placed = m_history.addFeature(std::move(place));
            const core::Feature* step =
                placed ? m_history.document().findFeature(*placed) : nullptr;
            if (step == nullptr || !carryOntoPlace(output, placed)) {
                m_history.cancelTransaction();
                return {};
            }
            shown = step->outputs.front();
        }
        results << toQString(shown.value);
    }
    if (!finishBodyEdit(edited)) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return results;
}

// --- melting together (AP-4.2)
// ---------------------------------------------------------------------------

std::optional<geo::Bounds> DocumentModel::boundsOfResult(const core::BodyId& id) const {
    if (!m_result) {
        return std::nullopt;
    }
    const auto found = m_result->bodies.find(id);
    if (found == m_result->bodies.end() || (found->second.isFree() && m_meshKernel == nullptr)) {
        return std::nullopt;
    }
    try {
        return found->second.isFree() ? m_meshKernel->bounds(found->second.mesh)
                                      : m_kernel->exactBounds(found->second.solid);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

QString DocumentModel::meltBodies(const QStringList& bodyIds, const QString& mode) {
    const core::FeatureType* type = m_registry.find("smoothCombine");
    if (type == nullptr || bodyIds.size() < 2 ||
        (mode != QLatin1String("union") && mode != QLatin1String("subtract") &&
         mode != QLatin1String("intersect"))) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    double smallest = 0.0;
    for (const QString& id : bodyIds) {
        const core::Body* body = findBody(id);
        if (body == nullptr ||
            std::find(draft.inputs.begin(), draft.inputs.end(), body->id) != draft.inputs.end() ||
            usedUp(body->id)) {
            return {};
        }
        draft.inputs.push_back(body->id);
        if (const auto box = boundsOfResult(body->id)) {
            const double size = std::max(
                {box->max.x - box->min.x, box->max.y - box->min.y, box->max.z - box->min.z});
            smallest = smallest > 0.0 ? std::min(smallest, size) : size;
        }
    }
    // A tenth of the smallest body, so that it can be seen and swallows nothing.
    if (smallest > 0.0) {
        draft.params.at("softness").expression =
            digits(std::round(std::clamp(smallest / 10.0, 1.0, 10.0) * 2.0) / 2.0);
    }
    draft.params.at("nozzle").expression = digits(nozzle());
    draft.texts["mode"] = mode.toStdString();
    draft.newBodies = 1;
    const core::Body target = *findBody(bodyIds.front());
    const std::vector<core::BodyId> edited = draft.inputs;
    const bool staysHole = resultIsHole(edited, mode);

    m_history.beginTransaction({"meltBodies", {{"count", std::to_string(bodyIds.size())}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    core::carryBody(m_history, target, result, staysHole);
    if (!finishBodyEdit(edited)) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(result.value);
}

// One arrow for the softness, beside the place where the first two bodies meet. It stays when the
// value does not work, so that it can be pulled back.
QVariantList DocumentModel::meltHandles(const core::Feature& feature,
                                        const core::FeatureState& state) const {
    const auto softness = state.params.find("softness");
    if (feature.inputs.size() < 2 || softness == state.params.end()) {
        return {};
    }
    const auto first = boundsOfResult(feature.inputs[0]);
    const auto second = boundsOfResult(feature.inputs[1]);
    if (!first || !second) {
        return {};
    }
    const double value = std::max(softness->second.value, 0.0);
    QVariantMap entry;
    entry[QStringLiteral("parameter")] = QStringLiteral("softness");
    entry[QStringLiteral("kind")] = QStringLiteral("distance");
    entry[QStringLiteral("role")] = QStringLiteral("size");
    entry[QStringLiteral("x")] = std::min(first->max.x, second->max.x);
    entry[QStringLiteral("y")] =
        (std::max(first->min.y, second->min.y) + std::min(first->max.y, second->max.y)) / 2.0;
    entry[QStringLiteral("z")] = std::min(first->max.z, second->max.z) + value;
    entry[QStringLiteral("dx")] = 0.0;
    entry[QStringLiteral("dy")] = 0.0;
    entry[QStringLiteral("dz")] = 1.0;
    entry[QStringLiteral("sign")] = 1.0;
    entry[QStringLiteral("travel")] = 1.0;
    entry[QStringLiteral("rise")] = 0.0;
    entry[QStringLiteral("riseDx")] = 0.0;
    entry[QStringLiteral("riseDy")] = 0.0;
    entry[QStringLiteral("riseDz")] = 1.0;
    entry[QStringLiteral("extent")] = value;
    entry[QStringLiteral("whole")] = false;
    entry[QStringLiteral("value")] = softness->second.value;
    return {entry};
}

// ---------------------------------------------------------------------------
// --- deforming (AP-4.3)
// ---------------------------------------------------------------------------

struct DocumentModel::DeformPlace {
    features::DeformAxis axis;
    geo::Bounds box;
    geo::Point3d side;  ///< Where a bend goes to.
    double low = 0.0;   ///< Where the body begins along the axis, seen from its point ...
    double high = 0.0;  ///< ... and ends.
    double aside = 0.0; ///< How far it reaches along `side`.

    geo::Point3d at(double along, double across) const {
        return {axis.point.x + along * axis.way.x + across * side.x,
                axis.point.y + along * axis.way.y + across * side.y,
                axis.point.z + along * axis.way.z + across * side.z};
    }
};

std::optional<DocumentModel::DeformPlace> DocumentModel::deformPlace(const core::Feature& feature,
                                                                     double sideDegrees) const {
    if (feature.inputs.size() != 1 || !m_result) {
        return std::nullopt;
    }
    const auto input = m_result->bodies.find(feature.inputs.front());
    if (input == m_result->bodies.end()) {
        return std::nullopt;
    }
    DeformPlace place;
    try {
        if (input->second.isFree() && m_meshKernel == nullptr) {
            return std::nullopt;
        }
        place.box = input->second.isFree() ? m_meshKernel->bounds(input->second.mesh)
                                           : m_kernel->exactBounds(input->second.solid);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
    const auto axis = features::deformAxisOf(feature, place.box, m_result->sketches);
    if (!axis) {
        return std::nullopt;
    }
    place.axis = *axis;
    place.side = features::deformSide(*axis, sideDegrees);
    for (int corner = 0; corner < 8; ++corner) {
        const geo::Point3d from{
            ((corner & 1) != 0 ? place.box.max.x : place.box.min.x) - axis->point.x,
            ((corner & 2) != 0 ? place.box.max.y : place.box.min.y) - axis->point.y,
            ((corner & 4) != 0 ? place.box.max.z : place.box.min.z) - axis->point.z};
        const auto along = [&from](const geo::Point3d& way) {
            return from.x * way.x + from.y * way.y + from.z * way.z;
        };
        const double height = along(axis->way);
        place.low = corner == 0 ? height : std::min(place.low, height);
        place.high = corner == 0 ? height : std::max(place.high, height);
        place.aside = std::max(place.aside, std::abs(along(place.side)));
    }
    return place;
}

QVariantList DocumentModel::deformHandles(const core::Feature& feature,
                                          const core::FeatureState& state) const {
    QVariantList handles;
    const auto word = feature.texts.find("kind");
    const auto kind = features::parseDeformKind(word == feature.texts.end() ? std::string("twist")
                                                                            : word->second);
    const auto number = [&](const char* name) {
        const auto found = state.params.find(name);
        return found == state.params.end() ? 0.0 : found->second.value;
    };
    const bool bends = kind == features::DeformKind::bend;
    const auto place = deformPlace(feature, bends ? number("bendWay") : 0.0);
    if (!kind || !place) {
        return handles;
    }
    const auto add = [&](const char* name, const geo::Point3d& at, const geo::Point3d& way,
                         double travel, bool whole) -> QVariantMap {
        QVariantMap entry;
        entry[QStringLiteral("parameter")] = QString::fromLatin1(name);
        entry[QStringLiteral("kind")] = QStringLiteral("distance");
        entry[QStringLiteral("role")] = QStringLiteral("size");
        entry[QStringLiteral("x")] = at.x;
        entry[QStringLiteral("y")] = at.y;
        entry[QStringLiteral("z")] = at.z;
        entry[QStringLiteral("dx")] = way.x;
        entry[QStringLiteral("dy")] = way.y;
        entry[QStringLiteral("dz")] = way.z;
        entry[QStringLiteral("sign")] = 1.0;
        entry[QStringLiteral("travel")] = std::max(travel, 0.05);
        entry[QStringLiteral("rise")] = 0.0;
        entry[QStringLiteral("riseDx")] = 0.0;
        entry[QStringLiteral("riseDy")] = 0.0;
        entry[QStringLiteral("riseDz")] = 1.0;
        entry[QStringLiteral("extent")] = 0.0;
        entry[QStringLiteral("whole")] = whole;
        entry[QStringLiteral("value")] = number(name);
        return entry;
    };
    // A ring whose dot stands at `zero` for nothing and goes to `rise` as the value grows.
    const auto ring = [&](const char* name, const geo::Point3d& centre, const geo::Point3d& zero,
                          const geo::Point3d& rise, double radius, double perValue) {
        QVariantMap entry = add(name, centre, zero, 1.0, false);
        entry[QStringLiteral("kind")] = QStringLiteral("angle");
        entry[QStringLiteral("riseDx")] = rise.x;
        entry[QStringLiteral("riseDy")] = rise.y;
        entry[QStringLiteral("riseDz")] = rise.z;
        entry[QStringLiteral("extent")] = radius;
        entry[QStringLiteral("turns")] = true;
        entry[QStringLiteral("perValue")] = perValue;
        return entry;
    };
    const geo::Point3d& a = place->axis.way;
    const geo::Point3d& s = place->side;
    const geo::Bounds& box = place->box;
    const double length = place->high - place->low;
    const geo::Point3d middle{(box.min.x + box.max.x) / 2.0, (box.min.y + box.max.y) / 2.0,
                              (box.min.z + box.max.z) / 2.0};
    const geo::Point3d size{box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z};
    switch (*kind) {
    case features::DeformKind::twist: {
        const geo::Point3d third{a.y * s.z - a.z * s.y, a.z * s.x - a.x * s.z,
                                 a.x * s.y - a.y * s.x};
        const auto by = feature.texts.find("twistBy");
        const bool perLength = by != feature.texts.end() && by->second == "perLength";
        handles.push_back(ring(perLength ? "twistRate" : "twist", place->at(place->high, 0.0), s,
                               third, 1.2 * std::max(place->aside, 1.0), perLength ? length : 1.0));
        break;
    }
    case features::DeformKind::bend: {
        const double from = place->low + length * number("bendFrom") / 100.0;
        handles.push_back(ring("bend", place->at(from, 0.0), a, s,
                               std::max(1.1 * (place->high - from), 1.0), 1.0));
        break;
    }
    case features::DeformKind::taper:
        handles.push_back(add("taper",
                              place->at(place->high, place->aside * number("taper") / 100.0), s,
                              place->aside / 100.0, true));
        break;
    case features::DeformKind::waves: {
        QVariantMap entry =
            add("waveHeight",
                place->at((place->low + place->high) / 2.0, place->aside + number("waveHeight")), s,
                1.0, false);
        entry[QStringLiteral("extent")] = number("waveHeight");
        handles.push_back(entry);
        break;
    }
    case features::DeformKind::bumps: {
        const geo::Point3d up{0.0, 0.0, 1.0};
        QVariantMap entry = add(
            "bumpHeight", {middle.x, middle.y, box.max.z + number("bumpHeight")}, up, 1.0, false);
        entry[QStringLiteral("extent")] = number("bumpHeight");
        handles.push_back(entry);
        break;
    }
    case features::DeformKind::sphere: {
        const double travel = std::max(size.x / 200.0, 0.05);
        handles.push_back(add("roundness",
                              {box.max.x + travel * number("roundness"), middle.y, middle.z},
                              {1.0, 0.0, 0.0}, travel, true));
        break;
    }
    case features::DeformKind::lowPoly: {
        const double travel = std::max(size.z / 250.0, 0.05);
        handles.push_back(add("facets", {middle.x, middle.y, box.max.z + travel * number("facets")},
                              {0.0, 0.0, 1.0}, travel, true));
        break;
    }
    case features::DeformKind::distort:
        handles.push_back(add("stretchX",
                              {middle.x + size.x * number("stretchX") / 200.0, middle.y, middle.z},
                              {1.0, 0.0, 0.0}, size.x / 200.0, true));
        handles.push_back(add("stretchY",
                              {middle.x, middle.y - size.y * number("stretchY") / 200.0, middle.z},
                              {0.0, -1.0, 0.0}, size.y / 200.0, true));
        handles.push_back(add("stretchZ",
                              {middle.x, middle.y, box.min.z + size.z * number("stretchZ") / 100.0},
                              {0.0, 0.0, 1.0}, size.z / 100.0, true));
        break;
    }
    return handles;
}

QVariantMap DocumentModel::deformAxisLine() const {
    QVariantMap line;
    line[QStringLiteral("valid")] = false;
    const auto& steps = m_history.document().features();
    if (m_currentStep < 0 || m_currentStep >= static_cast<int>(steps.size()) ||
        deformAxis(m_currentStep).isEmpty() ||
        steps[static_cast<std::size_t>(m_currentStep)].suppressed) {
        return line;
    }
    const auto place = deformPlace(steps[static_cast<std::size_t>(m_currentStep)], 0.0);
    if (!place) {
        return line;
    }
    const double more = 0.15 * (place->high - place->low) + 2.0;
    const geo::Point3d a = place->at(place->low - more, 0.0);
    const geo::Point3d b = place->at(place->high + more, 0.0);
    line[QStringLiteral("valid")] = true;
    line[QStringLiteral("ax")] = a.x;
    line[QStringLiteral("ay")] = a.y;
    line[QStringLiteral("az")] = a.z;
    line[QStringLiteral("bx")] = b.x;
    line[QStringLiteral("by")] = b.y;
    line[QStringLiteral("bz")] = b.z;
    return line;
}

QString DocumentModel::deformAxis(int index) const {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size())) {
        return {};
    }
    const core::Feature& step = steps[static_cast<std::size_t>(index)];
    const auto word = [&step](const char* name, const char* fallback) {
        const auto found = step.texts.find(name);
        return found == step.texts.end() ? std::string(fallback) : found->second;
    };
    const auto kind = features::parseDeformKind(word("kind", "twist"));
    if (step.type != "deform" || !kind || !features::deformHasAxis(*kind)) {
        return {};
    }
    const std::string axis = word("axis", "z");
    return toQString(axis.starts_with("line:") ? "line:" + word("sketch", "") + ":" + axis.substr(5)
                                               : axis);
}

QVariantList DocumentModel::deformAxes(int index) const {
    QVariantList list;
    if (deformAxis(index).isEmpty()) {
        return list;
    }
    const auto entry = [&list](const QString& value, const QString& kind, const QString& name,
                               int sketch) {
        list.push_back(QVariantMap{{QStringLiteral("value"), value},
                                   {QStringLiteral("kind"), kind},
                                   {QStringLiteral("name"), name},
                                   {QStringLiteral("sketch"), sketch}});
    };
    for (const char* axis : {"x", "y", "z"}) {
        const QString name = QString::fromLatin1(axis);
        entry(name, QStringLiteral("main"), name.toUpper(), 0);
    }
    const auto& steps = m_history.document().features();
    for (int i = 0; i < index && m_result; ++i) {
        const core::Feature& step = steps[static_cast<std::size_t>(i)];
        const auto sketch = m_result->sketches.find(step.id);
        if (step.type != "sketch" || sketch == m_result->sketches.end() || !sketch->second.plane) {
            continue;
        }
        for (const core::SketchElement& element : sketch->second.data.elements) {
            if (element.kind == core::SketchElementKind::line && element.points.size() == 2) {
                entry(QStringLiteral("line:") + toQString(step.id.value) + QLatin1Char(':') +
                          toQString(element.id),
                      QStringLiteral("line"), toQString(element.id), i + 1);
            }
        }
    }
    return list;
}

bool DocumentModel::setDeformWord(int index, const QString& name, const QString& value) {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size()) ||
        steps[static_cast<std::size_t>(index)].type != "deform") {
        return false;
    }
    const core::Feature step = steps[static_cast<std::size_t>(index)]; // as it was before
    std::vector<std::pair<std::string, std::string>> words;
    std::optional<std::pair<std::string, double>> converted;
    if (name == QLatin1String("axis")) {
        const QStringList parts = value.split(QLatin1Char(':'));
        if (parts.size() == 3 && parts[0] == QLatin1String("line")) {
            words = {{"sketch", parts[1].toStdString()},
                     {"axis", "line:" + parts[2].toStdString()}};
        } else if (value == QLatin1String("x") || value == QLatin1String("y") ||
                   value == QLatin1String("z")) {
            words = {{"axis", value.toStdString()}, {"sketch", ""}};
        } else {
            return false;
        }
    } else if (name == QLatin1String("twistBy") &&
               (value == QLatin1String("total") || value == QLatin1String("perLength"))) {
        const auto before = step.texts.find("twistBy");
        if (before != step.texts.end() && before->second == value.toStdString()) {
            return true;
        }
        words = {{"twistBy", value.toStdString()}};
        const bool perLength = value == QLatin1String("perLength");
        const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
        const auto place = deformPlace(step, 0.0);
        const char* from = perLength ? "twist" : "twistRate";
        if (state != nullptr && place && place->high > place->low && state->params.contains(from)) {
            const double length = place->high - place->low;
            const double old = state->params.at(from).value;
            converted = {perLength ? "twistRate" : "twist",
                         perLength ? old / length : old * length};
        }
    } else {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    m_history.beginTransaction({"changeDeform", {}});
    for (const auto& [word, text] : words) {
        if (!m_history.execute(core::makeSetFeatureText(step.id, word, text))) {
            m_history.cancelTransaction();
            return false;
        }
    }
    if (converted) {
        m_history.execute(core::makeSetFeatureValue(
            step.id, converted->first, QString::number(converted->second, 'g', 12).toStdString()));
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

QString DocumentModel::addDeform(const QString& bodyId, const QString& kind) {
    const core::FeatureType* type = m_registry.find("deform");
    const core::Body* target = findBody(bodyId);
    if (type == nullptr || target == nullptr || !m_result ||
        !features::parseDeformKind(kind.toStdString()) || usedUp(target->id)) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.inputs = {target->id};
    draft.newBodies = 1;
    draft.texts["kind"] = kind.toStdString();
    core::Feature trial;
    trial.inputs = draft.inputs;
    const auto place = deformPlace(trial, 0.0);
    if (!place) {
        return {};
    }
    // Numbers that suit the size of the body, rounded so that they are nice to read.
    const auto set = [&](const char* name, double number) {
        const double step = number >= 5.0 ? 1.0 : number >= 1.0 ? 0.5 : 0.1;
        draft.params.at(name).expression =
            QString::number(std::max(std::round(number / step), 1.0) * step, 'g', 6).toStdString();
    };
    draft.params.at("pointSpacing").expression =
        QString::number(nozzle() / 2.0, 'g', 12).toStdString();
    set("waveHeight", place->aside / 10.0);
    set("waveLength", std::max((place->high - place->low) / 4.0, 1.0));
    set("bumpHeight", place->aside / 15.0);
    set("bumpSize", std::max(place->aside / 2.0, 1.0));
    if (place->high > place->low) {
        draft.params.at("twistRate").expression =
            QString::number(90.0 / (place->high - place->low), 'g', 4).toStdString();
    }
    const core::Body before = *target;

    m_history.beginTransaction({"deform", {{"kind", kind.toStdString()}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const core::BodyId result = feature->outputs.front();
    core::carryBody(m_history, before, result);
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(result.value);
}

QString DocumentModel::addMirror(const QString& bodyId, const QString& mode) {
    const core::FeatureType* type = m_registry.find("mirror");
    const core::Body* target = findBody(bodyId);
    if (type == nullptr || target == nullptr || !m_result ||
        (mode != QLatin1String("copy") && mode != QLatin1String("merge") &&
         mode != QLatin1String("only")) ||
        usedUp(target->id)) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    geo::Bounds box;
    try {
        box = m_kernel->exactBounds(made->second.solid);
    } catch (const geo::GeometryError&) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.params.at("planeX").expression = digits(box.max.x);
    draft.params.at("planeY").expression = digits((box.min.y + box.max.y) / 2.0);
    draft.params.at("planeZ").expression = digits((box.min.z + box.max.z) / 2.0);
    draft.texts["mode"] = mode.toStdString();
    draft.inputs = {target->id};
    draft.newBodies = mode == QLatin1String("copy") ? 2 : 1;
    const core::Body before = *target;

    m_history.beginTransaction({"mirror", {{"mode", mode.toStdString()}}});
    const auto id = m_history.addFeature(std::move(draft));
    const core::Feature* feature = id ? m_history.document().findFeature(*id) : nullptr;
    if (feature == nullptr || feature->outputs.empty()) {
        m_history.cancelTransaction();
        return {};
    }
    const std::vector<core::BodyId> outputs = feature->outputs;
    for (const core::BodyId& output : outputs) {
        core::carryBody(m_history, before, output);
    }
    // Two bodies from one step cannot be moved through it: each gets a step of its own that puts
    // it where it is wanted, as after a split (ADR-0010 point 3).
    if (outputs.size() == 2) {
        for (const core::BodyId& output : outputs) {
            core::FeatureDraft place = core::defaultDraft(*m_registry.find("place"));
            place.inputs = {output};
            if (!carryOntoPlace(output, m_history.addFeature(std::move(place)))) {
                m_history.cancelTransaction();
                return {};
            }
        }
    }
    if (!finishBodyEdit({before.id})) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    selectStep(stepIndexOf(*id));
    return toQString(outputs.front().value);
}

bool DocumentModel::setMirrorAxis(int index, int axis) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || axis < 0 || axis > 2 ||
        !m_result) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "mirror" || step.inputs.empty()) {
        return false;
    }
    const auto input = m_result->bodies.find(step.inputs.front());
    if (input == m_result->bodies.end()) {
        return false;
    }
    geo::Bounds box;
    try {
        box = m_kernel->exactBounds(input->second.solid);
    } catch (const geo::GeometryError&) {
        return false;
    }
    const double high[3] = {box.max.x, box.max.y, box.max.z};
    const double low[3] = {box.min.x, box.min.y, box.min.z};
    const core::FeatureId id = step.id;
    static const char* planes[3] = {"planeX", "planeY", "planeZ"};
    static const char* normals[3] = {"normalX", "normalY", "normalZ"};
    const std::uint64_t before = m_history.document().revision();
    const bool own = !m_history.inTransaction();
    if (own) {
        m_history.beginTransaction({"setValue", {{"field", planes[axis]}}});
    }
    bool ok = true;
    for (int i = 0; i < 3 && ok; ++i) {
        ok = m_history.execute(core::makeSetFeatureValue(id, normals[i], i == axis ? "1" : "0")) &&
             m_history.execute(core::makeSetFeatureValue(
                 id, planes[i], digits(i == axis ? high[i] : (low[i] + high[i]) / 2.0)));
    }
    if (own) {
        if (ok) {
            m_history.commitTransaction();
        } else {
            m_history.cancelTransaction();
        }
    }
    if (ok && m_history.document().revision() != before) {
        documentChanged();
    }
    return ok;
}

bool DocumentModel::setPatternDirection(int index, bool circular, int axis, int sign) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) || axis < 0 || axis > 2 ||
        (sign != 1 && sign != -1) || (circular && sign != 1)) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "pattern" && !(circular && step.type == "kaleidoscope")) {
        return false;
    }
    const core::FeatureId id = step.id;
    const char* names[2][3] = {{"dirX", "dirY", "dirZ"}, {"axisDx", "axisDy", "axisDz"}};
    const std::uint64_t before = m_history.document().revision();
    const bool own = !m_history.inTransaction();
    if (own) {
        m_history.beginTransaction({"setValue", {{"field", names[circular ? 1 : 0][axis]}}});
    }
    bool ok = true;
    for (int i = 0; i < 3 && ok; ++i) {
        ok = m_history.execute(core::makeSetFeatureValue(
            id, names[circular ? 1 : 0][i], i == axis ? (sign > 0 ? "1" : "-1") : "0"));
    }
    if (own) {
        if (ok) {
            m_history.commitTransaction();
        } else {
            m_history.cancelTransaction();
        }
    }
    if (ok && m_history.document().revision() != before) {
        documentChanged();
    }
    return ok;
}

namespace {

constexpr double kHelperPlaneHalf = 40.0; // mm: half the side of the square drawn for a plane

struct ShownHelperPlane {
    core::FeatureId id;
    core::SketchPlane plane;
};

} // namespace

// The helper planes that are calculated, switched on and not hidden (AP-2.12c).
static std::vector<ShownHelperPlane> shownHelperPlanes(const core::Document& document,
                                                       const core::RecomputeResult& result) {
    std::vector<ShownHelperPlane> planes;
    for (const core::Feature& feature : document.features()) {
        if (feature.type != core::kHelperPlaneType || feature.suppressed) {
            continue;
        }
        const auto shown = feature.texts.find("shown");
        if (shown != feature.texts.end() && shown->second == "no") {
            continue;
        }
        const auto made = result.sketches.find(feature.id);
        if (made == result.sketches.end() || !made->second.plane) {
            continue;
        }
        planes.push_back({feature.id, *made->second.plane});
    }
    return planes;
}

std::vector<std::array<geo::Point3d, 2>> DocumentModel::helperDatumLines() const {
    std::vector<std::array<geo::Point3d, 2>> lines;
    if (!m_result) {
        return lines;
    }
    constexpr double kHalfAxis = 40.0; // mm: half the length of the line drawn for an axis
    constexpr double kHalfCross = 3.0; // mm: half the size of the cross drawn for a point
    for (const core::Feature& feature : m_history.document().features()) {
        const bool axis = feature.type == "helperAxis";
        if ((!axis && feature.type != "helperPoint") || feature.suppressed) {
            continue;
        }
        const auto shown = feature.texts.find("shown");
        const auto made = m_result->sketches.find(feature.id);
        const core::FeatureState* state = m_result->state(feature.id);
        if ((shown != feature.texts.end() && shown->second == "no") ||
            made == m_result->sketches.end() || !made->second.plane || state == nullptr ||
            state->status != core::FeatureStatus::ok) {
            continue;
        }
        const core::SketchPlane& frame = *made->second.plane;
        const geo::Point3d o = frame.origin();
        const auto at = [&](const geo::Point3d& d, double length) {
            return geo::Point3d{o.x + d.x * length, o.y + d.y * length, o.z + d.z * length};
        };
        if (axis) {
            lines.push_back({at(frame.uAxis(), -kHalfAxis), at(frame.uAxis(), kHalfAxis)});
        } else {
            for (const geo::Point3d d :
                 {geo::Point3d{1, 0, 0}, geo::Point3d{0, 1, 0}, geo::Point3d{0, 0, 1}}) {
                lines.push_back({at(d, -kHalfCross), at(d, kHalfCross)});
            }
        }
    }
    return lines;
}

std::vector<std::array<geo::Point3d, 4>> DocumentModel::helperPlaneCorners() const {
    std::vector<std::array<geo::Point3d, 4>> planes;
    if (!m_result) {
        return planes;
    }
    for (const ShownHelperPlane& shown : shownHelperPlanes(m_history.document(), *m_result)) {
        std::array<geo::Point3d, 4> corners;
        const double signs[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        for (int i = 0; i < 4; ++i) {
            corners[static_cast<std::size_t>(i)] = shown.plane.toWorld(
                {signs[i][0] * kHelperPlaneHalf, signs[i][1] * kHelperPlaneHalf});
        }
        planes.push_back(corners);
    }
    return planes;
}

std::optional<DocumentModel::HelperPlaneHit>
DocumentModel::helperPlaneHit(const geo::Point3d& origin, const geo::Point3d& direction) const {
    if (!m_result) {
        return std::nullopt;
    }
    std::optional<HelperPlaneHit> nearest;
    for (const ShownHelperPlane& shown : shownHelperPlanes(m_history.document(), *m_result)) {
        const geo::Point3d& n = shown.plane.normal();
        const double along = n.x * direction.x + n.y * direction.y + n.z * direction.z;
        if (std::abs(along) < 1e-9) {
            continue; // the ray runs along the plane
        }
        const double t = -shown.plane.heightOf(origin) / along;
        if (t <= 0.0) {
            continue; // behind the eye
        }
        const core::SketchPoint at = shown.plane.toPlane(
            {origin.x + t * direction.x, origin.y + t * direction.y, origin.z + t * direction.z});
        if (std::abs(at.u) > kHelperPlaneHalf || std::abs(at.v) > kHelperPlaneHalf) {
            continue;
        }
        if (!nearest || t < nearest->distance) {
            nearest = HelperPlaneHit{toQString(shown.id.value), t};
        }
    }
    return nearest;
}

QString DocumentModel::addSketchOnHelperPlane(const QString& stepId) {
    const core::FeatureType* type = m_registry.find("sketch");
    const core::Feature* helper =
        m_history.document().findFeature(core::FeatureId{stepId.toStdString()});
    if (type == nullptr || helper == nullptr || !m_result ||
        helper->type != core::kHelperPlaneType || helper->suppressed ||
        m_result->sketches.find(helper->id) == m_result->sketches.end()) {
        return {};
    }
    const core::FeatureState* state = m_result->state(helper->id);
    if (state == nullptr || state->status != core::FeatureStatus::ok) {
        return {};
    }
    core::FeatureDraft draft = core::defaultDraft(*type);
    draft.refs[std::string(core::kDatumSlot)] = {core::datumRefTo(*helper)};
    const auto id = m_history.addFeature(std::move(draft));
    if (!id) {
        return {};
    }
    documentChanged();
    emit historyChanged();
    return toQString(id->value);
}

QVariantMap DocumentModel::datumChoices(int index) const {
    QVariantMap answer;
    QVariantList planes;
    answer[QStringLiteral("current")] = -1;
    answer[QStringLiteral("missing")] = false;
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        answer[QStringLiteral("planes")] = planes;
        return answer;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "split" && step.type != "mirror" && step.type != "draft") {
        answer[QStringLiteral("planes")] = planes;
        return answer;
    }
    const core::PersistentRef* chosen = core::datumRefOf(step);
    bool found = false;
    for (int i = 0; i < index; ++i) {
        const core::Feature& earlier = features[static_cast<std::size_t>(i)];
        if (earlier.type != core::kHelperPlaneType) {
            continue;
        }
        QVariantMap entry;
        entry[QStringLiteral("value")] = earlier.number;
        entry[QStringLiteral("position")] = i + 1;
        const auto distance = earlier.params.find("distance");
        entry[QStringLiteral("distance")] =
            distance != earlier.params.end() ? toQString(distance->second.expression) : QString();
        planes.push_back(entry);
        if (chosen != nullptr && core::namesDatumOf(*chosen, earlier)) {
            answer[QStringLiteral("current")] = earlier.number;
            found = true;
        }
    }
    answer[QStringLiteral("missing")] = chosen != nullptr && !found;
    answer[QStringLiteral("planes")] = planes;
    return answer;
}

bool DocumentModel::setDatum(int index, int number) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (step.type != "split" && step.type != "mirror" && step.type != "draft") {
        return false;
    }
    std::vector<core::PersistentRef> refs;
    if (number >= 0) {
        const auto helper = std::find_if(
            features.begin(), features.begin() + index, [&](const core::Feature& earlier) {
                return earlier.type == core::kHelperPlaneType && earlier.number == number;
            });
        if (helper == features.begin() + index) {
            return false; // only a helper plane that comes before the step
        }
        refs.push_back(core::datumRefTo(*helper));
    }
    const core::PersistentRef* now = core::datumRefOf(step);
    // A draft may name a face instead: choosing a plane here lets go of it.
    const bool face = namesNeutralFace(step);
    if (!face && ((refs.empty() && now == nullptr) ||
                  (!refs.empty() && now != nullptr && *now == refs.front()))) {
        return true; // nothing to change
    }
    const core::FeatureId id = step.id;
    m_history.beginTransaction({"setDatum", {{"type", step.type}}});
    bool ok = m_history.execute(
        core::makeSetFeatureRefs(id, std::string(core::kDatumSlot), std::move(refs)));
    if (ok && face) {
        ok = m_history.execute(
            core::makeSetFeatureRefs(id, std::string(features::kNeutralSlot), {}));
    }
    if (!ok) {
        m_history.cancelTransaction();
    } else {
        finishTransaction();
        documentChanged();
        emit historyChanged();
    }
    return ok;
}

QString DocumentModel::draftNeutralKind(int index) const {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) ||
        features[static_cast<std::size_t>(index)].type != "draft") {
        return {};
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    if (core::datumRefOf(step) != nullptr) {
        return QStringLiteral("plane");
    }
    return namesNeutralFace(step) ? QStringLiteral("face") : QStringLiteral("values");
}

bool DocumentModel::setDraftNeutralPlane(int index, const QString& helperStep) {
    const core::Feature* helper =
        m_history.document().findFeature(core::FeatureId{helperStep.toStdString()});
    if (draftNeutralKind(index).isEmpty() || helper == nullptr) {
        return false;
    }
    return setDatum(index, helper->number);
}

QString DocumentModel::setDraftNeutralFace(int index, const QString& bodyId, int faceNumber) {
    if (draftNeutralKind(index).isEmpty() || !m_result || faceNumber < 1) {
        return QStringLiteral("failed");
    }
    if (m_calculating) {
        return QStringLiteral("busy");
    }
    const core::Document& document = m_history.document();
    const core::Feature& step = document.features()[static_cast<std::size_t>(index)];
    if (step.inputs.size() != 1 || step.outputs.empty()) {
        return QStringLiteral("failed");
    }
    // The clicked body must be what the step made, or what later steps made of that; a step that
    // failed shows the body it works on instead.
    const core::BodyId shown{bodyId.toStdString()};
    core::BodyId made = step.outputs.front();
    while (made != shown) {
        const auto consumer = document.consumerOf(made);
        const core::Feature* next = consumer ? document.findFeature(*consumer) : nullptr;
        if (next == nullptr || next->outputs.empty()) {
            break;
        }
        made = next->outputs.front();
    }
    const auto input = m_result->bodies.find(step.inputs.front());
    const auto clicked = m_result->bodies.find(shown);
    const core::FeatureState* state = m_result->state(step.id);
    if ((made != shown && shown != step.inputs.front()) || input == m_result->bodies.end() ||
        clicked == m_result->bodies.end() || state == nullptr) {
        return QStringLiteral("other");
    }
    std::vector<core::PersistentRef> refs;
    try {
        const core::BodyLooks now =
            core::describeBody(clicked->second.faces, m_kernel->signatures(clicked->second.solid));
        const auto hit =
            std::find_if(now.faces.begin(), now.faces.end(), [&](const core::NamedLook& face) {
                return face.id == static_cast<std::uint32_t>(faceNumber);
            });
        const geo::BodySignatures signatures = m_kernel->signatures(input->second.solid);
        const core::BodyLooks before = core::describeBody(input->second.faces, signatures);
        const auto old = hit == now.faces.end()
                             ? before.faces.end()
                             : std::find_if(before.faces.begin(), before.faces.end(),
                                            [&](const core::NamedLook& face) {
                                                return !hit->name.empty() && face.name == hit->name;
                                            });
        if (old == before.faces.end()) {
            return QStringLiteral("other");
        }
        if (old->id > signatures.faces.size() ||
            signatures.faces[old->id - 1].shape != geo::SignatureShape::plane) {
            return QStringLiteral("curved");
        }
        const auto tilted = state->refs.find("faces");
        if (tilted != state->refs.end() &&
            std::any_of(tilted->second.begin(), tilted->second.end(),
                        [&](const core::ResolvedRef& ref) { return ref.id == old->id; })) {
            return QStringLiteral("tilted");
        }
        auto ref =
            core::makeRef(before, core::ElementKind::face, old->id,
                          core::placementOf(document, m_registry, m_result->features, old->name));
        if (!ref) {
            return QStringLiteral("failed");
        }
        refs.push_back(std::move(*ref));
    } catch (const geo::GeometryError&) {
        return QStringLiteral("failed");
    }
    const std::string slot(features::kNeutralSlot);
    const auto present = step.refs.find(slot);
    if (present != step.refs.end() && present->second == refs &&
        core::datumRefOf(step) == nullptr) {
        return QStringLiteral("same");
    }
    const core::FeatureId id = step.id;
    const bool plane = core::datumRefOf(step) != nullptr;
    m_history.beginTransaction({"setDatum", {{"type", "draft"}}});
    bool ok = m_history.execute(core::makeSetFeatureRefs(id, slot, std::move(refs)));
    if (ok && plane) {
        ok = m_history.execute(core::makeSetFeatureRefs(id, std::string(core::kDatumSlot), {}));
    }
    if (!ok) {
        m_history.cancelTransaction();
        return QStringLiteral("failed");
    }
    finishTransaction();
    documentChanged();
    emit historyChanged();
    return QStringLiteral("set");
}

QVariantList DocumentModel::draftHandles(const core::Feature& feature,
                                         const core::FeatureState& state) const {
    QVariantList handles;
    const auto angle = state.params.find("angle");
    const auto tilted = state.refs.find("faces");
    if (angle == state.params.end() || tilted == state.refs.end() || feature.inputs.size() != 1) {
        return handles;
    }
    const auto body = m_result->bodies.find(feature.inputs.front());
    const auto first = std::find_if(tilted->second.begin(), tilted->second.end(),
                                    [](const core::ResolvedRef& ref) { return ref.id != 0; });
    if (body == m_result->bodies.end() || first == tilted->second.end()) {
        return handles;
    }
    const core::SketchPlane* datum = nullptr;
    if (const core::PersistentRef* named = core::datumRefOf(feature)) {
        for (const core::Feature& helper : m_history.document().features()) {
            const auto plane = m_result->sketches.find(helper.id);
            if (core::namesDatumOf(*named, helper) && plane != m_result->sketches.end() &&
                plane->second.plane) {
                datum = &*plane->second.plane;
            }
        }
        if (datum == nullptr) {
            return handles;
        }
    }
    std::optional<std::uint32_t> flat;
    const auto neutralFace = state.refs.find(std::string(features::kNeutralSlot));
    if (neutralFace != state.refs.end() && !neutralFace->second.empty()) {
        flat = neutralFace->second.front().id;
    }
    geo::Point3d pivot;
    geo::Point3d zero;   // from the pivot to the dot at an angle of 0: along the face
    geo::Point3d inward; // the way a growing angle takes the dot
    double radius = 0.0;
    try {
        const features::DraftNeutral neutral =
            features::draftNeutral(*m_kernel, body->second.solid, state.params, datum, flat);
        const geo::FaceAnchor face = m_kernel->faceAnchor(body->second.solid, first->id);
        const geo::Bounds box = m_kernel->bounds(body->second.solid);
        const geo::Point3d u = neutral.pull;
        const geo::Point3d n = face.way;
        const double square = u.x * n.x + u.y * n.y + u.z * n.z;
        zero = {u.x - square * n.x, u.y - square * n.y, u.z - square * n.z};
        const double length = std::hypot(zero.x, zero.y, zero.z);
        if (length < 1e-6) {
            return handles; // the face stands square to the pull
        }
        zero = {zero.x / length, zero.y / length, zero.z / length};
        inward = {-n.x, -n.y, -n.z};
        const auto height = [&](const geo::Point3d& p) {
            return (p.x - neutral.point.x) * u.x + (p.y - neutral.point.y) * u.y +
                   (p.z - neutral.point.z) * u.z;
        };
        // How far the body reaches along the pull, or against it if it lies behind the plane.
        double above = 0.0;
        double below = 0.0;
        for (int i = 0; i < 8; ++i) {
            const double at =
                height({(i & 1) != 0 ? box.max.x : box.min.x, (i & 2) != 0 ? box.max.y : box.min.y,
                        (i & 4) != 0 ? box.max.z : box.min.z});
            above = std::max(above, at);
            below = std::min(below, at);
        }
        const double reach = above > -below ? above : below;
        const double along = zero.x * u.x + zero.y * u.y + zero.z * u.z; // positive: = length
        const double down = height(face.point) / along;
        pivot = {face.point.x - down * zero.x, face.point.y - down * zero.y,
                 face.point.z - down * zero.z};
        radius = reach / along;
        if (radius < 0.0) {
            radius = -radius;
            zero = {-zero.x, -zero.y, -zero.z};
            inward = {-inward.x, -inward.y, -inward.z};
        }
    } catch (const geo::GeometryError&) {
        return handles; // the angle can still be typed
    }
    if (!(radius > 1e-6)) {
        return handles;
    }
    QVariantMap entry;
    entry[QStringLiteral("parameter")] = QStringLiteral("angle");
    entry[QStringLiteral("kind")] = QStringLiteral("angle");
    entry[QStringLiteral("role")] = QStringLiteral("size");
    entry[QStringLiteral("x")] = pivot.x;
    entry[QStringLiteral("y")] = pivot.y;
    entry[QStringLiteral("z")] = pivot.z;
    entry[QStringLiteral("dx")] = zero.x;
    entry[QStringLiteral("dy")] = zero.y;
    entry[QStringLiteral("dz")] = zero.z;
    entry[QStringLiteral("sign")] = 1.0;
    entry[QStringLiteral("travel")] = 1.0;
    entry[QStringLiteral("rise")] = 0.0;
    entry[QStringLiteral("riseDx")] = inward.x;
    entry[QStringLiteral("riseDy")] = inward.y;
    entry[QStringLiteral("riseDz")] = inward.z;
    entry[QStringLiteral("extent")] = radius;
    entry[QStringLiteral("value")] = angle->second.value;
    handles.push_back(entry);
    return handles;
}

QVariantList DocumentModel::tiltHandles(const core::Feature& feature,
                                        const core::FeatureState& state) const {
    QVariantList handles;
    const auto number = [&](const char* name) {
        const auto found = state.params.find(name);
        return found == state.params.end() ? 0.0 : found->second.value;
    };
    const auto angle = state.params.find("angle");
    const auto tilted = state.refs.find("face");
    if (angle == state.params.end() || tilted == state.refs.end() || tilted->second.empty() ||
        tilted->second.front().id == 0 || feature.inputs.size() != 1) {
        return handles;
    }
    const auto body = m_result->bodies.find(feature.inputs.front());
    if (body == m_result->bodies.end()) {
        return handles;
    }
    const geo::Point3d pivot{number("pivotX"), number("pivotY"), number("pivotZ")};
    const geo::Point3d axis{number("axisX"), number("axisY"), number("axisZ")};
    const double axisLength = std::hypot(axis.x, axis.y, axis.z);
    if (!(axisLength > 1e-9)) {
        return handles; // no hinge: the angle can still be typed
    }
    geo::Point3d zero;
    geo::Point3d rise;
    double radius = 0.0;
    try {
        const geo::FaceAnchor face =
            m_kernel->faceAnchor(body->second.solid, tilted->second.front().id);
        const geo::Point3d a{axis.x / axisLength, axis.y / axisLength, axis.z / axisLength};
        const geo::Point3d across{face.point.x - pivot.x, face.point.y - pivot.y,
                                  face.point.z - pivot.z};
        const double along = across.x * a.x + across.y * a.y + across.z * a.z;
        zero = {across.x - along * a.x, across.y - along * a.y, across.z - along * a.z};
        const double length = std::hypot(zero.x, zero.y, zero.z);
        if (!(length > 1e-6)) {
            return handles;
        }
        zero = {zero.x / length, zero.y / length, zero.z / length};
        // A growing angle turns right-handed about the hinge: the face moves along axis x zero.
        rise = {a.y * zero.z - a.z * zero.y, a.z * zero.x - a.x * zero.z,
                a.x * zero.y - a.y * zero.x};
        radius = 2.0 * length; // the hinge is the lowest edge: the middle is half way up
    } catch (const geo::GeometryError&) {
        return handles;
    }
    QVariantMap entry;
    entry[QStringLiteral("parameter")] = QStringLiteral("angle");
    entry[QStringLiteral("kind")] = QStringLiteral("angle");
    entry[QStringLiteral("role")] = QStringLiteral("size");
    entry[QStringLiteral("x")] = pivot.x;
    entry[QStringLiteral("y")] = pivot.y;
    entry[QStringLiteral("z")] = pivot.z;
    entry[QStringLiteral("dx")] = zero.x;
    entry[QStringLiteral("dy")] = zero.y;
    entry[QStringLiteral("dz")] = zero.z;
    entry[QStringLiteral("sign")] = 1.0;
    entry[QStringLiteral("travel")] = 1.0;
    entry[QStringLiteral("rise")] = 0.0;
    entry[QStringLiteral("riseDx")] = rise.x;
    entry[QStringLiteral("riseDy")] = rise.y;
    entry[QStringLiteral("riseDz")] = rise.z;
    entry[QStringLiteral("extent")] = radius;
    entry[QStringLiteral("value")] = angle->second.value;
    handles.push_back(entry);
    return handles;
}

QString DocumentModel::drillHole(const QString& bodyId, int faceNumber) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        const auto number = static_cast<std::uint32_t>(faceNumber);
        if (number > looks.faces.size() ||
            looks.faces[number - 1].shape != geo::SignatureShape::plane) {
            return {};
        }
    } catch (const geo::GeometryError&) {
        return {};
    }
    // Where the grips of the hole stand: the middle of the face and its two ways (as the step
    // itself works them out from the face).
    std::map<std::string, double> values{
        {"diameter", 3.4}, {"depth", 10.0}, {"correction", currentPrinter().holeCorrection}};
    try {
        const geo::FlatFace face =
            m_kernel->flatFace(made->second.solid, static_cast<std::uint32_t>(faceNumber));
        const core::SketchPlane plane =
            core::planeOnFace(face.centre, face.normal, face.longestEdge);
        const auto put = [&values](const std::string& prefix, const geo::Point3d& p) {
            values[prefix + "X"] = p.x;
            values[prefix + "Y"] = p.y;
            values[prefix + "Z"] = p.z;
        };
        put("anchor", plane.origin());
        const auto way = [&values](const char letter, const geo::Point3d& p) {
            const std::string prefix = std::string("anchor") + letter;
            values[prefix + "x"] = p.x;
            values[prefix + "y"] = p.y;
            values[prefix + "z"] = p.z;
        };
        way('D', face.normal);
        way('U', plane.uAxis());
        way('V', plane.vAxis());
    } catch (const geo::GeometryError&) {
        // No grips then: the hole itself is still made.
    }
    return addFaceStep(bodyId, "hole", {static_cast<std::uint32_t>(faceNumber)}, "face", values,
                       "drillHole");
}

QString DocumentModel::cutThread(const QString& bodyId, int faceNumber) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::string size;
    try {
        const geo::RoundFace face =
            m_kernel->roundFace(made->second.solid, static_cast<std::uint32_t>(faceNumber));
        const features::ThreadSide side =
            face.outside ? features::ThreadSide::bolt : features::ThreadSide::nut;
        size = std::string(features::nearestThread(2.0 * face.radius, side).size);
    } catch (const geo::GeometryError&) {
        return {};
    }
    return addFaceStep(bodyId, "thread", {static_cast<std::uint32_t>(faceNumber)}, "face",
                       {{"clearance", features::kThreadClearance}}, "cutThread", false,
                       {{"threadSize", size}});
}

std::optional<geo::RoundFace> DocumentModel::roundFaceOn(const geo::Solid& solid,
                                                         std::uint32_t faceId) const {
    try {
        return m_kernel->roundFace(solid, faceId);
    } catch (const geo::GeometryError&) {
        return std::nullopt;
    }
}

std::optional<std::map<std::string, double>>
DocumentModel::letteringValues(const QString& bodyId, int faceNumber, bool engrave,
                               geo::LetteringSpec lettering, const QVariantList& clicked) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    const auto faceId = static_cast<std::uint32_t>(faceNumber);
    std::map<std::string, double> values{{"height", engrave ? 0.4 : 0.8}, {"nozzle", nozzle()}};
    const auto withRoom =
        [&values](const geo::TextRoom& room) -> std::optional<std::map<std::string, double>> {
        if (!(room.size > 0.0)) {
            return {}; // no room anywhere on the face
        }
        values["size"] = room.size;
        values["u"] = room.at.x;
        values["v"] = room.at.y;
        return values;
    };
    try {
        if (const auto ground = inkGroundOn(target->id, faceId)) {
            std::optional<geo::Point3d> point;
            if (clicked.size() == 3) {
                point = {clicked[0].toDouble(), clicked[1].toDouble(), clicked[2].toDouble()};
            }
            const auto frame = ground->uprightAt(point);
            if (!frame) {
                return {};
            }
            values.merge(features::valuesOf(ground->placeOf(*frame)));
            putAnchor(values, frame->origin,
                      {{'D', outOf(*frame)}, {'U', frame->u}, {'V', frame->v}});
            return withRoom(textRoomOn(*ground, *frame, lettering, 0.0));
        }
        if (made->second.isFree()) {
            return {};
        }
        double around = 0.0;
        if (const auto round = roundFaceOn(made->second.solid, faceId)) {
            around = features::angleAround(*round, letteringSide(*round, clicked));
        }
        features::LetteringPlace place =
            features::letteringPlace(*m_kernel, made->second.solid, faceId, around, 0.0);
        const geo::Point3d u = place.frame.u;
        const geo::Point3d v = place.frame.v;
        const geo::Point3d out{u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
        values["anchorR"] = place.round;
        values["around"] = around;
        // Upright on a wall, and to be read from the front on a lid: of the four ways along the
        // plane the one whose letters point up (or to the back) most. On a lying pin the text runs
        // along it, wherever round it that is.
        const bool lying = std::abs(out.z) > 0.7;
        double upOfU = lying ? u.y : u.z;
        double upOfV = lying ? v.y : v.z;
        if (place.round != 0.0 && std::abs(v.z) < 0.7) {
            upOfV = 0.0;
            if (std::abs(upOfU) < 1e-6) {
                upOfU = 1.0;
            }
        }
        const std::pair<double, double> ways[] = {
            {0.0, upOfV}, {90.0, -upOfU}, {-90.0, upOfU}, {180.0, -upOfV}};
        double best = -2.0;
        for (const auto& [degrees, up] : ways) {
            if (up > best + 1e-9) {
                best = up;
                values["upright"] = degrees;
            }
        }
        place = features::letteringPlace(*m_kernel, made->second.solid, faceId, around,
                                         values["upright"]);
        putAnchor(values, place.frame.origin,
                  {{'D', out}, {'U', place.frame.u}, {'V', place.frame.v}});
    } catch (const geo::GeometryError&) {
        return {}; // neither flat nor evenly round
    }
    return withRoom(textRoomOn(made->second.solid, faceId, lettering, 0.0, values["around"],
                               values["upright"]));
}

bool DocumentModel::placeTextAnew(int stepIndex) {
    const auto& features = m_history.document().features();
    if (!m_result || stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(stepIndex)];
    const core::FeatureState* state = m_result->state(step.id);
    if ((step.type != "emboss" && !isMotif(step)) || step.inputs.size() != 1 || state == nullptr) {
        return false;
    }
    const auto face = state->refs.find("face");
    std::map<std::string, double> values;
    try {
        const auto ground = inkGroundOn(
            step.inputs.front(),
            face != state->refs.end() && !face->second.empty() ? face->second.front().id : 0);
        const auto frame =
            ground ? ground->find(inkPlaceIn(state->params), /*unsure=*/true) : std::nullopt;
        if (!frame) {
            return false;
        }
        values = features::valuesOf(ground->placeOf(*frame));
        putAnchor(values, frame->origin, {{'D', outOf(*frame)}, {'U', frame->u}, {'V', frame->v}});
    } catch (const geo::GeometryError&) {
        return false;
    }
    const core::FeatureId id = step.id;
    m_history.beginTransaction({"placeTextAnew", {}});
    for (const auto& [name, value] : values) {
        if (!m_history.execute(core::makeSetFeatureValue(id, name, digits(value)))) {
            m_history.cancelTransaction();
            return false;
        }
    }
    finishTransaction();
    documentChanged();
    return true;
}

bool DocumentModel::textStaysExact(const QString& bodyId, int faceNumber) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || !m_result) {
        return false;
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end() || made->second.isFree()) {
        return false;
    }
    try {
        return features::takesExactLettering(*m_kernel, made->second.solid,
                                             static_cast<std::uint32_t>(faceNumber));
    } catch (const geo::GeometryError&) {
        return false;
    }
}

// A free-form body has no faces a step could name: it keeps the place alone.
std::vector<std::uint32_t> DocumentModel::letteringFaces(const QString& bodyId,
                                                         int faceNumber) const {
    return isFreeForm(bodyId) ? std::vector<std::uint32_t>{}
                              : std::vector<std::uint32_t>{static_cast<std::uint32_t>(faceNumber)};
}

QString DocumentModel::embossFace(const QString& bodyId, int faceNumber, const QString& mode,
                                  const QVariantList& clicked) {
    const bool engrave = mode == QLatin1String("engrave");
    const core::FeatureDraft draft = core::defaultDraft(*m_registry.find("emboss"));
    geo::LetteringSpec lettering;
    lettering.text = draft.texts.at("text");
    lettering.font = draft.texts.at("font");
    const auto values = letteringValues(bodyId, faceNumber, engrave, lettering, clicked);
    return !values ? QString()
                   : addFaceStep(bodyId, "emboss", letteringFaces(bodyId, faceNumber), "face",
                                 *values, engrave ? "engraveText" : "embossText", true,
                                 {{"mode", engrave ? "engrave" : "emboss"}});
}

bool DocumentModel::replaceLogo(const QString& stepId, const QString& fileName,
                                std::vector<std::uint8_t> drawing) {
    const core::Feature* step = m_history.document().findFeature({stepId.toStdString()});
    if (step == nullptr || step->type != "emboss" ||
        !m_history.execute(
            core::makeReplaceFile(step->id, fileName.toStdString(), std::move(drawing)))) {
        return false;
    }
    documentChanged();
    return true;
}

QString DocumentModel::embossLogo(const QString& fileName, std::vector<std::uint8_t> drawing,
                                  double ratio, const QString& bodyId, int faceNumber,
                                  const QVariantList& clicked) {
    geo::LetteringSpec lettering;
    lettering.logo = boxAround(ratio);
    const auto values = letteringValues(bodyId, faceNumber, false, lettering, clicked);
    return !values ? QString()
                   : addFaceStep(bodyId, "emboss", letteringFaces(bodyId, faceNumber), "face",
                                 *values, "embossLogo", true, {{"mode", "emboss"}},
                                 {fileName.toStdString(), std::move(drawing)});
}

QString DocumentModel::addMotif(const QString& fileName, std::vector<std::uint8_t> drawing,
                                const QString& mode, const QString& bodyId, int faceNumber,
                                const QVariantList& at) {
    io::Motif motif;
    const auto wanted = features::motifModeFrom(mode.toStdString());
    if (!wanted || io::readMotif(drawing, motif).error != io::MotifError::none ||
        motif.layers.size() > static_cast<std::size_t>(features::kMostMotifLayers)) {
        return {};
    }
    // On the bed there is nothing it could stand on: it is a body.
    const bool alone = bodyId.isEmpty() || *wanted == features::MotifMode::body;
    std::map<std::string, std::string> texts{
        {"mode", features::motifModeWord(alone ? features::MotifMode::body : *wanted)},
        {"nameDe", motif.name.de},
        {"nameEn", motif.name.en}};
    std::vector<core::Color> layers;
    layers.reserve(motif.layers.size());
    for (const io::MotifLayer& layer : motif.layers) {
        layers.push_back(layer.color);
    }
    const double usual = std::max(motif.minWidth, 40.0);
    if (alone) {
        const core::FeatureType* type = m_registry.find(features::kMotifType);
        core::FeatureDraft draft = core::defaultDraft(*type);
        draft.params["width"].expression = digits(usual);
        const char* const axes[] = {"x", "y", "z"};
        for (int i = 0; i < 3 && at.size() == 3; ++i) {
            draft.params[axes[i]].expression = digits(at[i].toDouble());
        }
        for (auto& [name, text] : texts) {
            draft.texts[name] = std::move(text);
        }
        m_history.beginTransaction({"addMotif", {}});
        const std::size_t steps = m_history.document().features().size();
        std::vector<core::ImportedPart> parts;
        parts.push_back({std::move(draft), {}, std::nullopt});
        m_history.execute(
            core::makeImportFile(fileName.toStdString(), std::move(drawing), std::move(parts)));
        const auto& features = m_history.document().features();
        if (features.size() <= steps || features.back().outputs.empty()) {
            m_history.cancelTransaction();
            return {};
        }
        const core::BodyId made = features.back().outputs.front();
        paintMotif(features.back(), made, layers);
        finishTransaction();
        documentChanged();
        emit historyChanged();
        return toQString(made.value);
    }
    geo::LetteringSpec room;
    room.logo = boxAround(motif.height / motif.width);
    auto values = letteringValues(bodyId, faceNumber, false, room, at);
    if (!values) {
        return {};
    }
    // As large as there is room, but no larger than one would like it at first.
    const auto size = values->extract("size");
    values->emplace("width", std::min(size.mapped(), usual));
    values->erase("height");
    values->erase("nozzle");
    return addFaceStep(bodyId, std::string(features::kMotifType),
                       letteringFaces(bodyId, faceNumber), "face", *values, "addMotif", true, texts,
                       {fileName.toStdString(), std::move(drawing)},
                       [this, layers](const core::Feature& step, const core::BodyId& body) {
                           paintMotif(step, body, layers);
                       });
}

void DocumentModel::paintMotif(const core::Feature& step, const core::BodyId& body,
                               const std::vector<core::Color>& layers) {
    if (step.texts.at("mode") == features::motifModeWord(features::MotifMode::through)) {
        return; // a hole has no layers
    }
    std::vector<std::string> names; // `step` does not outlive the first change
    for (std::size_t i = 0; i < layers.size(); ++i) {
        names.push_back(features::motifLayerFaces(step, i));
    }
    for (std::size_t i = 0; i < layers.size(); ++i) {
        m_history.execute(core::makeSetFaceColor(body, names[i], layers[i]));
    }
}

QString DocumentModel::perforateFace(const QString& bodyId, int faceNumber,
                                     const QString& pattern) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    const double least = currentPrinter().minWall;
    std::map<std::string, double> values{
        {"minWeb", least}, {"web", std::max(1.6, 2.0 * least)}, {"margin", std::max(3.0, least)}};
    values["cellSize"] = std::max(8.0, 2.0 * geo::smallestCellSize(values["web"]));
    if (pattern == QLatin1String("voronoi")) {
        values["seed"] = QRandomGenerator::global()->bounded(1, 1000);
    }
    try {
        const geo::FlatFace face =
            m_kernel->flatFace(made->second.solid, static_cast<std::uint32_t>(faceNumber));
        const core::SketchPlane plane =
            core::planeOnFace(face.centre, face.normal, face.longestEdge);
        putAnchor(values, plane.origin(), {{'D', face.normal}, {'U', plane.uAxis()}});
    } catch (const geo::GeometryError&) {
        return {}; // not a flat face
    }
    return addFaceStep(bodyId, "perforate", {static_cast<std::uint32_t>(faceNumber)}, "face",
                       values, "perforateFace", false, {{"pattern", pattern.toStdString()}});
}

QString DocumentModel::knurlFace(const QString& bodyId, int faceNumber, const QString& style) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::map<std::string, double> values;
    try {
        const geo::RoundFace face =
            m_kernel->roundFace(made->second.solid, static_cast<std::uint32_t>(faceNumber));
        if (!face.outside || !face.full) {
            return {};
        }
        // A groove about every 2 mm, 0.6 mm deep, less on a thin pin.
        const double around = 2.0 * std::numbers::pi * face.radius;
        const double count = std::clamp(std::round(around / 2.0), 8.0, 500.0);
        values["count"] = count;
        values["depth"] =
            std::floor(std::min({0.6, 0.3 * face.radius, 0.4 * around / count}) * 100.0) / 100.0;
        const auto [at, out] = frontOf(face);
        putAnchor(values, at, {{'D', out}});
    } catch (const geo::GeometryError&) {
        return {}; // not a round face
    }
    return addFaceStep(bodyId, "knurl", {static_cast<std::uint32_t>(faceNumber)}, "face", values,
                       "knurlFace", false, {{"knurlStyle", style.toStdString()}});
}

bool DocumentModel::takesTexture(const QString& bodyId, int faceNumber) const {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || faceNumber < 1 || !m_result) {
        return false;
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end() || made->second.isFree()) {
        return false;
    }
    try {
        return features::textureGroundOf(*m_kernel, made->second.solid,
                                         static_cast<std::uint32_t>(faceNumber))
            .has_value();
    } catch (const geo::GeometryError&) {
        return false;
    }
}

QString DocumentModel::textureFace(const QString& bodyId, int faceNumber, const QString& style) {
    const auto kind = features::parseTextureStyle(style.toStdString());
    if (!kind || !takesTexture(bodyId, faceNumber)) {
        return {};
    }
    const geo::Solid& solid = m_result->bodies.at(findBody(bodyId)->id).solid;
    const auto number = static_cast<std::uint32_t>(faceNumber);
    // A size and a depth that suit the structure; the points as close as the nozzle can show.
    std::map<std::string, double> values{{"pointSpacing", nozzle() / 2.0}};
    switch (*kind) {
    case geo::TextureStyle::wood:
        values["structureSize"] = 4.0;
        values["depth"] = 0.6;
        break;
    case geo::TextureStyle::leather:
        values["structureSize"] = 4.0;
        values["depth"] = 0.5;
        break;
    case geo::TextureStyle::hammered:
        values["structureSize"] = 8.0;
        values["depth"] = 0.8;
        break;
    case geo::TextureStyle::waves:
        values["structureSize"] = 5.0;
        values["depth"] = 1.0;
        break;
    }
    if (geo::textureIsRandom(*kind)) {
        values["seed"] = QRandomGenerator::global()->bounded(1, 1000);
    }
    try {
        const auto ground = features::textureGroundOf(*m_kernel, solid, number);
        if (ground->radius > 0.0) {
            const auto [at, out] = frontOf(m_kernel->roundFace(solid, number));
            // Seen from the wall of a hole, outwards is towards the axis.
            const double way = ground->outside ? 1.0 : -1.0;
            putAnchor(values, at,
                      {{'D', {way * out.x, way * out.y, way * out.z}}, {'U', ground->x}});
        } else {
            putAnchor(values, ground->origin, {{'D', ground->out}, {'U', ground->x}});
        }
    } catch (const geo::GeometryError&) {
        return {};
    }
    return addFaceStep(bodyId, "texture", {number}, "face", values, "textureFace", false,
                       {{"textureStyle", style.toStdString()}});
}

QString DocumentModel::texturePreview(const QString& style, int seed, double width, double height) {
    const auto kind = features::parseTextureStyle(style.toStdString());
    if (!kind || !(width > 1.0) || !(height > 1.0) || width > 1000.0 || height > 1000.0) {
        return {};
    }
    geo::TextureSpec spec;
    spec.style = *kind;
    spec.seed = static_cast<std::uint32_t>(std::max(0, seed));
    double level = 0.5; // the picture is the line at this depth
    switch (*kind) {
    case geo::TextureStyle::wood:
        spec.scale = 0.2 * height;
        break;
    case geo::TextureStyle::leather:
        spec.scale = 0.3 * height;
        break;
    case geo::TextureStyle::hammered:
        spec.scale = 0.36 * height;
        level = 0.45;
        break;
    case geo::TextureStyle::waves:
        spec.scale = 0.25 * height;
        break;
    }
    // Along a grid of squares, each cut into two triangles: the line goes straight through each.
    const double step = height / 40.0;
    const double margin = 0.06 * height;
    const auto columns = static_cast<int>((width - 2.0 * margin) / step);
    const auto rows = static_cast<int>((height - 2.0 * margin) / step);
    const auto stride = static_cast<std::size_t>(columns) + 1;
    std::vector<double> depth;
    depth.reserve(stride * (static_cast<std::size_t>(rows) + 1));
    for (int j = 0; j <= rows; ++j) {
        for (int i = 0; i <= columns; ++i) {
            depth.push_back(geo::textureAt(spec, {margin + i * step, margin + j * step}) - level);
        }
    }
    QString path;
    using Node = std::pair<int, int>;
    const auto at = [&](const Node& n) {
        return depth[static_cast<std::size_t>(n.second) * stride +
                     static_cast<std::size_t>(n.first)];
    };
    const auto triangle = [&](const std::array<Node, 3>& nodes) {
        char letter = 'M';
        for (std::size_t k = 0; k < 3; ++k) {
            const Node& a = nodes[k];
            const Node& b = nodes[(k + 1) % 3];
            const double da = at(a);
            const double db = at(b);
            if ((da < 0.0) == (db < 0.0)) {
                continue;
            }
            const double t = da / (da - db);
            path += QLatin1Char(letter) +
                    QString::number(margin + (a.first + t * (b.first - a.first)) * step, 'f', 1) +
                    QLatin1Char(' ') +
                    QString::number(margin + (a.second + t * (b.second - a.second)) * step, 'f', 1);
            letter = 'L';
        }
    };
    for (int j = 0; j < rows; ++j) {
        for (int i = 0; i < columns; ++i) {
            triangle({Node{i, j}, Node{i + 1, j}, Node{i + 1, j + 1}});
            triangle({Node{i, j}, Node{i + 1, j + 1}, Node{i, j + 1}});
        }
    }
    return path;
}

bool DocumentModel::rollSeed(int stepIndex) {
    const auto& features = m_history.document().features();
    if (stepIndex < 0 || stepIndex >= static_cast<int>(features.size())) {
        return false;
    }
    const auto& params = features[static_cast<std::size_t>(stepIndex)].params;
    const auto seed = params.find("seed");
    if (seed == params.end()) {
        return false;
    }
    QString next;
    do {
        next = QString::number(QRandomGenerator::global()->bounded(1, 1000));
    } while (next.toStdString() == seed->second.expression);
    return setStepValue(stepIndex, QStringLiteral("seed"), next);
}

QString DocumentModel::openingsPreview(const QString& pattern, int seed, double width,
                                       double height) {
    geo::OpeningSpec spec;
    spec.pattern = pattern == QLatin1String("honeycomb")  ? geo::OpeningPattern::honeycomb
                   : pattern == QLatin1String("circles")  ? geo::OpeningPattern::circles
                   : pattern == QLatin1String("diamonds") ? geo::OpeningPattern::diamonds
                                                          : geo::OpeningPattern::voronoi;
    spec.cellSize = 0.36 * height;
    spec.web = 0.07 * height;
    spec.margin = 0.04 * height;
    spec.seed = static_cast<std::uint32_t>(std::max(0, seed));
    if (!(width > 1.0) || !(height > 1.0) || width > 1000.0 || height > 1000.0) {
        return {};
    }
    QString path;
    const auto put = [&path](char letter, double x, double y) {
        path += QLatin1Char(letter) + QString::number(x, 'f', 2) + QLatin1Char(' ') +
                QString::number(y, 'f', 2);
    };
    for (const geo::PatternCell& cell :
         geo::patternOpenings({{{0, 0}, {width, 0}, {width, height}, {0, height}}}, spec)) {
        const std::size_t count = cell.core.size();
        char letter = 'M';
        for (std::size_t i = 0; i < count; ++i) { // an arc about every corner
            const geo::Point2d& at = cell.core[i];
            const geo::Point2d& before = cell.core[(i + count - 1) % count];
            const geo::Point2d& after = cell.core[(i + 1) % count];
            double from = std::atan2(at.y - before.y, at.x - before.x) - std::numbers::pi / 2.0;
            double to = std::atan2(after.y - at.y, after.x - at.x) - std::numbers::pi / 2.0;
            if (count == 1) {
                from = 0.0;
                to = 2.0 * std::numbers::pi;
            } else if (to < from) {
                to += 2.0 * std::numbers::pi;
            }
            const int steps = count == 1 ? 24 : 4;
            for (int k = 0; k <= steps; ++k) {
                const double angle = from + (to - from) * k / steps;
                put(letter, at.x + cell.radius * std::cos(angle),
                    at.y + cell.radius * std::sin(angle));
                letter = 'L';
            }
        }
        path += QLatin1Char('Z');
    }
    return path;
}

double DocumentModel::printerClearance() const {
    const double play = currentPrinter().clearance;
    return play > 0.0 && play <= 0.5 ? play : features::kFitClearance;
}

// --- generators (AP-4.8) ----------------------------------------------------------------------

std::pair<const core::Feature*, const core::GeneratorType*>
DocumentModel::generatorAt(int index) const {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size())) {
        return {nullptr, nullptr};
    }
    const core::Feature& step = steps[static_cast<std::size_t>(index)];
    return {&step, dynamic_cast<const core::GeneratorType*>(m_registry.find(step.type))};
}

core::ResolvedParams DocumentModel::generatorParams(const core::Feature& step,
                                                    const core::GeneratorType& type) const {
    core::ResolvedParams params = type.defaults();
    const core::FeatureState* state = m_result ? m_result->state(step.id) : nullptr;
    for (auto& [name, value] : params) {
        const auto given = step.params.find(name);
        if (given == step.params.end()) {
            continue;
        }
        // A plain number is known at once, a formula once the model is calculated.
        if (isPlainNumber(given->second.expression)) {
            const core::QuantityKind kind =
                value.dimension == core::Dimension{1, 0}   ? core::QuantityKind::length
                : value.dimension == core::Dimension{0, 1} ? core::QuantityKind::angle
                                                           : core::QuantityKind::plain;
            value.value =
                core::evaluateExpression(given->second.expression, kind, {},
                                         m_history.document().settings().defaultUnitMillimetres)
                    .value_or(value.value);
        } else if (state != nullptr && state->params.contains(name)) {
            value.value = state->params.at(name).value;
        }
    }
    return params;
}

QVariantMap DocumentModel::generatorInfo(int index) const {
    const auto [step, type] = generatorAt(index);
    if (type == nullptr) {
        return {{QStringLiteral("valid"), false}};
    }
    QVariantList limits;
    for (const core::ValueLimits& limit : type->limits(generatorParams(*step, *type))) {
        QVariantList choices;
        for (const double choice : limit.choices) {
            choices.push_back(choice);
        }
        limits.push_back(QVariantMap{{QStringLiteral("name"), toQString(limit.name)},
                                     {QStringLiteral("min"), limit.min},
                                     {QStringLiteral("max"), limit.max},
                                     {QStringLiteral("step"), limit.step},
                                     {QStringLiteral("whole"), limit.whole},
                                     {QStringLiteral("toggle"), limit.toggle},
                                     {QStringLiteral("choices"), choices},
                                     {QStringLiteral("active"), limit.active}});
    }
    return {{QStringLiteral("valid"), true},
            {QStringLiteral("type"), toQString(step->type)},
            {QStringLiteral("variants"), static_cast<int>(type->galleryVariants().size())},
            {QStringLiteral("limits"), limits}};
}

int DocumentModel::generatorBehind(int index) const {
    const auto& steps = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(steps.size())) {
        return -1;
    }
    const core::Feature& step = steps[static_cast<std::size_t>(index)];
    if (step.type != "place" || step.inputs.size() != 1) {
        return -1;
    }
    const core::Body* part = m_history.document().findBody(step.inputs.front());
    const int maker = part != nullptr ? stepIndexOf(part->createdBy) : -1;
    return generatorAt(maker).second != nullptr ? maker : -1;
}

bool DocumentModel::setGeneratorValues(core::FeatureId id, const core::GeneratorValues& values,
                                       const char* historyKey) {
    const core::Feature* step = m_history.document().findFeature(id);
    if (step == nullptr || m_history.inTransaction()) {
        return false;
    }
    const std::uint64_t before = m_history.document().revision();
    const double unit = m_history.document().settings().defaultUnitMillimetres;
    const core::FeatureType* type = m_registry.find(step->type);
    m_history.beginTransaction({historyKey, {{"type", step->type}}});
    for (const core::ParamSpec& spec : type->parameters()) {
        const auto value = values.find(spec.name);
        if (value == values.end()) {
            continue;
        }
        std::string text = QString::number(value->second, 'g', 10).toStdString();
        if (spec.kind == core::QuantityKind::length && unit != 1.0) {
            text += " mm"; // a bare number would be read in the unit of the document
        }
        if (!m_history.execute(core::makeSetFeatureValue(id, spec.name, text))) {
            m_history.cancelTransaction();
            return false;
        }
    }
    finishTransaction();
    if (m_history.document().revision() != before) {
        documentChanged();
    }
    emit historyChanged();
    return true;
}

bool DocumentModel::surpriseStep(int index, qint64 seed) {
    const auto [step, type] = generatorAt(index);
    if (type == nullptr) {
        return false;
    }
    const std::uint64_t throwOfDice =
        seed >= 0 ? static_cast<std::uint64_t>(seed) : QRandomGenerator::global()->generate64();
    return setGeneratorValues(step->id,
                              type->randomize(throwOfDice, core::GeneratorType::RandomRange::nice,
                                              generatorParams(*step, *type)),
                              "surprise");
}

bool DocumentModel::applyGeneratorVariant(int index, int variant) {
    const auto [step, type] = generatorAt(index);
    if (type == nullptr) {
        return false;
    }
    const std::vector<core::GeneratorValues> variants = type->galleryVariants();
    return variant >= 0 && variant < static_cast<int>(variants.size()) &&
           setGeneratorValues(step->id, variants[static_cast<std::size_t>(variant)],
                              "generatorVariant");
}

QString DocumentModel::applyFit(const QString& bodyId, const QVariantList& faceNumbers,
                                const QString& kind, double clearance) {
    if (features::findFitKind(kind.toStdString()) == nullptr) {
        return {};
    }
    std::vector<std::uint32_t> numbers;
    for (const QVariant& number : faceNumbers) {
        numbers.push_back(number.toUInt());
    }
    const double play = clearance > 0.0 ? clearance : printerClearance();
    return addFaceStep(bodyId, "fit", numbers, "faces", {{"clearance", play}}, "applyFit", false,
                       {{"fitKind", kind.toStdString()}});
}

QStringList DocumentModel::addFitTestParts() {
    const auto draftOf = [&](const char* type, const std::map<std::string, std::string>& values) {
        core::FeatureDraft draft = core::defaultDraft(*m_registry.find(type));
        for (const auto& [name, text] : values) {
            draft.params.at(name).expression = text;
        }
        return draft;
    };
    constexpr double pitch = 16.0;
    m_history.beginTransaction({"addFitTestParts", {}});
    const auto fail = [&]() {
        m_history.cancelTransaction();
        return QStringList{};
    };
    const auto bodyOfStep = [&](const std::optional<core::FeatureId>& id) -> const core::BodyId* {
        const core::Feature* f = id ? m_history.document().findFeature(*id) : nullptr;
        return f != nullptr && !f->outputs.empty() ? &f->outputs.front() : nullptr;
    };
    const auto plate = m_history.addFeature(draftOf(
        "box", {{"width", "84"}, {"depth", "20"}, {"height", "4"}, {"x", "0"}, {"y", "0"}}));
    const core::BodyId* plateBody = bodyOfStep(plate);
    if (plateBody == nullptr) {
        return fail();
    }
    const core::BodyId plateId = *plateBody;
    std::vector<core::BodyId> cuts{plateId};
    const auto at = [](int i) { return digits((i - 2) * pitch); };
    int i = 0;
    for (const double step : features::kCalibrationSteps) {
        const auto tool = m_history.addFeature(draftOf("cylinder", {{"radius", digits(5.0 + step)},
                                                                    {"height", "12"},
                                                                    {"x", at(i)},
                                                                    {"y", "0"},
                                                                    {"z", "-4"}}));
        const core::BodyId* toolBody = bodyOfStep(tool);
        if (toolBody == nullptr) {
            return fail();
        }
        cuts.push_back(*toolBody);
        ++i;
    }
    core::FeatureDraft cut = core::defaultDraft(*m_registry.find("combine"));
    cut.texts["mode"] = "subtract";
    cut.inputs = cuts;
    cut.newBodies = 1;
    const auto drilled = m_history.addFeature(std::move(cut));
    const core::BodyId* drilledBody = bodyOfStep(drilled);
    if (drilledBody == nullptr) {
        return fail();
    }
    const core::BodyId drilledId = *drilledBody;
    // The comb: a strip as carrier with five pins of 10 mm, in the order of the holes.
    const auto strip = m_history.addFeature(draftOf(
        "box", {{"width", "84"}, {"depth", "14"}, {"height", "2"}, {"x", "0"}, {"y", "40"}}));
    const core::BodyId* stripBody = bodyOfStep(strip);
    if (stripBody == nullptr) {
        return fail();
    }
    std::vector<core::BodyId> parts{*stripBody};
    for (int k = 0; k < 5; ++k) {
        const auto pin = m_history.addFeature(
            draftOf("cylinder",
                    {{"radius", "5"}, {"height", "6.5"}, {"x", at(k)}, {"y", "40"}, {"z", "1.5"}}));
        const core::BodyId* pinBody = bodyOfStep(pin);
        if (pinBody == nullptr) {
            return fail();
        }
        parts.push_back(*pinBody);
    }
    core::FeatureDraft join = core::defaultDraft(*m_registry.find("combine"));
    join.texts["mode"] = "merge";
    join.inputs = parts;
    join.newBodies = 1;
    const auto comb = m_history.addFeature(std::move(join));
    const core::BodyId* combBody = bodyOfStep(comb);
    if (combBody == nullptr) {
        return fail();
    }
    m_history.execute(core::makeSetBodyName(drilledId, tr("Fit test plate").toStdString()));
    m_history.execute(core::makeSetBodyName(*combBody, tr("Fit test pins").toStdString()));
    const core::BodyId combId = *combBody;
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return {toQString(drilledId.value), toQString(combId.value)};
}

namespace {

/// What a hole of one kind takes from the table row of a screw (AP-2.7c, decision 4): the word of
/// the step and the five values. Values the kind does not need are 0. `kind` is one of plain,
/// counterbore, countersink, nutTrap, tapDrill (the thread hole is a plain hole of core size).
struct HoleFromTable {
    std::string word = "plain";
    double diameter = 0.0;
    double headDiameter = 0.0;
    double headDepth = 0.0;
    double nutWidth = 0.0;
    double nutDepth = 0.0;
};

std::optional<HoleFromTable> holeFromTable(const features::MetricScrew& screw,
                                           const QString& kind) {
    HoleFromTable hole;
    hole.diameter = features::clearanceDiameter(screw, features::ClearanceFit::medium);
    if (kind == QLatin1String("counterbore")) {
        hole.word = "counterbore";
        hole.headDiameter = screw.socketHeadDiameter;
        hole.headDepth = screw.socketHeadHeight;
    } else if (kind == QLatin1String("countersink")) {
        hole.word = "countersink";
        hole.headDiameter = screw.countersinkDiameter;
    } else if (kind == QLatin1String("nutTrap")) {
        hole.word = "nutTrap";
        hole.nutWidth = screw.nutWidth;
        hole.nutDepth = screw.nutHeight;
    } else if (kind == QLatin1String("tapDrill")) {
        hole.diameter = screw.tapDrill;
    } else if (kind != QLatin1String("plain")) {
        return std::nullopt;
    }
    return hole;
}

double holeNumber(const core::Feature& step, const char* name) {
    const auto found = step.params.find(name);
    if (found == step.params.end()) {
        return std::nan("");
    }
    return core::evaluateExpression(found->second.expression, core::QuantityKind::length)
        .value_or(std::nan(""));
}

} // namespace

QVariantMap DocumentModel::holeScrewOf(int index) const {
    QVariantMap answer{{"size", QString()}, {"kind", QStringLiteral("plain")}};
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) ||
        features[static_cast<std::size_t>(index)].type != "hole") {
        return answer;
    }
    const core::Feature& step = features[static_cast<std::size_t>(index)];
    const auto word = step.texts.find("kind");
    if (word != step.texts.end()) {
        answer["kind"] = QString::fromStdString(word->second);
    }
    const std::string stored = word != step.texts.end() ? word->second : "plain";
    const double diameter = holeNumber(step, "diameter");
    const double headDiameter = holeNumber(step, "headDiameter");
    const double headDepth = holeNumber(step, "headDepth");
    const double nutWidth = holeNumber(step, "nutWidth");
    const double nutDepth = holeNumber(step, "nutDepth");
    const auto same = [](double a, double b) { return std::abs(a - b) <= 1e-6; };
    for (const features::MetricScrew& screw : features::metricScrews()) {
        for (const char* kind : {"plain", "tapDrill", "counterbore", "countersink", "nutTrap"}) {
            const auto table = holeFromTable(screw, QLatin1String(kind));
            if (table && table->word == stored) {
                if (same(diameter, table->diameter) && same(headDiameter, table->headDiameter) &&
                    same(headDepth, table->headDepth) && same(nutWidth, table->nutWidth) &&
                    same(nutDepth, table->nutDepth)) {
                    answer["size"] =
                        QString::fromUtf8(screw.size.data(), static_cast<int>(screw.size.size()));
                    answer["kind"] = QLatin1String(kind);
                    return answer;
                }
            }
        }
    }
    return answer;
}

bool DocumentModel::setHoleScrew(int index, const QString& size, const QString& kind) {
    const auto& features = m_history.document().features();
    if (index < 0 || index >= static_cast<int>(features.size()) ||
        features[static_cast<std::size_t>(index)].type != "hole") {
        return false;
    }
    const features::MetricScrew* screw = nullptr;
    if (size.isEmpty()) {
        // No size is marked (a typed diameter): take the row whose through hole is nearest.
        const double diameter = holeNumber(features[static_cast<std::size_t>(index)], "diameter");
        double best = 1e300;
        for (const features::MetricScrew& row : features::metricScrews()) {
            const double gap = std::abs(
                features::clearanceDiameter(row, features::ClearanceFit::medium) - diameter);
            if (gap < best) {
                best = gap;
                screw = &row;
            }
        }
    } else {
        screw = features::findMetricScrew(size.toStdString());
    }
    if (screw == nullptr) {
        return false;
    }
    const std::optional<HoleFromTable> table = holeFromTable(*screw, kind);
    if (!table) {
        return false;
    }
    const std::string word = table->word;
    const core::FeatureId id = features[static_cast<std::size_t>(index)].id;
    const auto number = [](double value) { return QString::number(value, 'g', 15).toStdString(); };
    m_history.beginTransaction({"setText", {{"name", "kind"}}});
    bool ok = m_history.execute(core::makeSetFeatureText(id, "kind", word));
    const std::pair<const char*, double> values[] = {
        {"diameter", table->diameter},
        {"headDiameter", table->headDiameter},
        {"headDepth", table->headDepth},
        {"nutWidth", table->nutWidth},
        {"nutDepth", table->nutDepth},
        // What the printer of the document takes away
        // (AP-2.7f); the table sizes stay as they are.
        {"correction", currentPrinter().holeCorrection}};
    for (const auto& [name, value] : values) {
        ok = ok && m_history.execute(core::makeSetFeatureValue(id, name, number(value)));
    }
    if (!ok) {
        m_history.cancelTransaction();
        return false;
    }
    m_history.commitTransaction();
    documentChanged();
    emit historyChanged();
    return true;
}

QString DocumentModel::shellBody(const QString& bodyId, const QVariantList& openFaces) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::vector<std::uint32_t> open;
    for (const QVariant& number : openFaces) {
        open.push_back(number.toUInt());
    }
    std::map<std::string, double> values;
    try {
        if (open.empty()) {
            // The top: the flat face that looks up and lies highest.
            const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
            double highest = -1e300;
            for (const geo::ElementSignature& face : looks.faces) {
                if (face.shape == geo::SignatureShape::plane && face.direction.z > 0.9 &&
                    face.centroid.z > highest) {
                    highest = face.centroid.z;
                    open = {face.id};
                }
            }
        }
        if (!open.empty()) {
            // The grip stands on the first open face and points into the body.
            const geo::FaceAnchor anchor = m_kernel->faceAnchor(made->second.solid, open.front());
            values = {{"anchorX", anchor.point.x}, {"anchorY", anchor.point.y},
                      {"anchorZ", anchor.point.z}, {"anchorDx", -anchor.way.x},
                      {"anchorDy", -anchor.way.y}, {"anchorDz", -anchor.way.z}};
        }
    } catch (const geo::GeometryError&) {
        values.clear(); // no grip, the wall can still be typed
    }
    return addFaceStep(bodyId, "shell", open, "openFaces", values, "shellBody", true);
}

bool DocumentModel::setShellWallFaces(const QString& bodyId, const QVariantList& faceNumbers) {
    const auto& features = m_history.document().features();
    if (!m_result || m_calculating || m_currentStep < 0 ||
        m_currentStep >= static_cast<int>(features.size())) {
        return false;
    }
    const core::Feature& step = features[static_cast<std::size_t>(m_currentStep)];
    const auto input = step.inputs.size() == 1 ? m_result->bodies.find(step.inputs.front())
                                               : m_result->bodies.end();
    const auto shown = m_result->bodies.find(core::BodyId{bodyId.toStdString()});
    if (step.type != "shell" || input == m_result->bodies.end() ||
        shown == m_result->bodies.end()) {
        return false;
    }
    std::vector<core::PersistentRef> refs;
    try {
        const core::BodyLooks now =
            core::describeBody(shown->second.faces, m_kernel->signatures(shown->second.solid));
        const core::BodyLooks before =
            core::describeBody(input->second.faces, m_kernel->signatures(input->second.solid));
        for (const QVariant& number : faceNumbers) {
            const auto hit =
                std::find_if(now.faces.begin(), now.faces.end(), [&](const core::NamedLook& face) {
                    return face.id == number.toUInt();
                });
            // A face of the outside carries the name of the face of the body the step works on.
            const auto old = hit == now.faces.end()
                                 ? before.faces.end()
                                 : std::find_if(before.faces.begin(), before.faces.end(),
                                                [&](const core::NamedLook& face) {
                                                    return face.name == hit->name;
                                                });
            if (old == before.faces.end()) {
                return false;
            }
            auto ref = core::makeRef(
                before, core::ElementKind::face, old->id,
                core::placementOf(m_history.document(), m_registry, m_result->features, old->name));
            if (!ref) {
                return false;
            }
            refs.push_back(std::move(*ref));
        }
    } catch (const geo::GeometryError&) {
        return false;
    }
    const core::FeatureId id = step.id;
    const bool on = !refs.empty();
    const auto expression = [&](const char* name) {
        return m_history.document().findFeature(id)->params.at(name).expression;
    };
    m_history.beginTransaction({"editWallFaces", {{"count", std::to_string(refs.size())}}});
    bool done = m_history.execute(core::makeSetFeatureRefs(id, "wallFaces", std::move(refs)));
    const auto thin = core::evaluateExpression(expression("thickness"), core::QuantityKind::length);
    const auto other =
        core::evaluateExpression(expression("wallThickness"), core::QuantityKind::length);
    if (done && !on && other.value_or(0.0) != 0.0) {
        done = m_history.execute(core::makeSetFeatureValue(id, "wallThickness", "0"));
    } else if (done && on && other.value_or(0.0) == 0.0 && thin) {
        done =
            m_history.execute(core::makeSetFeatureValue(id, "wallThickness", digits(2.0 * *thin)));
    }
    if (!done) {
        m_history.cancelTransaction();
        return false;
    }
    finishTransaction();
    documentChanged();
    return true;
}

QVariantMap DocumentModel::shellToolClick(const QString& target, const QString& bodyId,
                                          int faceNumber, bool extend) {
    QString body = target;
    const auto answer = [&](const char* outcome) {
        return QVariantMap{{QStringLiteral("outcome"), QString::fromLatin1(outcome)},
                           {QStringLiteral("body"), body}};
    };
    if (!m_result || faceNumber < 1) {
        return answer("failed");
    }
    if (m_calculating) {
        return answer("busy"); // the numbers of the faces may be about to change
    }
    const core::Document& document = m_history.document();
    const auto shellMaking = [&](const core::BodyId& made) -> const core::Feature* {
        for (const core::Feature& feature : document.features()) {
            if (feature.type == "shell" && !feature.suppressed && feature.inputs.size() == 1 &&
                !feature.outputs.empty() && feature.outputs.front() == made) {
                return &feature;
            }
        }
        return nullptr;
    };
    const core::BodyId shown{bodyId.toStdString()};
    const core::Feature* step = shellMaking(core::BodyId{target.toStdString()});
    bool onStep = false;
    if (step != nullptr) {
        // The clicked body is what the step made, or what later steps made of that.
        core::BodyId made = step->outputs.front();
        while (made != shown) {
            const auto consumer = document.consumerOf(made);
            const core::Feature* next = consumer ? document.findFeature(*consumer) : nullptr;
            if (next == nullptr || next->outputs.empty()) {
                break;
            }
            made = next->outputs.front();
        }
        // A step that failed shows the body it works on instead.
        onStep = made == shown || (shown == step->inputs.front() &&
                                   !m_result->bodies.contains(step->outputs.front()));
    }
    if (!onStep) {
        if (shellMaking(shown) != nullptr) {
            body = bodyId;
            return answer("chosen");
        }
        const QString made = shellBody(bodyId, {});
        if (made.isEmpty()) {
            return answer("failed");
        }
        body = made;
        return answer("made");
    }

    const core::FeatureState* state = m_result->state(step->id);
    const auto input = m_result->bodies.find(step->inputs.front());
    const auto clicked = m_result->bodies.find(shown);
    if (state == nullptr || input == m_result->bodies.end() || clicked == m_result->bodies.end()) {
        return answer("failed");
    }
    if (state->status == core::FeatureStatus::warning) {
        return answer("help");
    }
    const auto slot = step->refs.find("openFaces");
    std::vector<core::PersistentRef> refs;
    if (slot != step->refs.end()) {
        refs = slot->second;
    }
    const auto resolved = state->refs.find("openFaces");
    if (!refs.empty() &&
        (resolved == state->refs.end() || resolved->second.size() != refs.size())) {
        return answer("help");
    }
    std::vector<std::uint32_t> numbers; // of the open faces on the body the step works on
    for (std::size_t i = 0; i < refs.size(); ++i) {
        numbers.push_back(resolved->second[i].id);
    }
    const char* outcome = "failed";
    std::map<std::string, double> anchorValues;
    try {
        const core::BodyLooks now =
            core::describeBody(clicked->second.faces, m_kernel->signatures(clicked->second.solid));
        const auto hit =
            std::find_if(now.faces.begin(), now.faces.end(), [&](const core::NamedLook& face) {
                return face.id == static_cast<std::uint32_t>(faceNumber);
            });
        if (hit == now.faces.end() || hit->name.empty()) {
            return answer("inner");
        }
        const core::BodyLooks before =
            core::describeBody(input->second.faces, m_kernel->signatures(input->second.solid));
        // A face of the outside, and the rim of an opening, carry the name of the face of the
        // body the step works on.
        const auto old =
            std::find_if(before.faces.begin(), before.faces.end(),
                         [&](const core::NamedLook& face) { return face.name == hit->name; });
        if (old == before.faces.end()) {
            return answer("inner");
        }
        const auto at = std::find(numbers.begin(), numbers.end(), old->id);
        const bool isOpen = at != numbers.end();
        const auto makeOpening = [&]() {
            return core::makeRef(
                before, core::ElementKind::face, old->id,
                core::placementOf(document, m_registry, m_result->features, old->name));
        };
        if (isOpen && (extend || numbers.size() == 1)) {
            if (numbers.size() == 1) {
                return answer(extend ? "last" : "same");
            }
            refs.erase(refs.begin() + (at - numbers.begin()));
            numbers.erase(at);
            outcome = "removed";
        } else {
            auto ref = makeOpening();
            if (!ref) {
                return answer("failed");
            }
            if (!extend) {
                refs.clear();
                numbers.clear();
            }
            refs.push_back(std::move(*ref));
            numbers.push_back(old->id);
            outcome = extend ? "added" : "set";
        }
        // The grip stands on the first open face and points into the body.
        const geo::FaceAnchor anchor = m_kernel->faceAnchor(input->second.solid, numbers.front());
        anchorValues = {{"anchorX", anchor.point.x}, {"anchorY", anchor.point.y},
                        {"anchorZ", anchor.point.z}, {"anchorDx", -anchor.way.x},
                        {"anchorDy", -anchor.way.y}, {"anchorDz", -anchor.way.z}};
    } catch (const geo::GeometryError&) {
        return answer("failed");
    }
    const core::FeatureId id = step->id;
    m_history.beginTransaction({"editOpenFaces", {{"count", std::to_string(refs.size())}}});
    bool done = m_history.execute(core::makeSetFeatureRefs(id, "openFaces", std::move(refs)));
    for (const auto& [name, value] : anchorValues) {
        // A value that already stands there is no change.
        const core::Feature* feature = document.findFeature(id);
        const std::string text = digits(value);
        if (done && feature != nullptr && feature->params.at(name).expression != text) {
            done = m_history.execute(core::makeSetFeatureValue(id, name, text));
        }
    }
    if (!done) {
        m_history.cancelTransaction();
        return answer("failed");
    }
    finishTransaction();
    documentChanged();
    return answer(outcome);
}

QString DocumentModel::draftFaces(const QString& bodyId, const QVariantList& faceNumbers) {
    const core::Body* target = findBody(bodyId);
    if (target == nullptr || !m_result) {
        return {};
    }
    const auto made = m_result->bodies.find(target->id);
    if (made == m_result->bodies.end()) {
        return {};
    }
    std::vector<std::uint32_t> faces;
    for (const QVariant& number : faceNumbers) {
        faces.push_back(number.toUInt());
    }
    std::map<std::string, double> values;
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        if (faces.empty()) {
            for (const geo::ElementSignature& face : looks.faces) {
                const bool upright =
                    face.shape == geo::SignatureShape::plane && std::abs(face.direction.z) < 0.5;
                const bool around = face.shape == geo::SignatureShape::cylinder &&
                                    std::abs(face.direction.z) > 0.99;
                if (upright || around) {
                    faces.push_back(face.id);
                }
            }
        }
        const geo::SolidReport report = m_kernel->measure(made->second.solid);
        values = {{"neutralX", 0.5 * (report.boxMin.x + report.boxMax.x)},
                  {"neutralY", 0.5 * (report.boxMin.y + report.boxMax.y)},
                  {"neutralZ", report.boxMin.z},
                  {"pullX", 0.0},
                  {"pullY", 0.0},
                  {"pullZ", 1.0}};
    } catch (const geo::GeometryError&) {
        return {};
    }
    return addFaceStep(bodyId, "draft", faces, "faces", values, "draftFaces");
}

QVariantList DocumentModel::faceFeature(const QString& bodyId, int faceNumber) const {
    QVariantList list;
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result || faceNumber < 1) {
        return list;
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end()) {
        return list;
    }
    try {
        const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
        const auto start = static_cast<std::uint32_t>(faceNumber);
        if (start > looks.faces.size()) {
            return list;
        }
        const auto curved = [&](std::uint32_t id) {
            return looks.faces[id - 1].shape != geo::SignatureShape::plane;
        };
        std::set<std::uint32_t> chosen{start};
        if (curved(start)) {
            // The curved faces that run into each other (a rounding that turns a corner).
            std::vector<std::uint32_t> queue{start};
            while (!queue.empty()) {
                const std::uint32_t at = queue.back();
                queue.pop_back();
                for (const std::uint32_t next : looks.faces[at - 1].faces) {
                    if (next >= 1 && next <= looks.faces.size() && curved(next) &&
                        chosen.insert(next).second) {
                        queue.push_back(next);
                    }
                }
            }
            // The flat floor of a blind hole: a flat face whose only neighbours are in the set.
            for (const geo::ElementSignature& face : looks.faces) {
                if (face.shape == geo::SignatureShape::plane && !face.faces.empty() &&
                    std::all_of(face.faces.begin(), face.faces.end(),
                                [&](std::uint32_t id) { return chosen.contains(id); })) {
                    chosen.insert(face.id);
                }
            }
        }
        for (const std::uint32_t id : chosen) {
            list.append(id);
        }
    } catch (const geo::GeometryError&) {
        list.clear();
    }
    return list;
}

QString DocumentModel::roundVerticalEdges(const QString& bodyId) {
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || usedUp(body->id)) {
        return {};
    }
    const QVariantList vertical = edgesOf(bodyId, QStringLiteral("vertical"), 0);
    if (vertical.isEmpty()) {
        return {};
    }
    const core::Feature* maker = m_history.document().findFeature(body->createdBy);
    const auto state = maker != nullptr && m_result ? m_result->state(maker->id) : nullptr;
    if (maker != nullptr && maker->type == "box" && state != nullptr &&
        state->status == core::FeatureStatus::ok) {
        const auto value = [&](const char* name) {
            const auto found = state->params.find(name);
            return found == state->params.end() ? 0.0 : found->second.value;
        };
        const bool turned = value("rotX") != 0.0 || value("rotY") != 0.0 || value("rotZ") != 0.0;
        if (!turned && value("cornerRadius") == 0.0) {
            const double radius = std::max(
                0.1,
                std::floor(std::min(5.0, 0.2 * std::min(value("width"), value("depth"))) * 10.0) /
                    10.0);
            if (setStepValue(stepIndexOf(maker->id), QStringLiteral("cornerRadius"),
                             QString::number(radius, 'f', 1))) {
                return bodyId;
            }
            return {};
        }
    }
    return blendEdges(bodyId, vertical, QStringLiteral("fillet"));
}

QVariantMap DocumentModel::faceAnchor(const QString& bodyId, int number) const {
    QVariantMap anchor;
    anchor[QStringLiteral("valid")] = false;
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result || number < 1) {
        return anchor;
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end()) {
        return anchor;
    }
    try {
        const geo::FaceAnchor spot =
            m_kernel->faceAnchor(made->second.solid, static_cast<std::uint32_t>(number));
        const geo::Transform3 place = shownPlace(body->id).move;
        const geo::Point3d point = geo::apply(place, spot.point);
        const geo::Point3d way = geo::applyToDirection(place, spot.way);
        anchor[QStringLiteral("valid")] = true;
        anchor[QStringLiteral("x")] = point.x;
        anchor[QStringLiteral("y")] = point.y;
        anchor[QStringLiteral("z")] = point.z;
        anchor[QStringLiteral("dx")] = way.x;
        anchor[QStringLiteral("dy")] = way.y;
        anchor[QStringLiteral("dz")] = way.z;
        // A basic shape keeps its measure dots; the arrow is for every other body.
        const core::Feature* maker = m_history.document().findFeature(body->createdBy);
        const std::string type = maker != nullptr ? maker->type : std::string();
        const bool combined =
            type == "combine" || type == "place" || type == "split" || type == "fillet" ||
            type == "chamfer" || type == "pushFace" || type == "stretch" || type == "removeFaces" ||
            type == "offsetFaces" || type == "tiltFace" || type == "hole" || type == "thread" ||
            type == "fit" || type == "shell" || type == "draft" || type == "perforate" ||
            type == "knurl" || type == "emboss" || (type == "motif" && !maker->inputs.empty());
        anchor[QStringLiteral("arrow")] = combined && !m_history.document().consumerOf(body->id);
    } catch (const geo::GeometryError&) {
        anchor[QStringLiteral("valid")] = false;
    }
    return anchor;
}

QVariantMap DocumentModel::edgeAnchor(const QString& bodyId, int number) const {
    QVariantMap anchor;
    anchor[QStringLiteral("valid")] = false;
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result || number < 1) {
        return anchor;
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end()) {
        return anchor;
    }
    try {
        const EdgeAnchor spot = edgeAnchorOf(m_kernel->signatures(made->second.solid),
                                             static_cast<std::uint32_t>(number));
        const bool known = std::hypot(spot.way.x, spot.way.y, spot.way.z) > 0.5;
        anchor[QStringLiteral("valid")] = known;
        anchor[QStringLiteral("x")] = spot.point.x;
        anchor[QStringLiteral("y")] = spot.point.y;
        anchor[QStringLiteral("z")] = spot.point.z;
        anchor[QStringLiteral("dx")] = spot.way.x;
        anchor[QStringLiteral("dy")] = spot.way.y;
        anchor[QStringLiteral("dz")] = spot.way.z;
    } catch (const geo::GeometryError&) {
    }
    return anchor;
}

QVariantList DocumentModel::edgesOf(const QString& bodyId, const QString& which, int number) const {
    QVariantList list;
    const core::Body* body = findBody(bodyId);
    if (body == nullptr || !m_result) {
        return list;
    }
    const auto made = m_result->bodies.find(body->id);
    if (made == m_result->bodies.end()) {
        return list;
    }
    try {
        std::vector<std::uint32_t> found;
        if (which == QLatin1String("chain")) {
            found = m_kernel->tangentChain(made->second.solid, static_cast<std::uint32_t>(number));
        } else {
            const geo::BodySignatures looks = m_kernel->signatures(made->second.solid);
            for (const geo::ElementSignature& edge : looks.edges) {
                if (edge.id == 0) {
                    continue;
                }
                const bool onFace =
                    which == QLatin1String("face") &&
                    std::find(edge.faces.begin(), edge.faces.end(),
                              static_cast<std::uint32_t>(number)) != edge.faces.end();
                const bool vertical = which == QLatin1String("vertical") &&
                                      edge.shape == geo::SignatureShape::line &&
                                      std::abs(edge.direction.z) > 0.999;
                if (onFace || vertical) {
                    found.push_back(edge.id);
                }
            }
        }
        std::sort(found.begin(), found.end());
        for (const std::uint32_t edge : found) {
            list.push_back(edge);
        }
    } catch (const geo::GeometryError&) {
    }
    return list;
}

QStringList DocumentModel::duplicateBodies(const QStringList& bodyIds) {
    return copyBodies(bodyIds) ? pasteBodies() : QStringList();
}

// The first place near the middle of the bed where a shape of about 30 mm does not stand on
// another body: the middle, then a ring of places around it.
std::pair<double, double> DocumentModel::freeSpot() const {
    constexpr double kStep = 30.0;
    struct Box {
        double minX, minY, maxX, maxY;
    };
    std::vector<Box> taken;
    if (m_scene) {
        for (const render::RenderBody& body : m_scene->bodies) {
            const geo::TriangleMesh& mesh = body.geometry();
            if (mesh.empty()) {
                continue;
            }
            Box box{1e30, 1e30, -1e30, -1e30};
            for (const geo::Point3f& p : mesh.positions) {
                box.minX = std::min(box.minX, static_cast<double>(p.x));
                box.minY = std::min(box.minY, static_cast<double>(p.y));
                box.maxX = std::max(box.maxX, static_cast<double>(p.x));
                box.maxY = std::max(box.maxY, static_cast<double>(p.y));
            }
            taken.push_back(box);
        }
    }
    const auto free = [&](double x, double y) {
        for (const Box& box : taken) {
            if (x + kStep / 2 > box.minX && x - kStep / 2 < box.maxX && y + kStep / 2 > box.minY &&
                y - kStep / 2 < box.maxY) {
                return false;
            }
        }
        return true;
    };
    for (int ring = 0; ring < 8; ++ring) {
        for (int dy = -ring; dy <= ring; ++dy) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dy)) != ring) {
                    continue;
                }
                const double x = dx * kStep;
                const double y = dy * kStep;
                if (std::abs(x) < bedX() / 2 - kStep / 2 && std::abs(y) < bedY() / 2 - kStep / 2 &&
                    free(x, y)) {
                    return {x, y};
                }
            }
        }
    }
    return {0.0, 0.0};
}

int DocumentModel::addShape(const QString& type, bool asHole) {
    const auto [x, y] = freeSpot();
    const int step = startPlacing(type, asHole, x, y, 0.0);
    if (step >= 0) {
        finishPlacing();
    }
    return step;
}

namespace {

QVariantMap describeStep(const core::CommandDescription& step) {
    QVariantMap map;
    map[QStringLiteral("key")] = toQString(step.key);
    for (const auto& [name, value] : step.values) {
        map[toQString(name)] = toQString(value);
    }
    return map;
}

} // namespace

QVariantMap DocumentModel::nextUndo() const {
    const auto step = m_history.nextUndo();
    return step ? describeStep(*step) : QVariantMap{};
}

QVariantMap DocumentModel::nextRedo() const {
    const auto step = m_history.nextRedo();
    return step ? describeStep(*step) : QVariantMap{};
}

QVariantList DocumentModel::history() const {
    QVariantList list;
    const auto steps = m_history.steps();
    for (std::size_t i = 0; i < steps.size(); ++i) {
        QVariantMap entry = describeStep(steps[i]);
        entry[QStringLiteral("done")] = i < m_history.position();
        list.push_back(entry);
    }
    return list;
}

} // namespace fission::ui
