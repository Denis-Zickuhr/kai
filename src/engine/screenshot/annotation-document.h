#pragma once

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QUndoStack>
#include <QVector>

namespace kai::engine {

enum class AnnotationTool {
    Select, Pencil, Line, Arrow, Rect, FilledRect, Ellipse, Marker, Text, Counter, Pixelate, Blur, Invert, Stamp, Picker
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

    bool operator==(const Annotation &other) const = default;
    QRectF bounds() const; // dos dois pontos extremos (formas e efeitos)
};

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
