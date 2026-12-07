#include "engine/screenshot/annotation-renderer.h"

#include <QFontMetricsF>
#include <QFont>
#include <QLineF>
#include <QPainterPath>
#include <QtMath>

namespace kai::engine {

namespace {

QPainterPath smoothPath(const QVector<QPointF> &points)
{
    QPainterPath path(points.first());
    for (int i = 1; i + 1 < points.size(); ++i) {
        path.quadTo(points.at(i), (points.at(i) + points.at(i + 1)) / 2.0);
    }
    path.lineTo(points.last());
    return path;
}

void paintArrow(QPainter &painter, const Annotation &item)
{
    const QPointF from = item.points.first(), to = item.points.last();
    const QLineF line(from, to);
    if (line.length() < 1) return;
    const double head = qMin(line.length(), 10.0 + item.thickness * 3.0);
    const double angle = std::atan2(from.y() - to.y(), from.x() - to.x());
    const QPointF left = to + QPointF(std::cos(angle - M_PI / 7), std::sin(angle - M_PI / 7)) * head;
    const QPointF right = to + QPointF(std::cos(angle + M_PI / 7), std::sin(angle + M_PI / 7)) * head;
    // A haste para antes da ponta, para a ponta ficar afiada.
    painter.drawLine(from, to + QPointF(std::cos(angle), std::sin(angle)) * head * 0.7);
    painter.setPen(Qt::NoPen);
    painter.setBrush(item.color);
    painter.drawPolygon(QPolygonF({to, left, right}));
}

void paintEffect(QPainter &painter, const Annotation &item, const CanvasSampler &sample)
{
    const QRect rect = item.bounds().toAlignedRect();
    if (rect.width() < 2 || rect.height() < 2 || !sample) return;
    QImage region = sample(rect).convertToFormat(QImage::Format_ARGB32_Premultiplied);
    if (region.isNull()) return;
    const int block = qMax(6, item.thickness * 3);
    const QSize small(qMax(1, region.width() / block), qMax(1, region.height() / block));
    if (item.tool == AnnotationTool::Invert) {
        region.invertPixels();
    } else if (item.tool == AnnotationTool::Pixelate) {
        region = region.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .scaled(region.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    } else {
        for (int pass = 0; pass < 2; ++pass) {
            region = region.scaled(small, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .scaled(region.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    }
    painter.drawImage(rect.topLeft(), region);
}

// Cobre a caixa com a imagem (recorte centrado); a moldura "circle" recorta em elipse.
void paintImage(QPainter &painter, const Annotation &item)
{
    const QRectF box = item.bounds();
    if (item.image.isNull() || box.width() < 1 || box.height() < 1) return;
    const QSizeF source = item.image.size();
    const double boxAspect = box.width() / box.height();
    QSizeF crop = source;
    if (source.width() / source.height() > boxAspect) crop.setWidth(source.height() * boxAspect);
    else crop.setHeight(source.width() / boxAspect);
    const QRectF from(QPointF((source.width() - crop.width()) / 2, (source.height() - crop.height()) / 2), crop);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    if (item.frame == QLatin1String("circle")) {
        QPainterPath clip;
        clip.addEllipse(box);
        painter.setClipPath(clip);
    }
    painter.drawImage(box, item.image, from);
}

} // namespace

QFont textFont(const Annotation &item)
{
    QFont font;
    if (!item.font.isEmpty()) font.setFamily(item.font);
    font.setPixelSize(qMax(6, item.fontSize));
    return font;
}

QRectF textBounds(const Annotation &item)
{
    if (item.points.isEmpty()) return {};
    return QFontMetricsF(textFont(item))
        .boundingRect(QRectF(item.points.first(), QSizeF(100000, 100000)), Qt::AlignLeft | Qt::AlignTop,
                      item.text.isEmpty() ? QStringLiteral(" ") : item.text);
}

void renderAnnotations(QPainter &painter, const QVector<Annotation> &items, const CanvasSampler &sample,
                       const StampPainter &stamp)
{
    int counter = 0;
    for (const Annotation &item : items) {
        if (item.points.isEmpty()) continue;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setOpacity(item.opacity);
        // Anotação é conteúdo da imagem, não chrome: cantos e pontas retos/arredondados fixos, sem o raio do tema.
        painter.setPen(QPen(item.color, item.thickness, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        switch (item.tool) {
        case AnnotationTool::Pencil:
            painter.drawPath(smoothPath(item.points));
            break;
        case AnnotationTool::Marker: {
            painter.setOpacity(item.opacity * 0.35);
            painter.setPen(QPen(item.color, item.thickness * 5, Qt::SolidLine, Qt::FlatCap, Qt::RoundJoin));
            painter.drawPath(smoothPath(item.points));
            break;
        }
        case AnnotationTool::Line:
            painter.drawLine(item.points.first(), item.points.last());
            break;
        case AnnotationTool::Arrow:
            paintArrow(painter, item);
            break;
        case AnnotationTool::Rect:
            painter.setPen(QPen(item.color, item.thickness, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
            painter.drawRect(item.bounds());
            break;
        case AnnotationTool::FilledRect:
            painter.fillRect(item.bounds(), item.color);
            break;
        case AnnotationTool::Ellipse:
            painter.drawEllipse(item.bounds());
            break;
        case AnnotationTool::Text: {
            painter.setFont(textFont(item));
            painter.drawText(QRectF(item.points.first(), QSizeF(100000, 100000)), Qt::AlignLeft | Qt::AlignTop,
                             item.text);
            break;
        }
        case AnnotationTool::Counter: {
            const double radius = 10 + item.thickness * 2;
            painter.setPen(Qt::NoPen);
            painter.setBrush(item.color);
            painter.drawEllipse(item.points.first(), radius, radius);
            QFont font = painter.font();
            font.setPixelSize(qRound(radius * 1.1));
            font.setBold(true);
            painter.setFont(font);
            painter.setPen(qGray(item.color.rgb()) > 150 ? Qt::black : Qt::white);
            painter.drawText(QRectF(item.points.first() - QPointF(radius, radius), QSizeF(radius * 2, radius * 2)),
                             Qt::AlignCenter, QString::number(++counter));
            break;
        }
        case AnnotationTool::Pixelate:
        case AnnotationTool::Blur:
        case AnnotationTool::Invert:
            paintEffect(painter, item, sample);
            break;
        case AnnotationTool::Stamp:
            if (stamp) stamp(painter, item.text, item.color, item.bounds());
            break;
        case AnnotationTool::Image:
            paintImage(painter, item);
            break;
        case AnnotationTool::Select:
        case AnnotationTool::Picker:
            break;
        }
        painter.restore();
    }
}

} // namespace kai::engine
