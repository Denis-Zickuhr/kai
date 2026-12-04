#include "engine/screenshot/image-export-job.h"

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QPainter>
#include <QSaveFile>
#include <QThread>

#include <memory>

#include "core/screenshot-filename.h"

namespace kai::engine {

namespace {

QByteArray encode(const QImage &image, const QString &format, int quality)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (format == QLatin1String("jpg")) {
        // JPG não tem transparência: os buracos ficam pretos.
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::black);
        QPainter painter(&opaque);
        painter.drawImage(0, 0, image);
        painter.end();
        opaque.save(&buffer, "JPG", quality);
    } else {
        image.save(&buffer, "PNG");
    }
    return bytes;
}

} // namespace

ImageExportResult exportImage(const ImageExportRequest &request)
{
    ImageExportResult result;
    const core::VirtualDesktopLayout layout = request.capture.layout();
    const QRect selection =
        request.selection.isEmpty() ? layout.canvas() : request.selection.intersected(layout.canvas());
    if (selection.isEmpty()) {
        result.error = QStringLiteral("screenshot.error.empty_selection");
        return result;
    }
    QImage image(selection.size(), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull()) {
        result.error = QStringLiteral("screenshot.error.too_large");
        return result;
    }
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.translate(-selection.topLeft());
        for (int i = 0; i < layout.count(); ++i) {
            painter.drawImage(layout.physicalRect(i), request.capture.screens.at(i).image);
        }
        if (request.annotate) {
            const QImage base = image.copy();
            painter.setClipRect(selection);
            request.annotate(painter, base);
        }
    }
    result.image = image;
    result.png = encode(image, QStringLiteral("png"), -1);
    result.encoded = request.format == QLatin1String("jpg") ? encode(image, request.format, request.jpgQuality)
                                                            : result.png;

    QString path = request.exactPath;
    if (path.isEmpty() && !request.directory.isEmpty()) {
        path = core::uniqueScreenshotPath(request.directory + QLatin1Char('/') + request.baseName, request.format,
                                          [](const QString &p) { return QFileInfo::exists(p); });
    }
    if (path.isEmpty()) return result;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(result.encoded) != result.encoded.size() || !file.commit()) {
        result.error = QStringLiteral("screenshot.error.save_failed");
        return result;
    }
    result.path = QFileInfo(path).absoluteFilePath();
    return result;
}

void exportImageAsync(const ImageExportRequest &request, QObject *context,
                      const std::function<void(const ImageExportResult &)> &done)
{
    auto result = std::make_shared<ImageExportResult>();
    QThread *worker = QThread::create([request, result]() { *result = exportImage(request); });
    QObject::connect(worker, &QThread::finished, context, [result, done]() { done(*result); });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

} // namespace kai::engine
