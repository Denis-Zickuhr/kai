#include "engine/screenshot/annotation-document.h"

#include <QRectF>
#include <QUndoCommand>

namespace kai::engine {

QRectF Annotation::bounds() const
{
    if (points.isEmpty()) return {};
    return QRectF(points.first(), points.last()).normalized();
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

AnnotationDocument::AnnotationDocument(QObject *parent) : QObject(parent) {}

void AnnotationDocument::add(const Annotation &item)
{
    m_stack.push(new AddAnnotationCommand(this, item));
}

void AnnotationDocument::undo() { m_stack.undo(); }
void AnnotationDocument::redo() { m_stack.redo(); }

} // namespace kai::engine
