#include "engine/screenshot/fake-capture-backend.h"

#include <QPainter>
#include <QRegularExpression>
#include <QTimer>

namespace kai::engine {

FakeCaptureBackend::FakeCaptureBackend(const CaptureResult &screens, QObject *parent)
    : CaptureBackend(parent), m_screens(screens)
{
}

CaptureResult FakeCaptureBackend::fromEnvironment(const QString &imagePath, const QString &screensSpec)
{
    const QImage source(imagePath);
    CaptureResult result;
    static const QRegularExpression re(QStringLiteral(R"(^(-?\d+),(-?\d+),(\d+)x(\d+)(?:@([0-9.]+))?$)"));
    QStringList specs = screensSpec.split(QLatin1Char(';'), Qt::SkipEmptyParts);
    if (specs.isEmpty()) {
        const QSize size = source.isNull() ? QSize(1280, 720) : source.size();
        specs << QStringLiteral("0,0,%1x%2@1").arg(size.width()).arg(size.height());
    }
    int n = 0;
    for (const QString &spec : std::as_const(specs)) {
        const QRegularExpressionMatch m = re.match(spec.trimmed());
        if (!m.hasMatch()) continue;
        const double ratio = m.captured(5).isEmpty() ? 1.0 : m.captured(5).toDouble();
        ScreenGrab grab;
        grab.info.name = QStringLiteral("FAKE-%1").arg(++n);
        grab.info.devicePixelRatio = ratio;
        grab.info.physicalSize = QSize(m.captured(3).toInt(), m.captured(4).toInt());
        grab.info.logicalGeometry = QRect(QPoint(m.captured(1).toInt(), m.captured(2).toInt()),
                                          grab.info.physicalSize / ratio);
        grab.image = QImage(grab.info.physicalSize, QImage::Format_RGB32);
        grab.image.fill(QColor::fromHsv((n * 90) % 360, 120, 120));
        if (!source.isNull()) {
            QPainter painter(&grab.image);
            painter.drawImage(grab.image.rect(), source);
        }
        result.screens << grab;
    }
    return result;
}

void FakeCaptureBackend::capture(const QStringList &screenNames)
{
    CaptureResult result;
    for (const ScreenGrab &grab : std::as_const(m_screens.screens)) {
        if (screenNames.isEmpty() || screenNames.contains(grab.info.name)) result.screens << grab;
    }
    // Pedir uma tela pelo nome real quando as telas são falsas devolve a primeira.
    if (result.screens.isEmpty() && !m_screens.screens.isEmpty()) result.screens << m_screens.screens.first();
    QTimer::singleShot(0, this, [this, result]() {
        if (result.screens.isEmpty()) {
            emit failed(QStringLiteral("screenshot.error.grab_failed"), QStringLiteral("no fake screens"));
        } else {
            emit captured(result);
        }
    });
}

} // namespace kai::engine
