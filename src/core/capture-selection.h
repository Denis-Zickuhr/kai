#pragma once

#include <QPoint>
#include <QRect>

namespace kai::core {

// A região escolhida, em coordenadas do canvas (pixels físicos): criar, mover, redimensionar pelas 8 alças e pelo
// teclado, sempre dentro do canvas. Puro.
class CaptureSelection {
public:
    enum class Handle { None, TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left, Inside };

    explicit CaptureSelection(const QRect &canvas = QRect()) : m_canvas(canvas) {}

    void setCanvas(const QRect &canvas) { m_canvas = canvas; }
    bool isEmpty() const { return m_rect.isEmpty(); }
    QRect rect() const { return m_rect; }
    void setRect(const QRect &rect);
    void clear() { m_rect = QRect(); }

    // `tolerance`: meio lado da alça, em pixels do canvas.
    Handle hitTest(const QPoint &point, int tolerance) const;

    // Arrasto: press() decide entre criar, mover ou redimensionar; drag() aplica; Shift mantém quadrado.
    void press(const QPoint &point, int tolerance);
    void drag(const QPoint &point, bool keepSquare = false);
    void release();
    Handle activeHandle() const { return m_active; }

    void move(int dx, int dy);   // setas
    void resize(int dx, int dy); // Shift+setas: a borda direita / inferior

private:
    QRect fromCorners(QPoint a, QPoint b) const;

    QRect m_canvas;
    QRect m_rect;
    Handle m_active = Handle::None;
    bool m_creating = false;
    QPoint m_anchor; // o canto fixo (ou o ponto inicial do movimento)
    QRect m_start;
};

} // namespace kai::core
