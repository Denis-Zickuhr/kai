#include "ui/features/screenshot/capture-session.h"

#include "ui/features/screenshot/stamps.h"
#include "utils/design-tokens.h"

#include <QLineF>
#include <QPainter>

#include <limits>

namespace kai::ui {

CaptureSession::CaptureSession(const engine::CaptureResult &capture, const core::ScreenshotSettings &settings,
                               QObject *parent)
    : QObject(parent), m_capture(capture), m_layout(capture.layout()), m_settings(settings),
      m_selection(m_layout.canvas()), m_thickness(settings.thickness)
{
    m_stampPainter = makeStampPainter();
    // A cor do tema é lida no início de cada captura.
    m_color = settings.useThemeColor ? QColor(utils::tokens::accent()) : QColor(settings.color);
    connect(&m_document, &engine::AnnotationDocument::changed, this, &CaptureSession::changed);
}

void CaptureSession::pointerEntered(int screenIndex)
{
    if (!m_waitingScreen) return;
    m_waitingScreen = false;
    m_picked = screenIndex;
    m_hasPicked = true;
    m_selection.setCanvas(m_layout.physicalRect(screenIndex));
    emit screenPicked(screenIndex);
}

void CaptureSession::setTool(engine::AnnotationTool tool)
{
    commitDraft();
    m_tool = tool;
    emit changed();
}

void CaptureSession::setColor(const QColor &color)
{
    if (!color.isValid()) return;
    m_color = color;
    m_recent.removeAll(color.name());
    m_recent.prepend(color.name());
    while (m_recent.size() > 8) m_recent.removeLast();
    if (m_draft) m_draft->color = color;
    emit changed();
}

void CaptureSession::setThickness(int thickness)
{
    m_thickness = qBound(1, thickness, core::ScreenshotSettings::kMaxThickness);
    if (m_draft) m_draft->thickness = m_thickness;
    emit changed();
}

void CaptureSession::setStamp(const QString &name)
{
    if (!name.isEmpty()) m_stamp = name;
    emit changed();
}

void CaptureSession::setOpacity(double opacity)
{
    m_opacity = qBound(0.1, opacity, 1.0);
    if (m_draft) m_draft->opacity = m_opacity;
    emit changed();
}

void CaptureSession::commitDraft()
{
    if (!m_draft) return;
    const engine::Annotation item = *m_draft;
    m_draft.reset();
    const bool emptyText = item.tool == engine::AnnotationTool::Text && item.text.trimmed().isEmpty();
    if (!emptyText) m_document.add(item);
    emit changed();
}

void CaptureSession::paintAnnotations(QPainter &painter) const
{
    QVector<engine::Annotation> items = m_document.items();
    if (m_draft) items << *m_draft;
    engine::renderAnnotations(painter, items, [this](const QRect &r) { return m_capture.region(m_layout, r); },
                              m_stampPainter);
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
