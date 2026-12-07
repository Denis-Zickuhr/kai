#pragma once

#include <QColor>
#include <QImage>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QUndoStack>
#include <QVector>

namespace kai::engine {

enum class AnnotationTool {
    Select, Pencil, Line, Arrow, Rect, FilledRect, Ellipse, Marker, Text, Counter, Pixelate, Blur, Invert, Stamp, Picker, Image
};

// Um item desenhado sobre a captura, em coordenadas do canvas. Formas usam o primeiro e o último ponto.
struct Annotation {
    AnnotationTool tool = AnnotationTool::Pencil;
    QVector<QPointF> points;
    QColor color;
    int thickness = 3;
    double opacity = 1.0;
    QString text; // também o nome do carimbo
    QString font; // família do texto; vazio = a do sistema
    int fontSize = 24; // pixels do canvas
    QImage image;      // ferramenta Image: o original, recortado pela moldura ao pintar
    QString frame;     // moldura da imagem (ver imageFrames)

    bool operator==(const Annotation &other) const = default;
    QRectF bounds() const; // dos dois pontos extremos (formas e efeitos)
};

// Molduras de uma imagem colada: o formato do item, que recorta a imagem (cobre a caixa, centrada).
QStringList imageFrames(); // "original", "square", "4:3", "16:9", "9:16", "circle"
// Largura / altura da moldura; `original` usa a proporção da imagem.
double frameAspect(const QString &frame, const QSizeF &original);
// A caixa da imagem com a moldura aplicada: mesma largura e centro, proporção da moldura.
QRectF framedBox(const QRectF &box, const QString &frame, const QSizeF &original);

// A lista do que foi desenhado, com desfazer/refazer.
class AnnotationDocument : public QObject {
    Q_OBJECT

public:
    explicit AnnotationDocument(QObject *parent = nullptr);

    const QVector<Annotation> &items() const { return m_items; }
    void add(const Annotation &item);
    void replace(int index, const Annotation &item);
    void remove(int index);
    void undo();
    void redo();
    bool canUndo() const { return m_stack.canUndo(); }
    bool canRedo() const { return m_stack.canRedo(); }

signals:
    void changed();

private:
    friend class AddAnnotationCommand;
    friend class ReplaceAnnotationCommand;
    friend class RemoveAnnotationCommand;
    QVector<Annotation> m_items;
    QUndoStack m_stack;
};

} // namespace kai::engine
