// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/own_parts_controller.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDebug>
#include <QFile>
#include <QMetaObject>
#include <QSaveFile>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <utility>

#include "fission/core/id.h"
#include "fission/core/version.h"
#include "fission/geo/error.h"
#include "fission/io/part_file.h"
#include "fission/ui/shape_previews.h"

namespace fission::ui {

namespace {

const QSize kPictureSize(186, 156); ///< Twice the size on the tiles, like the shipped ones.

QString codeOf(core::PartProblem problem) {
    switch (problem) {
    case core::PartProblem::none:
        return {};
    case core::PartProblem::notABody:
        return QStringLiteral("partNoBody");
    case core::PartProblem::broken:
        return QStringLiteral("partBroken");
    case core::PartProblem::helperPlane:
        return QStringLiteral("partHelperPlane");
    case core::PartProblem::onOtherBody:
        return QStringLiteral("partOnOtherBody");
    case core::PartProblem::sketchOnOther:
        return QStringLiteral("partSketchOnOther");
    case core::PartProblem::severalBodies:
        return QStringLiteral("partSeveralBodies");
    case core::PartProblem::sideNotFlat:
        return QStringLiteral("partSideGone");
    case core::PartProblem::notTheSame:
        return QStringLiteral("partNotTheSame");
    case core::PartProblem::cancelled:
        return QStringLiteral("cancelled");
    }
    return {};
}

std::filesystem::path pathOf(const QString& path) {
    return std::filesystem::path(path.toStdString());
}

QString kindOf(core::QuantityKind kind) {
    switch (kind) {
    case core::QuantityKind::length:
        return QStringLiteral("length");
    case core::QuantityKind::angle:
        return QStringLiteral("angle");
    case core::QuantityKind::plain:
        break;
    }
    return QStringLiteral("plain");
}

QString idOf(const core::PartSize& size) {
    return size.measure.empty() ? QString::fromStdString(size.step.value + "/" + size.value)
                                : QStringLiteral("measure/") + QString::fromStdString(size.measure);
}

/// A word that can be used as the name of a measure: "Corner radius" becomes "Corner_radius".
QString asMeasureName(const QString& text) {
    QString name;
    for (const QChar c : text.trimmed()) {
        name += c.isLetterOrNumber() || c == QLatin1Char('_') ? c : QLatin1Char('_');
    }
    return core::isValidMeasureName(name.toStdString()) ? name : QStringLiteral("_") + name;
}

QString nameIn(const core::Part& part, const QString& language) {
    return QString::fromStdString(core::textIn(part.info.name, language.toStdString()));
}

/// Whether two parts are the same, whatever they are called by the program.
bool sameContent(const core::Part& a, const core::Part& b) {
    core::PartInfo other = b.info;
    other.key = a.info.key;
    return a.info == other && a.document.sameContentAs(b.document);
}

/// The picture for the tile, as a PNG file; empty when there is none.
std::vector<std::uint8_t> pictureOf(const core::PartTools& tools, const core::BodyResult& body,
                                    const core::Color& color, bool hole) {
    try {
        const geo::TriangleMesh mesh = body.isFree()
                                           ? tools.meshes->tessellate(body.mesh)
                                           : tools.kernel.tessellate(body.solid, {0.05, 0.26});
        const QImage picture =
            drawShapePicture(mesh, QColor(color.red, color.green, color.blue), hole, kPictureSize);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        if (picture.save(&buffer, "PNG")) {
            return {png.begin(), png.end()};
        }
    } catch (const geo::GeometryError& error) {
        qWarning() << "no picture of the building block:" << error.what();
    }
    return {};
}

} // namespace

struct OwnPartsController::Done {
    core::PartMaking making;
};

OwnPartsController::OwnPartsController(DocumentModel* model, PartController* library,
                                       services::PartStore store, QObject* parent)
    : QObject(parent), m_model(model), m_library(library), m_store(std::move(store)) {
    m_pool.setMaxThreadCount(1);
    connect(m_model, &DocumentModel::elementsChanged, this, [this] { refresh(); });
    connect(m_model, &DocumentModel::calculatingChanged, this, [this] { refresh(); });
    connect(m_model, &DocumentModel::documentReplaced, this, [this] {
        cancel();
        close();
    });
    reload();
}

OwnPartsController::~OwnPartsController() {
    m_cancel.request_stop();
    m_pool.waitForDone();
}

void OwnPartsController::waitIdle() {
    m_pool.waitForDone();
    QCoreApplication::sendPostedEvents(this);
    QCoreApplication::sendPostedEvents(QCoreApplication::instance());
}

void OwnPartsController::reload() {
    m_parts.clear();
    for (const QString& path : m_store.files()) {
        auto opened = io::openPart(pathOf(path));
        // The name of the file is the key: a file someone put there under another name is left out.
        if (opened.part && m_store.pathOf(QString::fromStdString(opened.part->info.key)) == path) {
            m_parts.push_back(std::move(*opened.part));
        } else {
            qWarning() << "a building block of one's own cannot be read:" << path;
        }
    }
    std::ranges::stable_sort(m_parts, [this](const core::Part& a, const core::Part& b) {
        return nameIn(a, m_language).localeAwareCompare(nameIn(b, m_language)) < 0;
    });
    if (m_library != nullptr) {
        m_library->setOwn(m_parts);
    }
}

const core::Part* OwnPartsController::own(const QString& key) const {
    const auto found = std::ranges::find_if(m_parts, [&](const core::Part& part) {
        return QString::fromStdString(part.info.key) == key;
    });
    return found == m_parts.end() ? nullptr : &*found;
}

// --- the card -----------------------------------------------------------------------------------

bool OwnPartsController::begin(const QString& body) {
    if (m_busy || m_model->document().findBody(core::BodyId{body.toStdString()}) == nullptr) {
        return false;
    }
    m_body = body;
    m_side.clear();
    m_outlook = {};
    m_draft = {{QStringLiteral("body"), QString()},      {QStringLiteral("waiting"), true},
               {QStringLiteral("problem"), QString()},   {QStringLiteral("step"), -1},
               {QStringLiteral("stepNumber"), 0},        {QStringLiteral("hole"), false},
               {QStringLiteral("freeForm"), false},      {QStringLiteral("underside"), true},
               {QStringLiteral("sizes"), QVariantList()}};
    refresh();
    return true;
}

QString OwnPartsController::bodyOfGroup(const QString& id) const {
    const core::Document& document = m_model->document();
    const core::StepGroup* group = document.findGroup(core::GroupId{id.toStdString()});
    if (group == nullptr) {
        return {};
    }
    // The last step in the recipe that makes a body; a hole that cuts already counts as one.
    for (auto step = document.features().rbegin(); step != document.features().rend(); ++step) {
        if (!step->outputs.empty() &&
            std::ranges::find(group->steps, step->id) != group->steps.end()) {
            return QString::fromStdString(step->outputs.front().value);
        }
    }
    return {};
}

void OwnPartsController::close() {
    if (isOpen()) {
        m_body.clear();
        m_draft.clear();
        emit draftChanged();
    }
}

void OwnPartsController::refresh() {
    if (!isOpen()) {
        return;
    }
    const core::BodyId body{m_body.toStdString()};
    const core::Document& document = m_model->document();
    if (document.findBody(body) == nullptr) {
        close(); // it was deleted, or an undo took it back
        return;
    }
    const auto result = m_model->result();
    if (m_model->calculating() || !m_model->resultIsCurrent() || !result) {
        m_draft[QStringLiteral("waiting")] = true;
        emit draftChanged();
        return;
    }
    const bool first = m_draft.value(QStringLiteral("body")).toString() != m_body;
    const bool under = first || m_side == m_outlook.underside;
    m_outlook = core::partOutlook(document, m_model->featureTypes(), m_model->sketchKernel(),
                                  *result, body);
    if (under) {
        m_side = m_outlook.underside;
    }
    QVariantList sizes;
    int measures = 0;
    for (const core::PartSize& size : m_outlook.sizes) {
        measures += size.measure.empty() ? 0 : 1;
    }
    for (const core::PartSize& size : m_outlook.sizes) {
        const core::Feature* step = document.findFeature(size.step);
        const int index = static_cast<int>(sizes.size());
        sizes.push_back(QVariantMap{
            {QStringLiteral("id"), idOf(size)},
            {QStringLiteral("measure"), QString::fromStdString(size.measure)},
            {QStringLiteral("value"), QString::fromStdString(size.value)},
            {QStringLiteral("type"), step ? QString::fromStdString(step->type) : QString()},
            {QStringLiteral("stepNumber"), step ? step->number : 0},
            {QStringLiteral("kind"), kindOf(size.kind)},
            {QStringLiteral("now"), size.now},
            {QStringLiteral("min"), size.range.min},
            {QStringLiteral("max"), size.range.max},
            // The person's own measures were named for this; without any, the first few sizes.
            {QStringLiteral("chosen"), measures > 0 ? index < std::min(measures, kMostReleased)
                                                    : index < kMostReleased / 2}});
    }
    const auto stepAt = document.indexOf(m_outlook.step);
    m_draft = {{QStringLiteral("body"), m_body},
               {QStringLiteral("waiting"), false},
               {QStringLiteral("problem"), codeOf(m_outlook.problem)},
               {QStringLiteral("step"), stepAt ? static_cast<int>(*stepAt) : -1},
               {QStringLiteral("stepNumber"), stepAt ? document.features()[*stepAt].number : 0},
               {QStringLiteral("hole"), m_outlook.hole},
               {QStringLiteral("freeForm"), m_outlook.free},
               {QStringLiteral("underside"), m_side == m_outlook.underside},
               {QStringLiteral("side"), sideNumber()},
               {QStringLiteral("sizes"), sizes}};
    emit draftChanged();
}

bool OwnPartsController::chooseSide(const QString& body, int number) {
    const auto result = m_model->result();
    if (body != m_body || !result || number < 1) {
        return false;
    }
    const auto found = result->bodies.find(core::BodyId{body.toStdString()});
    if (found == result->bodies.end()) {
        return false;
    }
    const auto side =
        core::flatSide(m_model->sketchKernel(), found->second, static_cast<std::uint32_t>(number));
    if (!side) {
        return false;
    }
    m_side = *side;
    m_draft[QStringLiteral("underside")] = m_side == m_outlook.underside;
    m_draft[QStringLiteral("side")] = sideNumber();
    emit draftChanged();
    return true;
}

int OwnPartsController::sideNumber() const {
    const auto result = m_model->result();
    if (m_side.empty() || !result) {
        return 0;
    }
    const auto body = result->bodies.find(core::BodyId{m_body.toStdString()});
    if (body == result->bodies.end()) {
        return 0;
    }
    const auto face = std::ranges::find(body->second.faces, m_side, &core::BodyFace::name);
    return face == body->second.faces.end() ? 0 : static_cast<int>(face->faceId);
}

void OwnPartsController::useUnderside() {
    m_side = m_outlook.underside;
    m_draft[QStringLiteral("underside")] = true;
    m_draft[QStringLiteral("side")] = sideNumber();
    emit draftChanged();
}

bool OwnPartsController::save(const QString& name, const QString& author, const QString& use,
                              const QVariantMap& released) {
    if (!isOpen() || m_busy || name.trimmed().isEmpty() || released.size() > kMostReleased ||
        m_draft.value(QStringLiteral("waiting")).toBool() ||
        m_outlook.problem != core::PartProblem::none) {
        return false;
    }
    core::PartWish wish;
    wish.body = core::BodyId{m_body.toStdString()};
    wish.side = m_side;
    wish.language = m_language.toStdString();
    wish.info.key = core::IdSource().nextUuid();
    wish.info.name = {{wish.language, freeName(name.trimmed()).toStdString()}};
    wish.info.author = author.trimmed().toStdString();
    wish.info.use = use == QLatin1String("subtract")   ? core::PartUse::subtract
                    : use == QLatin1String("separate") ? core::PartUse::separate
                                                       : core::PartUse::merge;
    QStringList taken;
    for (const core::PartSize& size : m_outlook.sizes) {
        const auto wanted = released.find(idOf(size));
        if (wanted == released.end()) {
            continue;
        }
        const QString base = size.measure.empty() ? asMeasureName(wanted->toString())
                                                  : QString::fromStdString(size.measure);
        QString called = base;
        for (int n = 2; taken.contains(called, Qt::CaseInsensitive); ++n) {
            called = base + QString::number(n);
        }
        taken << called;
        wish.release.push_back({size, called.toStdString()});
    }
    const core::Body* body = m_model->document().findBody(wish.body);
    const core::Color color = body->color;
    m_cancel = core::CancelSource();
    m_busy = true;
    emit busyChanged();
    // A copy of the document: the person can go on working meanwhile. Types, kernels and solver
    // belong to the model, which lives longer than this controller.
    m_pool.start([self = QPointer<OwnPartsController>(this), run = ++m_run,
                  document = m_model->document(), wish = std::move(wish), color,
                  token = m_cancel.token(),
                  tools = core::PartTools{m_model->featureTypes(), m_model->sketchKernel(),
                                          m_model->sketchSolver(), m_model->meshKernel()}] {
        auto done = std::make_shared<Done>();
        try {
            done->making = core::makePart(document, tools, wish, token);
            if (done->making.part && done->making.body) {
                done->making.part->previewPng = pictureOf(tools, *done->making.body, color,
                                                          wish.info.use == core::PartUse::subtract);
            }
        } catch (const std::exception& error) {
            qWarning() << "the building block could not be made:" << error.what();
            done->making = {};
            done->making.problem = core::PartProblem::notTheSame;
        }
        QMetaObject::invokeMethod(
            QCoreApplication::instance(),
            [self, run, done] {
                if (self) {
                    self->ended(run, std::move(*done));
                }
            },
            Qt::QueuedConnection);
    });
    return true;
}

void OwnPartsController::cancel() {
    if (m_busy) {
        m_cancel.request_stop();
        ++m_run; // whatever still comes is not wanted any more
        m_busy = false;
        emit busyChanged();
        emit finished(QStringLiteral("cancelled"), {}, 0, {}, {});
    }
}

void OwnPartsController::ended(std::uint64_t run, Done done) {
    if (run != m_run || !m_busy) {
        return;
    }
    m_busy = false;
    emit busyChanged();
    core::PartMaking& making = done.making;
    const auto words = [](const std::vector<std::string>& names) {
        QStringList list;
        for (const std::string& name : names) {
            list << QString::fromStdString(name);
        }
        return list;
    };
    QString code = codeOf(making.problem);
    QString key;
    if (making.part) {
        if (!io::partFits(*making.part)) {
            code = QStringLiteral("partTooLarge");
        } else if (key = keep(std::move(*making.part)); key.isEmpty()) {
            code = QStringLiteral("partNotKept");
        }
    }
    const core::Feature* step = m_model->document().findFeature(making.step);
    if (code.isEmpty()) {
        close();
    }
    emit finished(code, key, step != nullptr ? step->number : 0, words(making.narrowed),
                  words(making.dropped));
}

// --- keeping them -------------------------------------------------------------------------------

QString OwnPartsController::freeName(const QString& wanted) const {
    const auto used = [&](const QString& name) {
        return std::ranges::any_of(m_parts, [&](const core::Part& part) {
            return nameIn(part, m_language).compare(name, Qt::CaseInsensitive) == 0;
        });
    };
    QString name = wanted;
    for (int n = 2; used(name); ++n) {
        name = wanted + QLatin1Char(' ') + QString::number(n);
    }
    return name;
}

QString OwnPartsController::keep(core::Part part) {
    const QString key = QString::fromStdString(part.info.key);
    const bool saved = m_store.add(key, [&](const QString& path) {
        return io::savePart(part, pathOf(path), std::string(core::versionString())).ok;
    });
    if (!saved) {
        return {};
    }
    reload();
    return own(key) != nullptr ? key : QString();
}

bool OwnPartsController::rename(const QString& key, const QString& name) {
    const core::Part* known = own(key);
    const QString wanted = name.trimmed();
    if (known == nullptr || wanted.isEmpty() || wanted == nameIn(*known, m_language)) {
        return false;
    }
    core::Part part = *known;
    // The same in every language: the person said what it is called.
    part.info.name = {{m_language.toStdString(), wanted.toStdString()}};
    if (!io::partFits(part) || !m_store.replace(key, [&](const QString& path) {
            return io::savePart(part, pathOf(path), std::string(core::versionString())).ok;
        })) {
        emit problem(QStringLiteral("partNotKept"), {});
        return false;
    }
    reload();
    return true;
}

bool OwnPartsController::remove(const QString& key) {
    const core::Part* known = own(key);
    if (known == nullptr) {
        return false;
    }
    const QString name = nameIn(*known, m_language);
    auto content = m_store.remove(key);
    if (!content) {
        emit problem(QStringLiteral("partNotRemoved"), {});
        return false;
    }
    m_removed = {key, std::move(*content)};
    m_removedName = name;
    reload();
    emit removedChanged();
    return true;
}

bool OwnPartsController::undoRemove() {
    if (!m_removed) {
        return false;
    }
    if (!m_store.restore(m_removed->first, m_removed->second)) {
        emit problem(QStringLiteral("partNotKept"), {});
        return false;
    }
    m_removed.reset();
    m_removedName.clear();
    reload();
    emit removedChanged();
    return true;
}

bool OwnPartsController::saveAs(const QString& key, const QUrl& file) {
    const core::Part* known = own(key);
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    if (known == nullptr) {
        return false;
    }
    if (!io::savePart(*known, pathOf(path), std::string(core::versionString())).ok) {
        emit problem(QStringLiteral("partNotSaved"), path);
        return false;
    }
    return true;
}

QString OwnPartsController::openFile(const QUrl& file) {
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    auto opened = io::openPart(pathOf(path));
    if (!opened.part) {
        const io::FileProblemCode code =
            opened.problem ? opened.problem->code : io::FileProblemCode::notAPart;
        emit problem(code == io::FileProblemCode::cannotRead    ? QStringLiteral("cannotRead")
                     : code == io::FileProblemCode::newerFormat ? QStringLiteral("newerPart")
                     : code == io::FileProblemCode::tooLarge    ? QStringLiteral("partTooLarge")
                     : code == io::FileProblemCode::damaged     ? QStringLiteral("partDamaged")
                                                                : QStringLiteral("notAPart"),
                     path);
        return {};
    }
    core::Part part = std::move(*opened.part);
    for (const core::Part& known : m_parts) {
        if (sameContent(known, part)) {
            const QString here = QString::fromStdString(known.info.key); // it is here already
            emit taken(here);
            return here;
        }
    }
    const QString key = QString::fromStdString(part.info.key);
    if (const core::Part* shipped = m_library->part(key);
        shipped != nullptr && sameContent(*shipped, part)) {
        emit taken(key); // one of those every library has
        return key;
    }
    // Its key names the file: one that is taken, or no safe name, is replaced by a new one.
    if (!services::PartStore::validKey(part.info.key) || m_store.has(key) ||
        m_library->part(key) != nullptr) {
        part.info.key = core::IdSource().nextUuid();
    }
    const QString name = nameIn(part, m_language);
    if (const QString free = freeName(name); free != name) {
        part.info.name = {{m_language.toStdString(), free.toStdString()}};
    }
    const QString kept = keep(std::move(part));
    if (kept.isEmpty()) {
        emit problem(QStringLiteral("partNotKept"), path);
    } else {
        emit taken(kept);
    }
    return kept;
}

} // namespace fission::ui
