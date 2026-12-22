// SPDX-FileCopyrightText: Fission359 contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "fission/ui/import_controller.h"

#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QPainter>

#include <utility>

#include "fission/geo/error.h"
#include "fission/geo/exchange.h"
#include "fission/io/dxf_import.h"
#include "fission/io/svg_import.h"
#include "fission/ui/document_model.h"

namespace fission::ui {

namespace {

enum class Kind { unknown, step, iges, svg, dxf, image };

Kind kindOfName(const QString& path) {
    const QString ending = QFileInfo(path).suffix().toLower();
    if (ending == QLatin1String("step") || ending == QLatin1String("stp")) {
        return Kind::step;
    }
    if (ending == QLatin1String("iges") || ending == QLatin1String("igs")) {
        return Kind::iges;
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
                                   QObject* parent)
    : QObject(parent), m_model(model), m_kernel(std::move(kernel)) {
    m_pool.setMaxThreadCount(1);
}

ImportController::~ImportController() {
    m_pool.waitForDone();
}

bool ImportController::canImport(const QUrl& url) const {
    return kindOfName(localPath(url)) != Kind::unknown;
}

bool ImportController::importFrom(const QUrl& url) {
    const QString path = localPath(url);
    const QString name = QFileInfo(path).fileName();
    if (m_importing) {
        return false;
    }
    const Kind byName = kindOfName(path);
    if (byName == Kind::unknown) {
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

bool ImportController::importImage(double widthMm, int threshold, bool lightInk, bool evenOut) {
    if (m_gray.pixels.empty()) {
        return false;
    }
    if (evenOut && m_grayEvened.pixels.empty()) {
        m_grayEvened = io::evenedOut(m_gray);
    }
    io::TraceResult traced;
    const QString name = m_svgName;
    if (!io::traceImage(evenOut ? m_grayEvened : m_gray, optionsOf(threshold, lightInk), widthMm,
                        traced)) {
        emit finished(QStringLiteral("nothingTraced"), name, 0, {});
        return false;
    }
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
