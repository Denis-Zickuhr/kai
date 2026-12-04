#include "ui/features/screenshot/capture-overlay.h"

#include <QHash>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <cmath>

#include "ui/features/screenshot/capture-toolbar.h"
#include "ui/shared/native-window-snap.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;
using Handle = core::CaptureSelection::Handle;
using Tool = engine::AnnotationTool;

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
    m_toolbar = new CaptureToolbar(m_session, this);
    m_toolbar->hide();
    connect(m_session, &CaptureSession::changed, this, [this]() {
        placeToolbar();
        update();
    });
    m_thicknessTimer.setSingleShot(true);
    connect(&m_thicknessTimer, &QTimer::timeout, this, [this]() {
        m_thicknessText.clear();
        update();
    });
}

// Barra abaixo da seleção; acima se não couber; dentro em último caso. Só na tela que tem o canto de baixo.
void CaptureOverlay::placeToolbar()
{
    const auto &selection = m_session->selection();
    const bool dragging = selection.activeHandle() != Handle::None || m_drawing;
    const QPoint corner = selection.isEmpty()
        ? QPoint()
        : QPoint(selection.rect().x() + selection.rect().width() - 1, selection.rect().y() + selection.rect().height() - 1);
    if (selection.isEmpty() || dragging || m_session->layout().screenAt(corner) != m_index) {
        m_toolbar->hide();
        return;
    }
    m_toolbar->refresh();
    m_toolbar->adjustSize();
    const QRectF local = toLocal(selection.rect());
    int x = qRound(local.right()) - m_toolbar->width();
    int y = qRound(local.bottom()) + 8;
    if (y + m_toolbar->height() > height()) y = qRound(local.top()) - m_toolbar->height() - 8;
    if (y < 0) y = qRound(local.bottom()) - m_toolbar->height() - 8;
    m_toolbar->move(qBound(0, x, qMax(0, width() - m_toolbar->width())), qBound(0, y, qMax(0, height() - m_toolbar->height())));
    m_toolbar->show();
    m_toolbar->raise();
}

bool CaptureOverlay::editingText() const
{
    return m_session->draft() && m_session->draft()->tool == Tool::Text;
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

void CaptureOverlay::releaseForPopup(QWidget *popup)
{
    releaseKeyboard();
    connect(popup, &QObject::destroyed, this, [this]() {
        if (!isVisible()) return;
        activateWindow();
        setFocus();
        grabKeyboard();
    });
}

void CaptureOverlay::openStampPicker()
{
    m_toolbar->showStampPicker();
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

    // Anotações em coordenadas do canvas, por cima da imagem (e sob a moldura da seleção).
    painter.save();
    const double scale = m_session->layout().scale(m_index);
    painter.scale(1.0 / scale, 1.0 / scale);
    painter.translate(-m_session->layout().physicalRect(m_index).topLeft());
    m_session->paintAnnotations(painter);
    painter.restore();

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
    if (!m_thicknessText.isEmpty()) {
        paintChip(painter, m_thicknessText, mapFromGlobal(QCursor::pos()) + QPointF(16, -30));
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

void CaptureOverlay::pressTool(const QPoint &point)
{
    const Tool tool = m_session->tool();
    if (tool == Tool::Picker) {
        // Conta-gotas: a cor da imagem congelada.
        const QImage pixel = m_session->capture().region(m_session->layout(), QRect(point, QSize(1, 1)));
        if (!pixel.isNull() && pixel.pixelColor(0, 0).alpha() > 0) m_session->setColor(pixel.pixelColor(0, 0));
        m_session->setTool(Tool::Select);
        return;
    }
    m_session->commitDraft();
    engine::Annotation item;
    item.tool = tool;
    item.points = {QPointF(point), QPointF(point)};
    item.color = m_session->color();
    item.thickness = m_session->thickness();
    item.opacity = m_session->opacity();
    if (tool == Tool::Counter) {
        item.points = {QPointF(point)};
        m_session->document().add(item);
        return;
    }
    if (tool == Tool::Text) item.points = {QPointF(point)};
    if (tool == Tool::Stamp) item.text = m_session->stamp();
    m_session->draft() = item;
    m_drawing = tool != Tool::Text;
    m_session->notifyChanged();
}

void CaptureOverlay::dragTool(const QPoint &point, bool constrain)
{
    auto &draft = m_session->draft();
    if (!draft || !m_drawing) return;
    if (draft->tool == Tool::Pencil || draft->tool == Tool::Marker) {
        draft->points << QPointF(point);
        return;
    }
    QPointF to(point);
    const QPointF from = draft->points.first();
    if (constrain && (draft->tool == Tool::Line || draft->tool == Tool::Arrow)) {
        // Ângulos de 15 graus.
        const double length = std::hypot(to.x() - from.x(), to.y() - from.y());
        const double step = M_PI / 12;
        const double angle = std::round(std::atan2(to.y() - from.y(), to.x() - from.x()) / step) * step;
        to = from + QPointF(std::cos(angle), std::sin(angle)) * length;
    } else if (constrain) {
        const double side = qMax(std::abs(to.x() - from.x()), std::abs(to.y() - from.y()));
        to = from + QPointF(to.x() < from.x() ? -side : side, to.y() < from.y() ? -side : side);
    }
    draft->points.last() = to;
}

void CaptureOverlay::wheelEvent(QWheelEvent *event)
{
    const int step = event->angleDelta().y() > 0 ? 1 : -1;
    m_session->setThickness(m_session->thickness() + step);
    m_thicknessText = QStringLiteral("%1 px").arg(m_session->thickness());
    m_thicknessTimer.start(900);
    update();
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
    m_session->pointerEntered(m_index);
    m_message.clear();
    const QPoint point = canvasPoint(event);
    // Com uma ferramenta escolhida, as alças continuam redimensionando; no resto, desenha.
    const Handle handle = m_session->selection().hitTest(point, handleTolerance());
    if (m_session->tool() != Tool::Select && (handle == Handle::None || handle == Handle::Inside)) {
        pressTool(point);
        return;
    }
    m_session->commitDraft();
    m_session->selection().press(point, handleTolerance());
    m_session->notifyChanged();
}

void CaptureOverlay::mouseMoveEvent(QMouseEvent *event)
{
    m_session->pointerEntered(m_index);
    const QPoint point = canvasPoint(event);
    if (event->buttons() & Qt::LeftButton) {
        if (m_drawing) dragTool(point, event->modifiers() & Qt::ShiftModifier);
        else m_session->selection().drag(point, event->modifiers() & Qt::ShiftModifier);
    } else {
        updateCursorShape(point);
    }
    m_session->setCursor(point);
}

void CaptureOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    if (m_drawing) {
        m_drawing = false;
        auto &draft = m_session->draft();
        // Um clique sem arrastar põe o carimbo num tamanho padrão, centrado.
        if (draft && draft->tool == Tool::Stamp && draft->bounds().width() < 8 && draft->bounds().height() < 8) {
            const QPointF center = draft->points.first();
            const double half = 16 + draft->thickness * 3;
            draft->points = {center - QPointF(half, half), center + QPointF(half, half)};
        }
        m_session->commitDraft();
    }
    m_session->selection().release();
    m_session->notifyChanged();
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && m_session->tool() == Tool::Select) {
        m_session->request(CaptureAction::Primary);
    }
}

bool CaptureOverlay::handleTextKey(QKeyEvent *event)
{
    auto &draft = m_session->draft();
    if (!editingText()) return false;
    if (event->key() == Qt::Key_Escape) {
        draft.reset();
        m_session->notifyChanged();
        return true;
    }
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (event->modifiers() & Qt::ControlModifier) m_session->commitDraft();
        else draft->text += QLatin1Char('\n');
        m_session->notifyChanged();
        return true;
    }
    if (event->key() == Qt::Key_Backspace) {
        draft->text.chop(1);
        m_session->notifyChanged();
        return true;
    }
    if (!event->text().isEmpty() && event->text().at(0).isPrint() && !(event->modifiers() & Qt::ControlModifier)) {
        draft->text += event->text();
        m_session->notifyChanged();
        return true;
    }
    return true; // enquanto digita, nenhum atalho vale
}

bool CaptureOverlay::handleToolKey(QKeyEvent *event)
{
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    if (ctrl) {
        if (event->key() == Qt::Key_Z) {
            if (event->modifiers() & Qt::ShiftModifier) m_session->document().redo();
            else m_session->document().undo();
            return true;
        }
        if (event->key() == Qt::Key_P) {
            m_session->request(CaptureAction::Pin);
            return true;
        }
        if (event->key() == Qt::Key_Y) {
            m_session->document().redo();
            return true;
        }
        return false;
    }
    if (event->key() == Qt::Key_Space) {
        m_toolbar->toggleSidePanel();
        return true;
    }
    if (event->key() == Qt::Key_S) {
        m_session->setTool(Tool::Stamp);
        openStampPicker();
        return true;
    }
    static const QHash<int, Tool> keys = {
        {Qt::Key_P, Tool::Pencil}, {Qt::Key_L, Tool::Line}, {Qt::Key_A, Tool::Arrow}, {Qt::Key_R, Tool::Rect},
        {Qt::Key_F, Tool::FilledRect}, {Qt::Key_E, Tool::Ellipse}, {Qt::Key_M, Tool::Marker}, {Qt::Key_T, Tool::Text},
        {Qt::Key_N, Tool::Counter}, {Qt::Key_X, Tool::Pixelate}, {Qt::Key_B, Tool::Blur}, {Qt::Key_I, Tool::Invert},
        {Qt::Key_K, Tool::Picker}};
    const auto it = keys.constFind(event->key());
    if (it == keys.constEnd()) return false;
    // A mesma tecla volta para a seleção.
    m_session->setTool(m_session->tool() == it.value() ? Tool::Select : it.value());
    return true;
}

void CaptureOverlay::keyPressEvent(QKeyEvent *event)
{
    if (handleTextKey(event) || handleToolKey(event)) return;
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
