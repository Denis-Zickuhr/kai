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
    if (tool != engine::AnnotationTool::Text && tool != engine::AnnotationTool::Select) m_selected = -1;
    emit changed();
}

void CaptureSession::setColor(const QColor &color)
{
    if (!color.isValid()) return;
    m_color = color;
    m_recent.removeAll(color.name());
    m_recent.prepend(color.name());
    while (m_recent.size() > 8) m_recent.removeLast();
    if (m_draft) {
        m_draft->color = color;
    } else if (const auto text = focusedText()) {
        engine::Annotation changedItem = *text;
        changedItem.color = color;
        m_document.replace(m_selected, changedItem);
    }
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
    const int edited = m_edited;
    m_draft.reset();
    m_edited = -1;
    const bool emptyText = item.tool == engine::AnnotationTool::Text && item.text.trimmed().isEmpty();
    if (edited >= 0) {
        // Texto apagado por inteiro some do canvas.
        if (emptyText) {
            m_selected = -1;
            m_document.remove(edited);
        } else {
            m_document.replace(edited, item);
        }
    } else if (!emptyText) {
        m_document.add(item);
    }
    emit changed();
}

void CaptureSession::cancelDraft()
{
    if (!m_draft) return;
    m_draft.reset();
    m_edited = -1;
    emit changed();
}

int CaptureSession::textAt(const QPointF &canvasPoint) const
{
    const auto &items = m_document.items();
    for (int i = static_cast<int>(items.size()) - 1; i >= 0; --i) {
        if (items.at(i).tool == engine::AnnotationTool::Text
            && engine::textBounds(items.at(i)).adjusted(-6, -6, 6, 6).contains(canvasPoint)) {
            return i;
        }
    }
    return -1;
}

void CaptureSession::selectItem(int index)
{
    m_selected = index >= 0 && index < m_document.items().size() ? index : -1;
    emit changed();
}

void CaptureSession::removeSelectedItem()
{
    const int index = m_selected;
    if (index < 0) return;
    cancelDraft();
    m_selected = -1;
    m_document.remove(index);
}

void CaptureSession::editText(int index)
{
    commitDraft();
    if (index < 0 || index >= m_document.items().size()) return;
    m_selected = index;
    m_edited = index;
    m_draft = m_document.items().at(index);
    emit changed();
}

bool CaptureSession::editingText() const
{
    return m_draft && m_draft->tool == engine::AnnotationTool::Text;
}

std::optional<engine::Annotation> CaptureSession::focusedText() const
{
    if (editingText()) return m_draft;
    if (m_selected >= 0 && m_selected < m_document.items().size()
        && m_document.items().at(m_selected).tool == engine::AnnotationTool::Text) {
        return m_document.items().at(m_selected);
    }
    return std::nullopt;
}

// Aplica a mudança ao texto digitado ou ao selecionado.
template <typename Change> void CaptureSession::changeText(Change change)
{
    if (editingText()) {
        change(*m_draft);
    } else if (const auto text = focusedText()) {
        engine::Annotation changedItem = *text;
        change(changedItem);
        m_document.replace(m_selected, changedItem);
    }
    emit changed();
}

void CaptureSession::setTextFontFamily(const QString &family)
{
    m_font = family;
    changeText([&family](engine::Annotation &item) { item.font = family; });
}

void CaptureSession::setTextSize(int pixels)
{
    m_textSize = qBound(8, pixels, 300);
    const int size = m_textSize;
    changeText([size](engine::Annotation &item) { item.fontSize = size; });
}

void CaptureSession::undo()
{
    cancelDraft();
    m_selected = -1; // os índices mudam
    m_document.undo();
    emit changed();
}

void CaptureSession::redo()
{
    cancelDraft();
    m_selected = -1;
    m_document.redo();
    emit changed();
}

void CaptureSession::moveSelectedTo(const QPointF &topLeft)
{
    if (!m_draft) {
        if (m_selected < 0) return;
        m_edited = m_selected;
        m_draft = m_document.items().at(m_selected);
    }
    m_draft->points = {topLeft};
    emit changed();
}

void CaptureSession::paintAnnotations(QPainter &painter, bool withoutTypedText) const
{
    QVector<engine::Annotation> items = m_document.items();
    const bool hidden = withoutTypedText && editingText();
    if (m_draft && m_edited >= 0) {
        // O rascunho toma o lugar do item que está editando (mesma ordem de desenho).
        if (hidden) items.removeAt(m_edited);
        else items[m_edited] = *m_draft;
    } else if (m_draft && !hidden) {
        items << *m_draft;
    }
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
