#include "ui/features/screenshot/capture-overlay.h"

#include <QTextDocument>
#include <QTextCursor>
#include <QPlainTextEdit>
#include <QFontInfo>
#include <QHash>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWheelEvent>

#include <cmath>

#include "engine/screenshot/annotation-renderer.h"
#include "ui/features/screenshot/capture-toolbar.h"
#include "ui/shared/lucide-icons.h"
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

// A caixa onde o texto é digitado (cursor, seleção e acentos do sistema funcionam).
class CaptureTextEditor : public QPlainTextEdit {
public:
    explicit CaptureTextEditor(QWidget *parent) : QPlainTextEdit(parent)
    {
        setObjectName(QStringLiteral("captureTextEditor"));
        setFrameShape(QFrame::NoFrame);
        setLineWrapMode(QPlainTextEdit::NoWrap);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        document()->setDocumentMargin(0);
        setCursor(Qt::IBeamCursor);
    }
};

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
        syncTextEditor();
        placeToolbar();
        if (!(QGuiApplication::mouseButtons() & Qt::LeftButton)) updateCursorShape(m_session->cursor());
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
        // Sem seleção ainda se pode escrever: a barra de texto vai para o topo.
        if (selection.isEmpty() && m_index == m_session->layout().screenAt(m_session->cursor())) {
            m_toolbar->refreshTextBar(QRect());
        } else if (m_index != m_session->layout().screenAt(m_session->cursor()) || dragging) {
            m_toolbar->refreshTextBar(QRect(-1, -1, 0, 0));
        }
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
    m_toolbar->refreshTextBar(m_toolbar->geometry());
}

bool CaptureOverlay::magnifierVisible() const
{
    const Tool tool = m_session->tool();
    const auto &selection = m_session->selection();
    return m_session->settings().showMagnifier && (tool == Tool::Select || tool == Tool::Picker)
        && (selection.isEmpty() || selection.activeHandle() != Handle::Inside) && !m_movingText;
}

void CaptureOverlay::syncTextEditor()
{
    const auto &draft = m_session->draft();
    const bool here = m_session->editingText() && !m_movingText && !draft->points.isEmpty()
        && qMax(0, m_session->layout().screenAt(draft->points.first().toPoint())) == m_index;
    if (!here) {
        if (!m_editor) return;
        m_editor->removeEventFilter(this);
        m_editor->hide();
        m_editor->setObjectName(QString()); // já não é a caixa em uso
        m_editor->deleteLater();
        m_editor = nullptr;
        if (isVisible()) {
            setFocus();
            grabKeyboard();
        }
        return;
    }
    const bool created = !m_editor;
    if (created) {
        releaseKeyboard(); // o teclado passa a ser da caixa de texto
        m_editor = new CaptureTextEditor(this);
        m_editor->setPlainText(draft->text);
        m_editor->moveCursor(QTextCursor::End);
        m_editor->installEventFilter(this);
        connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() {
            if (!m_session->editingText()) return;
            m_session->draft()->text = m_editor->toPlainText();
            m_session->notifyChanged();
        });
    }
    const double scale = m_session->layout().scale(m_index);
    QFont font = engine::textFont(*draft);
    const int pixels = qMax(6, qRound(font.pixelSize() / scale));
    const QString style = QStringLiteral(
        "QPlainTextEdit#captureTextEditor { background: transparent; border: none; border-radius: %1px; padding: 0;"
        " color: %2; font-family: \"%3\"; font-size: %4px; }")
        .arg(tk::radiusSm()).arg(draft->color.name(), QFontInfo(font).family()).arg(pixels);
    if (m_editor->styleSheet() != style) m_editor->setStyleSheet(style);
    const QRectF bounds = engine::textBounds(*draft);
    const QPointF at = m_session->layout().canvasToLocal(m_index, draft->points.first());
    m_editor->setGeometry(QRectF(at, QSizeF(bounds.width() / scale + pixels * 2.0,
                                            bounds.height() / scale + pixels * 0.5)).toAlignedRect());
    if (created) {
        m_editor->show();
        activateWindow();
        m_editor->setFocus();
    }
}

bool CaptureOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_editor && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Escape) {
            m_session->cancelDraft();
            return true;
        }
        if ((key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) && (key->modifiers() & Qt::ControlModifier)) {
            m_session->commitDraft();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

// Cursor de mira com o ícone da ferramenta ao lado, para saber o que o clique fará.
QCursor CaptureOverlay::toolCursor() const
{
    static const QHash<Tool, QString> icons = {
        {Tool::Pencil, "pencil"}, {Tool::Line, "minus"}, {Tool::Arrow, "arrow-up-right"}, {Tool::Rect, "square"},
        {Tool::FilledRect, "square"}, {Tool::Ellipse, "circle"}, {Tool::Marker, "highlighter"}, {Tool::Text, "type"},
        {Tool::Counter, "list-ordered"}, {Tool::Pixelate, "grid-3x3"}, {Tool::Blur, "droplets"},
        {Tool::Invert, "contrast"}, {Tool::Stamp, "stamp"}, {Tool::Picker, "pipette"}};
    const QString icon = icons.value(m_session->tool());
    if (icon.isEmpty()) return QCursor(Qt::CrossCursor);
    static QHash<QString, QCursor> cache;
    const auto cached = cache.constFind(icon);
    if (cached != cache.constEnd()) return cached.value();
    QPixmap pixmap(32, 32);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    // Contorno escuro por baixo do claro: visível sobre qualquer imagem.
    for (const auto &[color, width] : {std::pair{QColor(Qt::black), 3}, std::pair{QColor(Qt::white), 1}}) {
        painter.setPen(QPen(color, width));
        painter.drawLine(1, 8, 15, 8);
        painter.drawLine(8, 1, 8, 15);
    }
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 200));
    painter.drawEllipse(QRectF(12, 12, 20, 20));
    LucideIcons::paint(painter, icon, Qt::white, QRectF(15, 15, 14, 14));
    painter.end();
    const QCursor cursor(pixmap, 8, 8);
    cache.insert(icon, cursor);
    return cursor;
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
    painter.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(box, tk::radiusMd(), tk::radiusMd());
    painter.save();
    painter.setClipPath(shape);
    painter.fillRect(box, Qt::black);
    painter.drawPixmap(box, m_frozen,
                       QRectF(inImage.x() - kPixels / 2, inImage.y() - kPixels / 2, kPixels, kPixels));
    painter.restore();
    painter.setPen(QPen(QColor(tk::accent()), 1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(box.center() - QPointF(kZoom / 2.0, kZoom / 2.0), QSizeF(kZoom, kZoom)));
    painter.setPen(QColor(tk::borderColor()));
    painter.drawPath(shape);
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
    m_session->paintAnnotations(painter, m_editor != nullptr);
    painter.restore();

    // Caixa do texto digitado ou selecionado (não vai para o arquivo).
    if (const auto text = m_session->focusedText()) {
        const QRectF bounds = engine::textBounds(*text);
        QRectF box(m_session->layout().canvasToLocal(m_index, bounds.topLeft()), bounds.size() / scale);
        if (m_editor) box = box.united(QRectF(m_editor->geometry()));
        box.adjust(-5, -4, 5, 4);
        painter.setPen(QPen(Qt::black, 3));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(box, tk::radiusSm(), tk::radiusSm());
        painter.setPen(QPen(QColor(tk::accent()), 1, Qt::DashLine));
        painter.drawRoundedRect(box, tk::radiusSm(), tk::radiusSm());
    }

    if (m_session->imageSelected()) {
        const QRectF bounds = m_session->selectedImageBounds();
        const QRectF box = QRectF(m_session->layout().canvasToLocal(m_index, bounds.topLeft()), bounds.size() / scale);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(Qt::black, 3));
        painter.drawRect(box);
        painter.setPen(QPen(QColor(tk::accent()), 1, Qt::DashLine));
        painter.drawRect(box);
        painter.setPen(QPen(Qt::black, 1));
        painter.setBrush(QColor(tk::accent()));
        for (const QPointF &corner : {box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()}) {
            painter.drawRoundedRect(QRectF(corner - QPointF(kHandleSize / 2.0, kHandleSize / 2.0), QSizeF(kHandleSize, kHandleSize)),
                                    tk::radiusSm(), tk::radiusSm());
        }
    }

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
    if (magnifierVisible()) {
        paintMagnifier(painter);
    }
    if (!m_thicknessText.isEmpty()) {
        paintChip(painter, m_thicknessText, mapFromGlobal(QCursor::pos()) + QPointF(16, -30));
    }
    const QString hint = !m_message.isEmpty() ? m_message
        : settings.showHints && selection.isEmpty()
        ? utils::tr(m_session->textCapture() ? QStringLiteral("screenshot.overlay.hint_ocr")
                                             : QStringLiteral("screenshot.overlay.hint"))
        : QString();
    if (!hint.isEmpty()) {
        const QFontMetrics metrics(painter.font());
        paintChip(painter, hint, QPointF((width() - metrics.horizontalAdvance(hint)) / 2.0, height() - 48));
    }
}

void CaptureOverlay::updateCursorShape(const QPoint &canvas)
{
    const Tool tool = m_session->tool();
    const Handle handle = m_session->selection().hitTest(canvas, handleTolerance());
    if (tool == Tool::Select) {
        const int corner = m_session->imageHandleAt(canvas, handleTolerance());
        if (corner >= 0) {
            setCursor(corner % 2 == 0 ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor);
            return;
        }
    }
    if (((tool == Tool::Select || tool == Tool::Text) && m_session->textAt(canvas) >= 0)
        || (tool == Tool::Select && m_session->imageAt(canvas) >= 0)) {
        setCursor(Qt::SizeAllCursor);
        return;
    }
    if (tool != Tool::Select && (handle == Handle::None || handle == Handle::Inside)) {
        setCursor(toolCursor());
        return;
    }
    switch (handle) {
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
    // Clicar fora enquanto digita só confirma o texto.
    const bool wasTyping = m_session->editingText();
    m_session->commitDraft();
    if (wasTyping && tool == Tool::Text) return;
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
    if (tool == Tool::Text) {
        item.points = {QPointF(point)};
        item.font = m_session->textFontFamily();
        item.fontSize = m_session->textSize();
        m_session->selectItem(-1);
    }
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
    if (m_session->imageSelected()) {
        m_session->scaleSelectedImage(step > 0 ? 1.06 : 1.0 / 1.06);
        return;
    }
    // Num texto, a roda muda o tamanho da letra.
    if (m_session->tool() == Tool::Text || m_session->focusedText()) {
        const auto text = m_session->focusedText();
        m_session->setTextSize((text ? text->fontSize : m_session->textSize()) + step * 2);
        m_thicknessText = QStringLiteral("%1 px").arg(m_session->textSize());
        m_thicknessTimer.start(900);
        update();
        return;
    }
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
    if (m_session->tool() == Tool::Select) {
        const int corner = m_session->imageHandleAt(point, handleTolerance());
        if (corner >= 0) {
            const QRectF box = m_session->selectedImageBounds();
            const QPointF corners[] = {box.topLeft(), box.topRight(), box.bottomRight(), box.bottomLeft()};
            m_resizeFixed = corners[(corner + 2) % 4];
            m_resizingImage = true;
            return;
        }
    }
    // Um texto já posto se seleciona e arrasta, com a ferramenta de texto ou a de seleção.
    if (m_session->tool() == Tool::Select || m_session->tool() == Tool::Text) {
        int hit = m_session->textAt(point);
        if (hit < 0 && m_session->tool() == Tool::Select) hit = m_session->imageAt(point);
        if (hit >= 0 && !(m_session->editingText() && m_session->editedItem() == hit)) {
            m_session->commitDraft();
            m_session->selectItem(hit);
            m_movingText = true;
            m_textMoved = false;
            m_textGrab = QPointF(point) - m_session->document().items().at(hit).points.first();
            return;
        }
        if (m_session->selectedItem() >= 0 && !m_session->editingText()) m_session->selectItem(-1);
    }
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
    if ((event->buttons() & Qt::LeftButton) && m_resizingImage) {
        m_session->resizeSelectedImageTo(m_resizeFixed, QPointF(point));
    } else if ((event->buttons() & Qt::LeftButton) && m_movingText) {
        const QPointF to = QPointF(point) - m_textGrab;
        const int selected = m_session->selectedItem();
        // Um tremor do mouse num clique não conta como arrasto.
        if (selected >= 0
            && (m_textMoved || (to - m_session->document().items().at(selected).points.first()).manhattanLength() > 3)) {
            m_textMoved = true;
            m_session->moveSelectedTo(to);
        }
    } else if (event->buttons() & Qt::LeftButton) {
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
    if (m_resizingImage) {
        m_resizingImage = false;
        m_session->commitDraft();
        m_session->notifyChanged();
        return;
    }
    if (m_movingText) {
        const bool moved = m_textMoved;
        if (moved) m_session->commitDraft();
        m_movingText = false;
        // Com a ferramenta de texto, um clique num texto abre a edição.
        if (!moved && m_session->tool() == Tool::Text) m_session->editText(m_session->selectedItem());
        m_session->notifyChanged();
        return;
    }
    const bool selecting = !m_drawing;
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
    const QRect area = m_session->selection().rect();
    if (selecting && m_session->textCapture() && area.width() > 3 && area.height() > 3) {
        m_session->request(CaptureAction::Ocr);
    }
}

void CaptureOverlay::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (event->button() != Qt::LeftButton) return;
    const int hit = m_session->textAt(canvasPoint(event));
    if (hit >= 0 && (m_session->tool() == Tool::Select || m_session->tool() == Tool::Text)) {
        m_movingText = false;
        m_session->editText(hit);
        return;
    }
    if (m_session->tool() == Tool::Select) m_session->request(CaptureAction::Primary);
}

bool CaptureOverlay::handleToolKey(QKeyEvent *event)
{
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    if (ctrl) {
        if (event->key() == Qt::Key_Z) {
            if (event->modifiers() & Qt::ShiftModifier) m_session->redo();
            else m_session->undo();
            return true;
        }
        if (event->key() == Qt::Key_P) {
            m_session->request(CaptureAction::Pin);
            return true;
        }
        if (event->key() == Qt::Key_T) {
            m_session->request(CaptureAction::Ocr);
            return true;
        }
        if (event->key() == Qt::Key_V) {
            m_toolbar->pasteImage();
            return true;
        }
        if (event->key() == Qt::Key_Y) {
            m_session->redo();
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
    // Digitando, o teclado é da caixa de texto; nenhum atalho vale.
    if (m_session->editingText()) return;
    if (m_session->selectedItem() >= 0) {
        if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
            m_session->removeSelectedItem();
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            m_session->selectItem(-1);
            return;
        }
    }
    if (handleToolKey(event)) return;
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
