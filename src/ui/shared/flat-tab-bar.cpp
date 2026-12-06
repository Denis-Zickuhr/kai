#include "ui/shared/flat-tab-bar.h"

#include "utils/design-tokens.h"

#include <QCursor>
#include <QFontMetrics>
#include <QPainter>

namespace kai::ui {
namespace tk = kai::utils::tokens;

namespace {
constexpr int kMaxTextWidth = 150;
constexpr int kUnderline = 2;
constexpr int kIconSize = 16;
constexpr int kMinRowHeight = 30;

QFont tabFont(const QFont &base)
{
    QFont font = base;
    font.setPointSizeF(tk::fontSizePt());
    font.setWeight(QFont::Medium);
    return font;
}
} // namespace

FlatTabBar::FlatTabBar(QWidget *parent)
    : QTabBar(parent)
{
    setIconSize(QSize(kIconSize, kIconSize));
}

bool FlatTabBar::isSide() const
{
    const Shape s = shape();
    return s == RoundedWest || s == RoundedEast || s == TriangularWest || s == TriangularEast;
}

QSize FlatTabBar::tabSizeHint(int index) const
{
    if (!isSide()) {
        return QTabBar::tabSizeHint(index);
    }
    const QFontMetrics metrics(tabFont(font()));
    const int text = qMin(kMaxTextWidth, metrics.horizontalAdvance(tabText(index)));
    const int icon = tabIcon(index).isNull() ? 0 : kIconSize + tk::space(2);
    return QSize(tk::space(3) * 2 + kUnderline + icon + text, qMax(kMinRowHeight, metrics.height() + tk::space(4)));
}

void FlatTabBar::paintEvent(QPaintEvent *event)
{
    if (!isSide()) {
        QTabBar::paintEvent(event);
        return;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setFont(tabFont(font()));
    const bool west = shape() == RoundedWest || shape() == TriangularWest;
    const QPoint cursor = mapFromGlobal(QCursor::pos());
    for (int i = 0; i < count(); ++i) {
        const QRect rect = tabRect(i);
        if (!rect.isValid() || !rect.intersects(event->rect())) {
            continue;
        }
        const bool selected = i == currentIndex();
        const bool hovered = !selected && rect.contains(cursor) && underMouse();
        const QColor color(selected || hovered ? tk::fg() : tk::tabInactiveFg());
        if (selected) {
            const int x = west ? rect.right() + 1 - kUnderline : rect.left();
            painter.fillRect(QRect(x, rect.top(), kUnderline, rect.height()), QColor(tk::accent()));
        }
        QRect area = rect.adjusted(tk::space(3), 0, -tk::space(3), 0);
        if (west) {
            area.setRight(area.right() - kUnderline);
        } else {
            area.setLeft(area.left() + kUnderline);
        }
        const QIcon icon = tabIcon(i);
        if (!icon.isNull()) {
            const QPixmap pixmap = icon.pixmap(iconSize(), isTabEnabled(i) ? QIcon::Normal : QIcon::Disabled,
                                               selected ? QIcon::On : QIcon::Off);
            painter.drawPixmap(QRect(QPoint(area.left(), area.center().y() - kIconSize / 2 + 1), iconSize()), pixmap);
            area.setLeft(area.left() + kIconSize + tk::space(2));
        }
        painter.setPen(color);
        painter.drawText(area, Qt::AlignVCenter | Qt::AlignLeft,
                         painter.fontMetrics().elidedText(tabText(i), Qt::ElideRight, area.width()));
    }
}

FlatTabWidget::FlatTabWidget(QWidget *parent)
    : QTabWidget(parent)
{
    setTabBar(new FlatTabBar(this));
}

} // namespace kai::ui
