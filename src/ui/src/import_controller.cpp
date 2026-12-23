// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/import_controller.h"

#include <QBuffer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QMetaObject>
#include <QPainter>

#include <algorithm>
#include <new>
#include <utility>

#include "fission/features/picture_relief.h"
#include "fission/geo/error.h"
#include "fission/geo/exchange.h"
#include "fission/geo/mesh_file.h"
#include "fission/io/dxf_import.h"
#include "fission/io/svg_import.h"
#include "fission/io/svg_logo.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

namespace {

enum class Kind { unknown, step, iges, stl, obj, threeMf, svg, dxf, image };

Kind kindOfName(const QString& path) {
    const QString ending = QFileInfo(path).suffix().toLower();
    if (ending == QLatin1String("step") || ending == QLatin1String("stp")) {
        return Kind::step;
    }
    if (ending == QLatin1String("iges") || ending == QLatin1String("igs")) {
        return Kind::iges;
    }
    if (ending == QLatin1String("stl")) {
        return Kind::stl;
    }
    if (ending == QLatin1String("obj")) {
        return Kind::obj;
    }
    if (ending == QLatin1String("3mf")) {
        return Kind::threeMf;
    }
    if (ending == QLatin1String("svg")) {
        return Kind::svg;
    }
    if (ending == QLatin1String("dxf")) {
        return Kind::dxf;
    }
    for (const char* picture : {"png", "jpg", "jpeg", "bmp", "gif", "tif", "tiff"}) {
        if (ending == QLatin1String(picture)) {
            return Kind::image;
        }
    }
    return Kind::unknown;
}

bool isMesh(Kind kind) {
    return kind == Kind::stl || kind == Kind::obj || kind == Kind::threeMf;
}

// What the interface calls the reason why a mesh cannot be used.
QString codeOf(io::MeshImportError::Code code) {
    switch (code) {
    case io::MeshImportError::Code::empty:
        return QStringLiteral("empty");
    case io::MeshImportError::Code::tooLarge:
        return QStringLiteral("meshTooLarge");
    case io::MeshImportError::Code::open:
        return QStringLiteral("meshOpen");
    case io::MeshImportError::Code::tangled:
        return QStringLiteral("meshTangled");
    case io::MeshImportError::Code::cancelled:
        return QStringLiteral("cancelled");
    case io::MeshImportError::Code::unreadable:
        break;
    }
    return QStringLiteral("unreadable");
}

// The ending can be wrong (a .step that holds IGES): look at the beginning too. A STEP file
// starts with "ISO-10303-21;", an IGES file has 80-character lines whose 73rd character is the
// section letter.
Kind kindOfContent(const QByteArray& bytes, Kind byName) {
    if (bytes.trimmed().startsWith("ISO-10303-21")) {
        return Kind::step;
    }
    const int firstLine = bytes.indexOf('\n');
    const QByteArray line = bytes.left(firstLine < 0 ? 80 : firstLine);
    if (line.size() >= 73 && line[72] == 'S') {
        return Kind::iges;
    }
    return byName;
}

QString localPath(const QUrl& url) {
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

} // namespace

ImportController::ImportController(DocumentModel* model,
                                   std::shared_ptr<const geo::GeometryKernel> kernel,
                                   QObject* parent,
                                   std::shared_ptr<const geo::MeshKernel> meshKernel)
    : QObject(parent), m_model(model), m_kernel(std::move(kernel)),
      m_meshKernel(std::move(meshKernel)) {
    m_pool.setMaxThreadCount(1);
}

ImportController::~ImportController() {
    m_cancel.request_stop();
    m_pool.waitForDone();
}

bool ImportController::canImport(const QUrl& url) const {
    const Kind kind = kindOfName(localPath(url));
    return kind != Kind::unknown && (!isMesh(kind) || m_meshKernel != nullptr);
}

bool ImportController::importFrom(const QUrl& url) {
    const QString path = localPath(url);
    const QString name = QFileInfo(path).fileName();
    if (m_importing) {
        return false;
    }
    const Kind byName = kindOfName(path);
    if (!canImport(url)) {
        emit finished(QStringLiteral("unsupported"), name, 0, {});
        return false;
    }
    if (byName == Kind::image) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            emit finished(QStringLiteral("cannotRead"), name, 0, {});
            return false;
        }
        const QByteArray content = file.readAll();
        QImage picture = QImage::fromData(content);
        if (picture.isNull() || picture.width() < 8 || picture.height() < 8) {
            emit finished(QStringLiteral("unreadable"), name, 0, {});
            return false;
        }
        // Grey values on a white ground (a transparent picture is drawn on white), not too big
        // for a live preview.
        QImage flat(picture.size(), QImage::Format_RGB32);
        flat.fill(Qt::white);
        {
            QPainter painter(&flat);
            painter.drawImage(0, 0, picture);
        }
        QImage grey = flat.convertToFormat(QImage::Format_Grayscale8);
        if (grey.width() > 800 || grey.height() > 800) {
            grey = grey.scaled(800, 800, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        m_gray = {};
        m_gray.width = grey.width();
        m_gray.height = grey.height();
        m_gray.pixels.resize(static_cast<std::size_t>(grey.width()) *
                             static_cast<std::size_t>(grey.height()));
        for (int y = 0; y < grey.height(); ++y) {
            std::copy_n(grey.constScanLine(y), grey.width(),
                        m_gray.pixels.begin() + static_cast<std::ptrdiff_t>(y) * grey.width());
        }
        m_grayEvened = {};
        m_svgName = name;
        m_svgBytes.assign(content.begin(), content.end());
        m_pictureUrl = QUrl::fromLocalFile(path);
        emit pictureUrlChanged();
        emit imageReady(name, m_gray.width, m_gray.height, io::otsuThreshold(m_gray),
                        io::needsBackgroundFix(m_gray));
        return true;
    }
    if (byName == Kind::svg || byName == Kind::dxf) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            emit finished(QStringLiteral("cannotRead"), name, 0, {});
            return false;
        }
        const QByteArray content = file.readAll();
        std::vector<std::uint8_t> bytes(content.begin(), content.end());
        m_drawingIsDxf = byName == Kind::dxf;
        io::SvgSketch probe;
        if (!(m_drawingIsDxf ? io::importDxf(bytes, 0.0, probe)
                             : io::importSvg(bytes, 0.0, probe))) {
            emit finished(QStringLiteral("unreadable"), name, 0, {});
            return false;
        }
        m_svgName = name;
        m_svgBytes = std::move(bytes);
        emit svgReady(name, probe.naturalWidthMm, probe.naturalHeightMm);
        return true;
    }
    if (isMesh(byName)) {
        importMesh(path, name,
                   byName == Kind::stl   ? io::MeshFormat::stl
                   : byName == Kind::obj ? io::MeshFormat::obj
                                         : io::MeshFormat::threeMf);
        return true;
    }
    m_importing = true;
    emit importingChanged();
    m_pool.start([this, path, name, byName, kernel = m_kernel] {
        const auto end = [this, name](const QString& code, int bodies, const QVariantMap& notes) {
            QMetaObject::invokeMethod(
                this,
                [this, code, name, bodies, notes] {
                    m_importing = false;
                    emit importingChanged();
                    emit finished(code, name, bodies, notes);
                },
                Qt::QueuedConnection);
        };
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            end(QStringLiteral("cannotRead"), 0, {});
            return;
        }
        const QByteArray content = file.readAll();
        if (file.error() != QFileDevice::NoError) {
            end(QStringLiteral("cannotRead"), 0, {});
            return;
        }
        const bool iges = kindOfContent(content, byName) == Kind::iges;
        std::vector<std::uint8_t> bytes(content.begin(), content.end());
        geo::ImportResult read;
        try {
            read = kernel->importFile(iges ? geo::ImportFormat::iges : geo::ImportFormat::step,
                                      bytes, {});
        } catch (const geo::GeometryError& error) {
            end(error.code() == geo::GeometryErrorCode::importEmpty ? QStringLiteral("empty")
                                                                    : QStringLiteral("unreadable"),
                0, {});
            return;
        }
        // Back on the interface thread: the document is changed there, and only there.
        QMetaObject::invokeMethod(
            this,
            [this, read = std::move(read), bytes = std::move(bytes), iges, path, name] {
                const QString base = QFileInfo(path).completeBaseName();
                std::vector<DocumentModel::ImportedBodyInfo> infos;
                int repaired = 0;
                int joined = 0;
                for (std::size_t i = 0; i < read.bodies.size(); ++i) {
                    const geo::ImportedBody& body = read.bodies[i];
                    DocumentModel::ImportedBodyInfo info;
                    info.name = !body.name.empty() ? body.name
                                : read.bodies.size() == 1
                                    ? base.toStdString()
                                    : base.toStdString() + " " + std::to_string(i + 1);
                    if (body.color) {
                        info.color =
                            core::Color{body.color->red, body.color->green, body.color->blue};
                    }
                    repaired += body.repaired ? 1 : 0;
                    joined += body.joined ? 1 : 0;
                    infos.push_back(std::move(info));
                }
                const QString asset = m_model->addImportedFile(name, bytes, iges, infos);
                m_importing = false;
                emit importingChanged();
                if (asset.isEmpty()) {
                    emit finished(QStringLiteral("unreadable"), name, 0, {});
                    return;
                }
                QVariantMap notes;
                notes[QStringLiteral("asset")] = asset;
                notes[QStringLiteral("repaired")] = repaired;
                notes[QStringLiteral("joined")] = joined;
                notes[QStringLiteral("skipped")] = read.skipped;
                notes[QStringLiteral("assembly")] = read.assembly;
                notes[QStringLiteral("unitAssumed")] = read.unitAssumed;
                emit finished(QString(), name, static_cast<int>(read.bodies.size()), notes);
            },
            Qt::QueuedConnection);
    });
    return true;
}

void ImportController::importMesh(const QString& path, const QString& name, io::MeshFormat format) {
    m_importing = true;
    m_readingMesh = name;
    m_cancel = core::CancelSource();
    emit importingChanged();
    m_pool.start([this, path, name, format, kernel = m_meshKernel, cancel = m_cancel.token()] {
        const auto end = [this, name](const QString& code, std::size_t count = 0) {
            QMetaObject::invokeMethod(
                this,
                [this, code, name, count] {
                    m_importing = false;
                    m_readingMesh.clear();
                    emit importingChanged();
                    emit finished(code, name, 0,
                                  {{QStringLiteral("count"), static_cast<qulonglong>(count)}});
                },
                Qt::QueuedConnection);
        };
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly)) {
            end(QStringLiteral("cannotRead"));
            return;
        }
        if (file.size() > static_cast<qint64>(io::kMaxMeshFileBytes)) {
            end(QStringLiteral("meshTooLarge"));
            return;
        }
        io::MeshFile read;
        std::vector<DocumentModel::ImportedMeshInfo> bodies;
        try {
            {
                std::vector<std::uint8_t> bytes(static_cast<std::size_t>(file.size()));
                const qint64 got = file.read(reinterpret_cast<char*>(bytes.data()),
                                             static_cast<qint64>(bytes.size()));
                if (got != static_cast<qint64>(bytes.size())) {
                    end(QStringLiteral("cannotRead"));
                    return;
                }
                read = io::importMeshFile(bytes, format, *kernel, cancel);
            }
            const std::string base = QFileInfo(path).completeBaseName().toStdString();
            for (std::size_t i = 0; i < read.parts.size(); ++i) {
                io::MeshPart& part = read.parts[i];
                const bool alone = read.parts.size() == 1;
                bodies.push_back({alone               ? base
                                  : part.name.empty() ? base + " " + std::to_string(i + 1)
                                                      : part.name,
                                  part.color, geo::encodeMeshFile(part.soup), part.box});
                part.soup = {};
            }
        } catch (const io::MeshImportError& error) {
            end(codeOf(error.code()), error.count());
            return;
        } catch (const std::bad_alloc&) {
            end(QStringLiteral("meshTooLarge"));
            return;
        }
        // Back on the interface thread: the document is changed there, and only there.
        QMetaObject::invokeMethod(
            this,
            [this, name, box = read.box, unitKnown = read.unitKnown, cancel, repairs = read.repairs,
             skipped = read.skipped, leftOut = read.leftOut, colorsReduced = read.colorsReduced,
             bodies = std::move(bodies)]() mutable {
                m_importing = false;
                m_readingMesh.clear();
                emit importingChanged();
                if (cancel.stop_requested()) {
                    emit finished(QStringLiteral("cancelled"), name, 0, {});
                    return;
                }
                const int count = static_cast<int>(bodies.size());
                const QStringList assets = m_model->addImportedMeshes(name, std::move(bodies));
                if (assets.isEmpty()) {
                    emit finished(QStringLiteral("unreadable"), name, 0, {});
                    return;
                }
                const double size[3] = {box.max.x - box.min.x, box.max.y - box.min.y,
                                        box.max.z - box.min.z};
                const double largest = std::max({size[0], size[1], size[2]});
                QVariantMap notes;
                notes[QStringLiteral("mesh")] = true;
                notes[QStringLiteral("assets")] = assets;
                notes[QStringLiteral("sizeX")] = size[0];
                notes[QStringLiteral("sizeY")] = size[1];
                notes[QStringLiteral("sizeZ")] = size[2];
                const auto count64 = [](std::size_t value) {
                    return static_cast<qulonglong>(value);
                };
                notes[QStringLiteral("closedGaps")] = count64(repairs.closedGaps);
                notes[QStringLiteral("turned")] = count64(repairs.turned);
                notes[QStringLiteral("removed")] = count64(repairs.removed);
                notes[QStringLiteral("joinedPoints")] = count64(repairs.joinedPoints);
                notes[QStringLiteral("merged")] = count64(repairs.merged);
                notes[QStringLiteral("skipped")] = count64(skipped);
                notes[QStringLiteral("leftOut")] = count64(leftOut);
                notes[QStringLiteral("colorsReduced")] = colorsReduced;
                notes[QStringLiteral("suspect")] = unitKnown          ? QString()
                                                   : largest < 1.0    ? QStringLiteral("tiny")
                                                   : largest > 2000.0 ? QStringLiteral("huge")
                                                                      : QString();
                emit finished(QString(), name, count, notes);
            },
            Qt::QueuedConnection);
    });
}

void ImportController::cancelMesh() {
    m_cancel.request_stop();
}

bool ImportController::setMeshUnit(const QStringList& assets, const QString& unit) {
    return m_model->setMeshUnit(assets, unit);
}

bool ImportController::importSvg(double widthMm) {
    if (m_svgBytes.empty()) {
        return false;
    }
    io::SvgSketch drawing;
    if (!(m_drawingIsDxf ? io::importDxf(m_svgBytes, widthMm, drawing)
                         : io::importSvg(m_svgBytes, widthMm, drawing))) {
        emit finished(QStringLiteral("unreadable"), m_svgName, 0, {});
        return false;
    }
    const QString name = m_svgName;
    const QString asset =
        m_model->addImportedSketch(name, std::move(m_svgBytes), std::move(drawing.sketch));
    m_svgBytes.clear();
    m_svgName.clear();
    if (asset.isEmpty()) {
        emit finished(QStringLiteral("unreadable"), name, 0, {});
        return false;
    }
    QVariantMap notes;
    notes[QStringLiteral("asset")] = asset;
    notes[QStringLiteral("skipped")] = drawing.skippedPaths;
    notes[QStringLiteral("sketch")] = true;
    notes[QStringLiteral("width")] = drawing.widthMm;
    notes[QStringLiteral("height")] = drawing.heightMm;
    emit finished(QString(), name, 0, notes);
    return true;
}

namespace {

io::TraceOptions optionsOf(int threshold, bool lightInk) {
    io::TraceOptions options;
    options.threshold = threshold;
    options.lightInk = lightInk;
    return options;
}

} // namespace

QVariantMap ImportController::traceOutline(int threshold, bool lightInk, bool evenOut) {
    QVariantMap answer;
    answer[QStringLiteral("ok")] = false;
    if (m_gray.pixels.empty()) {
        return answer;
    }
    if (evenOut && m_grayEvened.pixels.empty()) {
        m_grayEvened = io::evenedOut(m_gray);
    }
    io::TraceResult traced;
    if (!io::traceImage(evenOut ? m_grayEvened : m_gray, optionsOf(threshold, lightInk), 0.0,
                        traced)) {
        return answer;
    }
    QVariantList lines;
    for (const auto& outline : traced.outlines) {
        QVariantList flat;
        for (const core::SketchPoint& p : outline) {
            flat << p.u << p.v;
        }
        lines << QVariant(flat);
    }
    answer[QStringLiteral("ok")] = true;
    answer[QStringLiteral("imageWidth")] = m_gray.width;
    answer[QStringLiteral("imageHeight")] = m_gray.height;
    answer[QStringLiteral("threshold")] = traced.threshold;
    answer[QStringLiteral("count")] = static_cast<int>(traced.sketch.elements.size());
    answer[QStringLiteral("polylines")] = lines;
    return answer;
}

bool ImportController::traceFor(double widthMm, int threshold, bool lightInk, bool evenOut,
                                io::TraceResult& traced) {
    if (m_gray.pixels.empty()) {
        return false;
    }
    if (evenOut && m_grayEvened.pixels.empty()) {
        m_grayEvened = io::evenedOut(m_gray);
    }
    if (!io::traceImage(evenOut ? m_grayEvened : m_gray, optionsOf(threshold, lightInk), widthMm,
                        traced)) {
        emit finished(QStringLiteral("nothingTraced"), m_svgName, 0, {});
        return false;
    }
    return true;
}

bool ImportController::importCutter(double widthMm, int threshold, bool lightInk, bool evenOut) {
    io::TraceResult traced;
    if (!traceFor(widthMm, threshold, lightInk, evenOut, traced)) {
        return false;
    }
    const QString name = m_svgName;
    const DocumentModel::ImportedCutters made =
        m_model->addImportedCutters(name, std::move(m_svgBytes), std::move(traced.sketch));
    cancelSvg();
    if (made.asset.isEmpty()) {
        emit finished(QStringLiteral("nothingTraced"), name, 0, {});
        return false;
    }
    QVariantMap notes;
    notes[QStringLiteral("asset")] = made.asset;
    notes[QStringLiteral("skipped")] = 0;
    notes[QStringLiteral("cutters")] = static_cast<int>(made.made.size());
    notes[QStringLiteral("left")] = made.left;
    notes[QStringLiteral("body")] = made.made.front();
    emit finished(QString(), name, static_cast<int>(made.made.size()), notes);
    return true;
}

bool ImportController::importImage(double widthMm, int threshold, bool lightInk, bool evenOut) {
    io::TraceResult traced;
    if (!traceFor(widthMm, threshold, lightInk, evenOut, traced)) {
        return false;
    }
    const QString name = m_svgName;
    const QString asset =
        m_model->addImportedSketch(name, std::move(m_svgBytes), std::move(traced.sketch));
    cancelSvg();
    if (asset.isEmpty()) {
        emit finished(QStringLiteral("unreadable"), name, 0, {});
        return false;
    }
    QVariantMap notes;
    notes[QStringLiteral("asset")] = asset;
    notes[QStringLiteral("skipped")] = 0;
    notes[QStringLiteral("sketch")] = true;
    notes[QStringLiteral("width")] = traced.widthMm;
    notes[QStringLiteral("height")] = traced.heightMm;
    emit finished(QString(), name, 0, notes);
    return true;
}

namespace {

// More pixels than this along a side are finer than any relief can show; they only make the
// project big and every change slow.
constexpr int kReliefPixels = 2400;

// The picture as the project keeps it for a relief: the file itself when the relief step can read
// it as it is, else a PNG (another file type, a photo that is stored lying on its side, a very big
// picture). Empty when it cannot be read.
std::vector<std::uint8_t> pictureForRelief(const std::vector<std::uint8_t>& file, bool& rewritten) {
    rewritten = false;
    QByteArray content(reinterpret_cast<const char*>(file.data()),
                       static_cast<qsizetype>(file.size()));
    QBuffer source(&content);
    source.open(QIODevice::ReadOnly);
    QImageReader reader(&source);
    reader.setAutoTransform(true);
    const bool upright = reader.transformation() == QImageIOHandler::TransformationNone;
    const auto size = features::pictureSize(file);
    if (upright && size && size->width <= kReliefPixels && size->height <= kReliefPixels &&
        features::readPicture(file)) {
        return file;
    }
    QImage picture = reader.read();
    if (picture.isNull()) {
        return {};
    }
    if (picture.width() > kReliefPixels || picture.height() > kReliefPixels) {
        picture = picture.scaled(kReliefPixels, kReliefPixels, Qt::KeepAspectRatio,
                                 Qt::SmoothTransformation);
    }
    QByteArray png;
    QBuffer target(&png);
    target.open(QIODevice::WriteOnly);
    if (!picture.save(&target, "PNG")) {
        return {};
    }
    rewritten = true;
    return {png.begin(), png.end()};
}

} // namespace

bool ImportController::importRelief(const QString& use, const QString& shape, double size) {
    return makeRelief(
        [this, use, shape, size](const QString& file, std::vector<std::uint8_t> picture) {
            return m_model->addPictureRelief(file, std::move(picture), use, shape, size);
        });
}

bool ImportController::importFaceRelief(const QString& bodyId, int face, const QString& side,
                                        double width) {
    // Named now: the number of a face may be another one when the picture is ready.
    const auto where = m_model->reliefFace(bodyId, face);
    return where && makeRelief([this, where = *where, side,
                                width](const QString& file, std::vector<std::uint8_t> picture) {
               return m_model->addFaceRelief(file, std::move(picture), where, side, width);
           });
}

std::optional<ImportController::ReadLogo> ImportController::takeLogo() {
    if (m_importing || m_svgBytes.empty()) {
        return std::nullopt;
    }
    ReadLogo read{m_svgName, std::move(m_svgBytes), 1.0};
    cancelSvg();
    io::SvgLogo logo;
    switch (m_drawingIsDxf ? io::SvgLogoError::unreadable : io::readSvgLogo(read.file, logo)) {
    case io::SvgLogoError::none:
        read.ratio = logo.ratio;
        return read;
    case io::SvgLogoError::unreadable:
        emit finished(QStringLiteral("unreadable"), read.name, 0, {});
        break;
    case io::SvgLogoError::nothingFilled:
        emit finished(QStringLiteral("logoEmpty"), read.name, 0, {});
        break;
    case io::SvgLogoError::tooDetailed:
        emit finished(QStringLiteral("logoDetailed"), read.name, 0, {});
        break;
    }
    return std::nullopt;
}

bool ImportController::importLogo(const QString& bodyId, int face, const QVariantList& clicked) {
    std::optional<ReadLogo> read = takeLogo();
    if (!read) {
        return false;
    }
    const bool exact = m_model->textStaysExact(bodyId, face);
    const QString body =
        m_model->embossLogo(read->name, std::move(read->file), read->ratio, bodyId, face, clicked);
    if (body.isEmpty()) {
        emit finished(QStringLiteral("logoNoRoom"), read->name, 0, {});
        return false;
    }
    emit finished({}, read->name, 0,
                  {{QStringLiteral("logo"), true},
                   {QStringLiteral("body"), body},
                   {QStringLiteral("freeForm"), !exact}});
    return true;
}

bool ImportController::replaceLogo(const QString& stepId) {
    std::optional<ReadLogo> read = takeLogo();
    if (!read) {
        return false;
    }
    m_model->replaceLogo(stepId, read->name, std::move(read->file)); // false: the same drawing
    emit finished({}, read->name, 0, {{QStringLiteral("logoReplaced"), true}});
    return true;
}

bool ImportController::makeRelief(
    std::function<QString(const QString&, std::vector<std::uint8_t>)> add) {
    if (m_importing || m_gray.pixels.empty() || m_svgBytes.empty()) {
        return false;
    }
    const QString name = m_svgName;
    std::vector<std::uint8_t> file = std::move(m_svgBytes);
    cancelSvg();
    m_importing = true;
    emit importingChanged();
    m_pool.start([this, name, add = std::move(add), file = std::move(file)] {
        bool rewritten = false;
        std::vector<std::uint8_t> picture = pictureForRelief(file, rewritten);
        const QString kept =
            rewritten ? QFileInfo(name).completeBaseName() + QStringLiteral(".png") : name;
        QMetaObject::invokeMethod(
            this,
            [this, name, kept, add, picture = std::move(picture)]() mutable {
                const QString body = picture.empty() ? QString() : add(kept, std::move(picture));
                m_importing = false;
                emit importingChanged();
                if (body.isEmpty()) {
                    emit finished(QStringLiteral("unreadable"), name, 0, {});
                    return;
                }
                emit finished(QString(), name, 1,
                              {{QStringLiteral("relief"), true}, {QStringLiteral("body"), body}});
            },
            Qt::QueuedConnection);
    });
    return true;
}

void ImportController::cancelSvg() {
    m_gray = {};
    m_grayEvened = {};
    m_svgBytes.clear();
    m_svgName.clear();
}

bool ImportController::setInches(const QString& asset) {
    return m_model->setImportUnitFactor(asset, 25.4);
}

} // namespace fission::ui
