#include "core/capture-selection.h"

#include <algorithm>
#include <cstdlib>

namespace kai::core {

namespace {

// Retângulos aqui são [x, x+w): o canto oposto é exclusivo, para o tamanho ser exatamente a diferença.
int rightOf(const QRect &r) { return r.x() + r.width(); }
int bottomOf(const QRect &r) { return r.y() + r.height(); }

} // namespace

QRect CaptureSelection::fromCorners(QPoint a, QPoint b) const
{
    const auto clampX = [this](int x) { return std::clamp(x, m_canvas.x(), rightOf(m_canvas)); };
    const auto clampY = [this](int y) { return std::clamp(y, m_canvas.y(), bottomOf(m_canvas)); };
    const int x1 = clampX(std::min(a.x(), b.x()));
    const int x2 = clampX(std::max(a.x(), b.x()));
    const int y1 = clampY(std::min(a.y(), b.y()));
    const int y2 = clampY(std::max(a.y(), b.y()));
    return QRect(x1, y1, std::max(1, x2 - x1), std::max(1, y2 - y1)).intersected(m_canvas);
}

void CaptureSelection::setRect(const QRect &rect)
{
    m_rect = rect.normalized().intersected(m_canvas);
}

CaptureSelection::Handle CaptureSelection::hitTest(const QPoint &p, int tolerance) const
{
    if (m_rect.isEmpty()) return Handle::None;
    const int left = m_rect.x(), right = rightOf(m_rect), top = m_rect.y(), bottom = bottomOf(m_rect);
    const int cx = left + m_rect.width() / 2, cy = top + m_rect.height() / 2;
    const auto near = [&](int x, int y) { return std::abs(p.x() - x) <= tolerance && std::abs(p.y() - y) <= tolerance; };
    if (near(left, top)) return Handle::TopLeft;
    if (near(right, top)) return Handle::TopRight;
    if (near(right, bottom)) return Handle::BottomRight;
    if (near(left, bottom)) return Handle::BottomLeft;
    if (near(cx, top)) return Handle::Top;
    if (near(right, cy)) return Handle::Right;
    if (near(cx, bottom)) return Handle::Bottom;
    if (near(left, cy)) return Handle::Left;
    return m_rect.contains(p) ? Handle::Inside : Handle::None;
}

void CaptureSelection::press(const QPoint &point, int tolerance)
{
    m_active = hitTest(point, tolerance);
    m_start = m_rect;
    m_creating = m_active == Handle::None;
    const int left = m_rect.x(), right = rightOf(m_rect), top = m_rect.y(), bottom = bottomOf(m_rect);
    switch (m_active) {
    case Handle::None: m_anchor = point; m_rect = QRect(); break;
    case Handle::Inside: m_anchor = point; break;
    case Handle::TopLeft: m_anchor = QPoint(right, bottom); break;
    case Handle::TopRight: m_anchor = QPoint(left, bottom); break;
    case Handle::BottomRight: m_anchor = QPoint(left, top); break;
    case Handle::BottomLeft: m_anchor = QPoint(right, top); break;
    case Handle::Top: m_anchor = QPoint(left, bottom); break;
    case Handle::Bottom: m_anchor = QPoint(left, top); break;
    case Handle::Left: m_anchor = QPoint(right, top); break;
    case Handle::Right: m_anchor = QPoint(left, top); break;
    }
}

void CaptureSelection::drag(const QPoint &point, bool keepSquare)
{
    if (m_active == Handle::Inside) {
        m_rect = m_start;
        move(point.x() - m_anchor.x(), point.y() - m_anchor.y());
        return;
    }
    if (!m_creating && m_active == Handle::None) return;
    QPoint corner = point;
    // Alças do meio mexem num eixo só.
    if (m_active == Handle::Top || m_active == Handle::Bottom) corner.setX(rightOf(m_start));
    if (m_active == Handle::Left || m_active == Handle::Right) corner.setY(bottomOf(m_start));
    if (keepSquare) {
        const int side = std::max(std::abs(corner.x() - m_anchor.x()), std::abs(corner.y() - m_anchor.y()));
        corner = m_anchor + QPoint(corner.x() < m_anchor.x() ? -side : side, corner.y() < m_anchor.y() ? -side : side);
    }
    // Um clique sem arrasto não cria seleção.
    if (m_creating && std::abs(corner.x() - m_anchor.x()) < 2 && std::abs(corner.y() - m_anchor.y()) < 2) return;
    m_rect = fromCorners(m_anchor, corner);
}

void CaptureSelection::release()
{
    m_active = Handle::None;
    m_creating = false;
}

void CaptureSelection::move(int dx, int dy)
{
    if (m_rect.isEmpty()) return;
    const int x = std::clamp(m_rect.x() + dx, m_canvas.x(), rightOf(m_canvas) - m_rect.width());
    const int y = std::clamp(m_rect.y() + dy, m_canvas.y(), bottomOf(m_canvas) - m_rect.height());
    m_rect.moveTo(x, y);
}

void CaptureSelection::resize(int dx, int dy)
{
    if (m_rect.isEmpty()) return;
    m_rect.setWidth(std::clamp(m_rect.width() + dx, 1, rightOf(m_canvas) - m_rect.x()));
    m_rect.setHeight(std::clamp(m_rect.height() + dy, 1, bottomOf(m_canvas) - m_rect.y()));
}

} // namespace kai::core
