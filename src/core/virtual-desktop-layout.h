#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>

#include <optional>

namespace kai::core {

// Uma tela capturada. `physicalSize` é o tamanho REAL da imagem; `nativeOrigin` vem da API do sistema (Windows).
struct ScreenInfo {
    QString name;
    QRect logicalGeometry;
    double devicePixelRatio = 1.0;
    QSize physicalSize;
    std::optional<QPoint> nativeOrigin;
};

// O "canvas" de uma captura, em pixels físicos, começando em (0,0). Toda seleção e anotação vive nele.
class VirtualDesktopLayout {
public:
    explicit VirtualDesktopLayout(const QVector<ScreenInfo> &screens = {});

    int count() const { return static_cast<int>(m_screens.size()); }
    const ScreenInfo &screen(int index) const { return m_screens.at(index); }
    QRect physicalRect(int index) const { return m_rects.at(index); } // no canvas
    QRect canvas() const { return m_canvas; }
    // Origem física (antes de normalizar) do canto do canvas.
    QPoint offset() const { return m_offset; }
    // "native", "unscaled" ou "scaled": qual convenção de origem foi usada (para o log).
    QString originConvention() const { return m_convention; }

    int screenAt(const QPoint &canvasPoint) const; // -1 num buraco
    // Entre o canvas e as coordenadas lógicas LOCAIS do widget que cobre a tela.
    QPointF canvasToLocal(int index, const QPointF &canvasPoint) const;
    QPointF localToCanvas(int index, const QPointF &localPoint) const;
    double scale(int index) const; // pixels físicos por unidade lógica

private:
    QVector<ScreenInfo> m_screens;
    QVector<QRect> m_rects;
    QRect m_canvas;
    QPoint m_offset;
    QString m_convention;
};

} // namespace kai::core
