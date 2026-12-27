#include "ui/layout/zone-rail.h"

#include "ui/layout/view-mime.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"

#include <QApplication>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDrag>
#include <QHelpEvent>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

namespace kai::ui::layout {

namespace tk = kai::utils::tokens;

namespace {
constexpr int kIcon = 20;
constexpr int kSlot = 36;
constexpr int kSep = 9; // o vão (com o traço fino) entre os painéis de células diferentes
constexpr int kPad = 9; // respiro entre a ponta da faixa e o primeiro/último botão
constexpr int kGap = 6; // o vão do divisor entre os cartões: a faixa o repete do lado do conteúdo
} // namespace

ZoneRail::ZoneRail(Edge edge, ViewRegistry *registry, QWidget *parent)
    : QWidget(parent)
    , m_edge(edge)
    , m_registry(registry)
{
    setObjectName(QStringLiteral("zoneRail"));
    setMouseTracking(true);
    if (vertical()) {
        setFixedWidth(kThickness);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
    } else {
        setFixedHeight(kThickness);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
}

QSize ZoneRail::sizeHint() const
{
    const int length = int(m_ids.size()) * kSlot + 2 * kPad + separatorsBefore(int(m_ids.size())) * kSep;
    return vertical() ? QSize(kThickness, length) : QSize(length, kThickness);
}

void ZoneRail::setViews(const QStringList &ids, const QStringList &open, const QList<int> &groups)
{
    m_ids = ids;
    m_open = open;
    m_groups = groups.size() == ids.size() ? groups : QList<int>(ids.size(), 0);
    m_hover = -2;
    updateGeometry();
    update();
}

QRect ZoneRail::bodyRect() const
{
    // A faixa encosta nas bordas da janela; só do lado do conteúdo fica o vão do divisor.
    switch (m_edge) {
    case Edge::Left:
        return rect().adjusted(0, 0, -kGap, 0);
    case Edge::Right:
        return rect().adjusted(kGap, 0, 0, 0);
    case Edge::Top:
        return rect().adjusted(0, 0, 0, -kGap);
    case Edge::Bottom:
        return rect().adjusted(0, kGap, 0, 0);
    }
    return rect();
}

// Quantas mudanças de grupo há entre os `count` primeiros painéis (cada uma ganha um separador).
int ZoneRail::separatorsBefore(int count) const
{
    int total = 0;
    for (int i = 1; i < count && i < m_groups.size(); ++i) {
        total += m_groups.at(i) != m_groups.at(i - 1) ? 1 : 0;
    }
    return total;
}

QRect ZoneRail::slot(int index) const
{
    const int offset = kPad + index * kSlot + separatorsBefore(index + 1) * kSep;
    const QRectF body = bodyRect();
    const int cross = vertical() ? int(body.center().x() - kSlot / 2.0) : int(body.center().y() - kSlot / 2.0);
    return vertical() ? QRect(cross, offset, kSlot, kSlot) : QRect(offset, cross, kSlot, kSlot);
}

int ZoneRail::insertionIndexAt(const QPoint &pos) const
{
    const int along = vertical() ? pos.y() : pos.x();
    for (int i = 0; i < m_ids.size(); ++i) {
        const QRect box = slot(i);
        if (along < (vertical() ? box.center().y() : box.center().x())) {
            return i;
        }
    }
    return int(m_ids.size());
}

QList<QRect> ZoneRail::separatorRects() const
{
    QList<QRect> out;
    for (int i = 1; i < m_ids.size(); ++i) {
        if (m_groups.at(i) != m_groups.at(i - 1)) {
            const QRect before = slot(i - 1);
            const QRect after = slot(i);
            out.append(vertical() ? QRect(before.left(), before.bottom() + 1, before.width(), after.top() - before.bottom() - 1)
                                  : QRect(before.right() + 1, before.top(), after.left() - before.right() - 1, before.height()));
        }
    }
    return out;
}

QRect ZoneRail::iconRect(const QString &id) const
{
    const int index = int(m_ids.indexOf(id));
    return index < 0 ? QRect() : slot(index);
}

int ZoneRail::indexAt(const QPoint &pos) const
{
    for (int i = 0; i < m_ids.size(); ++i) {
        if (slot(i).contains(pos)) {
            return i;
        }
    }
    return -2;
}

void ZoneRail::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    // Reta, de ponta a ponta, com um traço só do lado do conteúdo.
    const QRect body = bodyRect();
    QColor fill(tk::altBg());
    if (tk::effects().translucency) {
        fill.setAlpha(150);
        p.setCompositionMode(QPainter::CompositionMode_Source); // o fundo já pintado atrás não soma
    }
    p.fillRect(body, fill);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setPen(tk::borderless() ? QPen(Qt::NoPen) : QPen(QColor(tk::borderColor()), 1));
    switch (m_edge) {
    case Edge::Left: p.drawLine(body.topRight(), body.bottomRight()); break;
    case Edge::Right: p.drawLine(body.topLeft(), body.bottomLeft()); break;
    case Edge::Top: p.drawLine(body.bottomLeft(), body.bottomRight()); break;
    case Edge::Bottom: p.drawLine(body.topLeft(), body.topRight()); break;
    }
    p.setRenderHint(QPainter::Antialiasing, true);

    const auto drawSlot = [&](const QRect &box, const QString &icon, bool active, bool hover) {
        if (active || hover) {
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(active ? tk::selBg() : tk::hoverBg()));
            p.drawRoundedRect(box.adjusted(2, 2, -2, -2), tk::radiusSm(), tk::radiusSm());
        }
        const QIcon pixmap = LucideIcons::icon(icon, QColor(active ? tk::accent() : tk::mutedFg()), kIcon);
        if (!pixmap.isNull()) {
            pixmap.paint(&p, QRect(box.center().x() - kIcon / 2, box.center().y() - kIcon / 2, kIcon, kIcon));
        }
    };
    for (int i = 0; i < m_ids.size(); ++i) {
        drawSlot(slot(i), m_registry->icon(m_ids.at(i)), m_open.contains(m_ids.at(i)), m_hover == i);
    }
    // O traço fino entre painéis de células diferentes.
    p.setPen(QPen(QColor(tk::borderColor()), 1));
    for (int i = 1; i < m_ids.size(); ++i) {
        if (m_groups.at(i) == m_groups.at(i - 1)) {
            continue;
        }
        const QRect before = slot(i - 1);
        const QRect after = slot(i);
        if (vertical()) {
            const int y = (before.bottom() + after.top()) / 2;
            p.drawLine(before.left() + 6, y, before.right() - 6, y);
        } else {
            const int x = (before.right() + after.left()) / 2;
            p.drawLine(x, before.top() + 6, x, before.bottom() - 6);
        }
    }
}

void ZoneRail::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        m_pressIndex = indexAt(event->pos());
        m_pressPos = event->pos();
    }
    QWidget::mousePressEvent(event);
}

void ZoneRail::startDrag(int index)
{
    const QString id = m_ids.at(index);
    auto *mime = new QMimeData;
    mime->setData(kViewMimeType, id.toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    const QRect box = slot(index);
    QPixmap pixmap(box.size() * devicePixelRatioF());
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    pixmap.fill(Qt::transparent);
    render(&pixmap, QPoint(), QRegion(box));
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(box.width() / 2, box.height() / 2));
    emit dragStarted(id);
    const Qt::DropAction action = drag->exec(Qt::MoveAction);
    emit dragFinished(id, action, QCursor::pos());
}

void ZoneRail::mouseMoveEvent(QMouseEvent *event)
{
    const int hover = indexAt(event->pos());
    if (hover != m_hover) {
        m_hover = hover;
        update();
    }
    if (m_dragEnabled && (event->buttons() & Qt::LeftButton) && m_pressIndex >= 0
        && (event->pos() - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        const int index = m_pressIndex;
        m_pressIndex = -2;
        startDrag(index);
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void ZoneRail::leaveEvent(QEvent *event)
{
    m_hover = -2;
    update();
    QWidget::leaveEvent(event);
}

void ZoneRail::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        const int index = indexAt(event->pos());
        // Só vale como clique se o botão foi apertado no mesmo ícone (um arrasto cancela).
        const bool sameSpot = index == m_pressIndex;
        m_pressIndex = -2;
        if (sameSpot && index >= 0) {
            emit viewClicked(m_ids.at(index));
        }
    }
    QWidget::mouseReleaseEvent(event);
}

void ZoneRail::contextMenuEvent(QContextMenuEvent *event)
{
    const int index = indexAt(event->pos());
    if (index >= 0) {
        emit viewMenuRequested(m_ids.at(index), event->globalPos());
    }
}

bool ZoneRail::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        const int index = indexAt(help->pos());
        if (index >= 0) {
            QToolTip::showText(help->globalPos(), m_registry->title(m_ids.at(index)), this);
        } else {
            QToolTip::hideText();
        }
        return true;
    }
    return QWidget::event(event);
}

} // namespace kai::ui::layout
