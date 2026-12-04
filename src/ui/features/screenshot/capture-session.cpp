#include "ui/features/screenshot/capture-session.h"

#include <QLineF>

#include <limits>

namespace kai::ui {

CaptureSession::CaptureSession(const engine::CaptureResult &capture, const core::ScreenshotSettings &settings,
                               QObject *parent)
    : QObject(parent), m_capture(capture), m_layout(capture.layout()), m_settings(settings),
      m_selection(m_layout.canvas())
{
}

void CaptureSession::setCursor(const QPoint &canvasPoint)
{
    m_cursor = canvasPoint;
    emit changed();
}

QPointF CaptureSession::canvasFromGlobal(const QPointF &global) const
{
    int best = 0;
    double distance = std::numeric_limits<double>::max();
    for (int i = 0; i < m_layout.count(); ++i) {
        const QRectF geometry = m_layout.screen(i).logicalGeometry;
        if (geometry.contains(global)) {
            best = i;
            break;
        }
        const double d = QLineF(global, geometry.center()).length();
        if (d < distance) {
            distance = d;
            best = i;
        }
    }
    return m_layout.localToCanvas(best, global - QPointF(m_layout.screen(best).logicalGeometry.topLeft()));
}

} // namespace kai::ui
