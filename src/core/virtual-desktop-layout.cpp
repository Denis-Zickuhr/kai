#include "core/virtual-desktop-layout.h"

#include <QRectF>

#include <algorithm>

namespace kai::core {

namespace {

// Pares que se encostam (borda com borda) no layout.
bool touches(const QRect &a, const QRect &b)
{
    const bool horizontal = (a.x() + a.width() == b.x() || b.x() + b.width() == a.x())
        && a.y() < b.y() + b.height() && b.y() < a.y() + a.height();
    const bool vertical = (a.y() + a.height() == b.y() || b.y() + b.height() == a.y())
        && a.x() < b.x() + b.width() && b.x() < a.x() + a.width();
    return horizontal || vertical;
}

// Quanto uma convenção "estraga": sobreposição pesa muito mais que uma adjacência perdida.
int penalty(const QVector<QRect> &rects, const QVector<ScreenInfo> &screens)
{
    int score = 0;
    for (int i = 0; i < rects.size(); ++i) {
        for (int j = i + 1; j < rects.size(); ++j) {
            if (rects[i].intersects(rects[j])) score += 100;
            if (touches(screens[i].logicalGeometry, screens[j].logicalGeometry) && !touches(rects[i], rects[j])) {
                score += 1;
            }
        }
    }
    return score;
}

} // namespace

VirtualDesktopLayout::VirtualDesktopLayout(const QVector<ScreenInfo> &screens) : m_screens(screens)
{
    if (m_screens.isEmpty()) return;
    for (ScreenInfo &s : m_screens) {
        if (!s.physicalSize.isValid() || s.physicalSize.isEmpty()) s.physicalSize = s.logicalGeometry.size() * s.devicePixelRatio;
    }
    const bool native = std::all_of(m_screens.cbegin(), m_screens.cend(),
                                    [](const ScreenInfo &s) { return s.nativeOrigin.has_value(); });
    QVector<QRect> unscaled, scaled;
    for (const ScreenInfo &s : std::as_const(m_screens)) {
        unscaled << QRect(native ? *s.nativeOrigin : s.logicalGeometry.topLeft(), s.physicalSize);
        scaled << QRect(QPoint(qRound(s.logicalGeometry.x() * s.devicePixelRatio),
                               qRound(s.logicalGeometry.y() * s.devicePixelRatio)),
                        s.physicalSize);
    }
    if (native) {
        m_rects = unscaled;
        m_convention = QStringLiteral("native");
    } else if (penalty(scaled, m_screens) < penalty(unscaled, m_screens)) {
        m_rects = scaled;
        m_convention = QStringLiteral("scaled");
    } else {
        m_rects = unscaled;
        m_convention = QStringLiteral("unscaled");
    }
    QRect bounds = m_rects.first();
    for (const QRect &r : std::as_const(m_rects)) bounds = bounds.united(r);
    m_offset = bounds.topLeft();
    for (QRect &r : m_rects) r.translate(-m_offset);
    m_canvas = QRect(QPoint(0, 0), bounds.size());
}

int VirtualDesktopLayout::screenAt(const QPoint &canvasPoint) const
{
    for (int i = 0; i < m_rects.size(); ++i) {
        if (m_rects[i].contains(canvasPoint)) return i;
    }
    return -1;
}

double VirtualDesktopLayout::scale(int index) const
{
    const int logical = m_screens.at(index).logicalGeometry.width();
    return logical > 0 ? double(m_rects.at(index).width()) / logical : 1.0;
}

QPointF VirtualDesktopLayout::canvasToLocal(int index, const QPointF &canvasPoint) const
{
    return (canvasPoint - QPointF(m_rects.at(index).topLeft())) / scale(index);
}

QPointF VirtualDesktopLayout::localToCanvas(int index, const QPointF &localPoint) const
{
    return localPoint * scale(index) + QPointF(m_rects.at(index).topLeft());
}

} // namespace kai::core
