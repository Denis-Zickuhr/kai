#include "ui/features/screenshot/capture-overlay.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

#include "ui/shared/native-window-snap.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;
using Handle = core::CaptureSelection::Handle;

namespace {
constexpr int kHandleSize = 8; // lógico
}

CaptureOverlay::CaptureOverlay(CaptureSession *session, int screenIndex)
    : QWidget(nullptr), m_session(session), m_index(screenIndex)
{
    setObjectName(QStringLiteral("captureOverlay"));
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool;
    // No X11 evita a animação de abertura do gerenciador de janelas.
    if (QGuiApplication::platformName() == QLatin1String("xcb")) flags |= Qt::BypassWindowManagerHint;
    setWindowFlags(flags);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    m_frozen = QPixmap::fromImage(m_session->capture().screens.at(screenIndex).image);
    setGeometry(m_session->layout().screen(screenIndex).logicalGeometry);
    connect(m_session, &CaptureSession::changed, this, qOverload<>(&QWidget::update));
}

void CaptureOverlay::present(bool takeKeyboard)
{
    setGeometry(m_session->layout().screen(m_index).logicalGeometry);
    show();
    raise();
    if (takeKeyboard) {
        forceForegroundWindow(this);
        activateWindow();
        setFocus();
        grabKeyboard();
    }
}

void CaptureOverlay::setMessage(const QString &message)
{
    m_message = message;
    update();
}

QPoint CaptureOverlay::canvasPoint(const QMouseEvent *event) const
{
    const QPointF local = event->position();
    // Fora deste widget (seleção que atravessa monitores): converte pela tela que está sob o ponteiro.
    const QPointF canvas = rect().contains(local.toPoint()) ? m_session->layout().localToCanvas(m_index, local)
                                                            : m_session->canvasFromGlobal(event->globalPosition());
    return canvas.toPoint();
}

QRectF CaptureOverlay::toLocal(const QRect &canvas) const
{
    const auto &layout = m_session->layout();
    const QPointF topLeft = layout.canvasToLocal(m_index, canvas.topLeft());
    const double scale = layout.scale(m_index);
    return QRectF(topLeft, QSizeF(canvas.width() / scale, canvas.height() / scale));
}

int CaptureOverlay::handleTolerance() const
{
    return qRound(kHandleSize * m_session->layout().scale(m_index));
}

void CaptureOverlay::paintChip(QPainter &painter, const QString &text, const QPointF &anchor) const
{
    QFont font = painter.font();
    font.setPointSize(tk::fontSizeSmallPt());
    painter.setFont(font);
    const QFontMetrics metrics(font);
    QRectF box(anchor, QSizeF(metrics.horizontalAdvance(text) + 16, metrics.height() + 8));
    box.moveLeft(qBound(0.0, box.left(), qMax(0.0, width() - box.width())));
    box.moveTop(qBound(0.0, box.top(), qMax(0.0, height() - box.height())));
    painter.setPen(QColor(tk::borderColor()));
    painter.setBrush(QColor(tk::surface2()));
    painter.drawRoundedRect(box, tk::radiusSm(), tk::radiusSm());
    painter.setPen(QColor(tk::fg()));
    painter.drawText(box, Qt::AlignCenter, text);
}

void CaptureOverlay::paintMagnifier(QPainter &painter) const
{
    const QPoint cursor = m_session->cursor();
    if (!m_session->layout().physicalRect(m_index).contains(cursor)) return;
    constexpr int kPixels = 15, kZoom = 8, kSide = kPixels * kZoom;
    const QPoint inImage = cursor - m_session->layout().physicalRect(m_index).topLeft();
    const QPointF at = m_session->layout().canvasToLocal(m_index, cursor);
    QRectF box(at.x() + 20, at.y() + 20, kSide, kSide);
    if (box.right() > width()) box.moveRight(at.x() - 20);
    if (box.bottom() + 24 > height()) box.moveBottom(at.y() - 20);
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.fillRect(box, Qt::black);
    painter.drawPixmap(box, m_frozen,
                       QRectF(inImage.x() - kPixels / 2, inImage.y() - kPixels / 2, kPixels, kPixels));
    painter.setPen(QPen(QColor(tk::accent()), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(box.center() - QPointF(kZoom / 2.0, kZoom / 2.0), QSizeF(kZoom, kZoom)));
    painter.setPen(QColor(tk::borderColor()));
    painter.drawRect(box);
    painter.restore();
    paintChip(painter, QStringLiteral("%1, %2").arg(cursor.x()).arg(cursor.y()), box.bottomLeft() + QPointF(0, 4));
}

void CaptureOverlay::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.drawPixmap(rect(), m_frozen);
    const auto &selection = m_session->selection();
    const auto &settings = m_session->settings();

    QPainterPath dim;
    dim.addRect(rect());
    QRectF local;
    if (!selection.isEmpty()) {
        local = toLocal(selection.rect());
        QPainterPath hole;
        hole.addRect(local);
        dim = dim.subtracted(hole);
    }
    painter.fillPath(dim, QColor(0, 0, 0, settings.dimOpacity * 255 / 100));

    painter.setRenderHint(QPainter::Antialiasing);
    if (!selection.isEmpty()) {
        painter.setPen(QPen(QColor(tk::accent()), 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(local);
        painter.setBrush(QColor(tk::accent()));
        const double xs[] = {local.left(), local.center().x(), local.right()};
        const double ys[] = {local.top(), local.center().y(), local.bottom()};
        for (int ix = 0; ix < 3; ++ix) {
            for (int iy = 0; iy < 3; ++iy) {
                if (ix == 1 && iy == 1) continue;
                painter.drawRoundedRect(QRectF(xs[ix] - kHandleSize / 2.0, ys[iy] - kHandleSize / 2.0,
                                               kHandleSize, kHandleSize), tk::radiusSm(), tk::radiusSm());
            }
        }
        // Tamanho em pixels físicos, só na tela que tem o canto da seleção.
        if (m_session->layout().screenAt(selection.rect().topLeft()) == m_index) {
            paintChip(painter, QStringLiteral("%1 × %2").arg(selection.rect().width()).arg(selection.rect().height()),
                      local.topLeft() - QPointF(0, 30));
        }
    }
    if (settings.showMagnifier
        && (selection.isEmpty() || selection.activeHandle() != Handle::Inside)) {
        paintMagnifier(painter);
    }
    const QString hint = !m_message.isEmpty() ? m_message
        : settings.showHints && selection.isEmpty() ? utils::tr(QStringLiteral("screenshot.overlay.hint")) : QString();
    if (!hint.isEmpty()) {
        const QFontMetrics metrics(painter.font());
        paintChip(painter, hint, QPointF((width() - metrics.horizontalAdvance(hint)) / 2.0, height() - 48));
    }
}

void CaptureOverlay::updateCursorShape(const QPoint &canvas)
{
    switch (m_session->selection().hitTest(canvas, handleTolerance())) {
    case Handle::TopLeft:
    case Handle::BottomRight: setCursor(Qt::SizeFDiagCursor); break;
    case Handle::TopRight:
    case Handle::BottomLeft: setCursor(Qt::SizeBDiagCursor); break;
    case Handle::Top:
    case Handle::Bottom: setCursor(Qt::SizeVerCursor); break;
    case Handle::Left:
    case Handle::Right: setCursor(Qt::SizeHorCursor); break;
    case Handle::Inside: setCursor(Qt::SizeAllCursor); break;
    case Handle::None: setCursor(Qt::CrossCursor); break;
    }
}

void CaptureOverlay::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::RightButton) {
        if (m_session->selection().isEmpty()) {
            m_session->cancel();
        } else {
            m_session->selection().clear();
            m_session->notifyChanged();
        }
        return;
    }
    if (event->button() != Qt::LeftButton) return;
    m_message.clear();
    m_session->selection().press(canvasPoint(event), handleTolerance());
    m_session->notifyChanged();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint point = canvasPoint(event);
    if (event->buttons() & Qt::LeftButton) {
        m_session->selection().drag(point, event->modifiers() & Qt::ShiftModifier);
    } else {
        updateCursorShape(point);
    }
    m_session->setCursor(point);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    m_session->selection().release();
    m_session->notifyChanged();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) m_session->request(CaptureAction::Primary);
}

void CaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    auto &selection = m_session->selection();
    const auto arrow = [&](int dx, int dy) {
        if (shift) selection.resize(dx, dy);
        else selection.move(dx, dy);
        m_session->notifyChanged();
    };
    switch (event->key()) {
    case Qt::Key_Escape: m_session->cancel(); return;
    case Qt::Key_Return:
    case Qt::Key_Enter: m_session->request(CaptureAction::Primary); return;
    case Qt::Key_C:
        if (ctrl) { m_session->request(CaptureAction::Copy); return; }
        break;
    case Qt::Key_S:
        if (ctrl) { m_session->request(shift ? CaptureAction::SaveAs : CaptureAction::Save); return; }
        break;
    case Qt::Key_Left: arrow(-1, 0); return;
    case Qt::Key_Right: arrow(1, 0); return;
    case Qt::Key_Up: arrow(0, -1); return;
    case Qt::Key_Down: arrow(0, 1); return;
    default: break;
    }
    QWidget::keyPressEvent(event);
}

void CaptureOverlay::closeEvent(QCloseEvent *event)
{
    releaseKeyboard();
    QWidget::closeEvent(event);
}

} // namespace kai::ui
