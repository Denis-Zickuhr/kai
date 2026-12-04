#pragma once

#include <QImage>
#include <QPainter>
#include <QRect>

#include <functional>

#include "engine/screenshot/annotation-document.h"

namespace kai::engine {

// Os pixels ORIGINAIS de uma região do canvas (para pixelar, desfocar, inverter).
using CanvasSampler = std::function<QImage(const QRect &canvasRect)>;

// Pinta as anotações num painter em coordenadas do canvas: o mesmo código na tela e no arquivo. Os contadores são
// numerados pela ordem (desfazer renumera).
// Pinta um carimbo (os ícones vivem na interface, por isso vêm de fora).
using StampPainter = std::function<void(QPainter &, const QString &name, const QColor &, const QRectF &)>;

void renderAnnotations(QPainter &painter, const QVector<Annotation> &items, const CanvasSampler &sample,
                       const StampPainter &stamp = {});

} // namespace kai::engine
