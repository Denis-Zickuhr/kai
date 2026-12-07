#include "engine/screenshot/annotation-document.h"

#include <QRectF>
#include <QUndoCommand>

namespace kai::engine {

QRectF Annotation::bounds() const
{
    if (points.isEmpty()) return {};
    return QRectF(points.first(), points.last()).normalized();
}

QStringList imageFrames()
{
    return {QStringLiteral("original"), QStringLiteral("square"), QStringLiteral("4:3"), QStringLiteral("16:9"),
            QStringLiteral("9:16"), QStringLiteral("circle")};
}

double frameAspect(const QString &frame, const QSizeF &original)
{
    if (frame == QLatin1String("square") || frame == QLatin1String("circle")) return 1.0;
    if (frame == QLatin1String("4:3")) return 4.0 / 3.0;
    if (frame == QLatin1String("16:9")) return 16.0 / 9.0;
    if (frame == QLatin1String("9:16")) return 9.0 / 16.0;
    return original.height() > 0 ? original.width() / original.height() : 1.0;
}

QRectF framedBox(const QRectF &box, const QString &frame, const QSizeF &original)
{
    const double width = qMax(1.0, box.width());
    const QSizeF size(width, width / frameAspect(frame, original));
    return QRectF(box.center() - QPointF(size.width() / 2, size.height() / 2), size);
}

class AddAnnotationCommand : public QUndoCommand {
public:
    AddAnnotationCommand(AnnotationDocument *document, const Annotation &item) : m_document(document), m_item(item) {}
    void redo() override
    {
        m_document->m_items.append(m_item);
        emit m_document->changed();
    }
    void undo() override
    {
        m_document->m_items.removeLast();
        emit m_document->changed();
    }

private:
    AnnotationDocument *m_document;
    Annotation m_item;
};

class ReplaceAnnotationCommand : public QUndoCommand {
public:
    ReplaceAnnotationCommand(AnnotationDocument *document, int index, const Annotation &item)
        : m_document(document), m_index(index), m_before(document->m_items.at(index)), m_after(item) {}
    void redo() override { set(m_after); }
    void undo() override { set(m_before); }

private:
    void set(const Annotation &item)
    {
        m_document->m_items[m_index] = item;
        emit m_document->changed();
    }
    AnnotationDocument *m_document;
    int m_index;
    Annotation m_before, m_after;
};

class RemoveAnnotationCommand : public QUndoCommand {
public:
    RemoveAnnotationCommand(AnnotationDocument *document, int index)
        : m_document(document), m_index(index), m_item(document->m_items.at(index)) {}
    void redo() override
    {
        m_document->m_items.removeAt(m_index);
        emit m_document->changed();
    }
    void undo() override
    {
        m_document->m_items.insert(m_index, m_item);
        emit m_document->changed();
    }

private:
    AnnotationDocument *m_document;
    int m_index;
    Annotation m_item;
};

AnnotationDocument::AnnotationDocument(QObject *parent) : QObject(parent) {}

void AnnotationDocument::add(const Annotation &item)
{
    m_stack.push(new AddAnnotationCommand(this, item));
}

void AnnotationDocument::replace(int index, const Annotation &item)
{
    if (index < 0 || index >= m_items.size() || m_items.at(index) == item) return;
    m_stack.push(new ReplaceAnnotationCommand(this, index, item));
}

void AnnotationDocument::remove(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    m_stack.push(new RemoveAnnotationCommand(this, index));
}

void AnnotationDocument::undo() { m_stack.undo(); }
void AnnotationDocument::redo() { m_stack.redo(); }

} // namespace kai::engine
