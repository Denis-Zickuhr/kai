#include "ui/shared/paged-dialog/page-tree.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>

#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {
constexpr int kIndent = 18;
constexpr int kRowHeight = 28;
constexpr int kIconSize = 14;
} // namespace

QString foldSearchText(const QString &text)
{
    const QString decomposed = text.normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    for (const QChar c : decomposed) {
        if (c.category() != QChar::Mark_NonSpacing && c != QLatin1Char('&')) {
            out.append(c.toLower());
        }
    }
    return out;
}

QStringList searchTerms(const QString &query)
{
    return foldSearchText(query).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

bool containsWordPrefix(const QString &folded, const QString &term)
{
    for (qsizetype at = folded.indexOf(term); at >= 0; at = folded.indexOf(term, at + 1)) {
        if (at == 0 || !folded.at(at - 1).isLetterOrNumber() || !term.at(0).isLetterOrNumber()) {
            return true;
        }
    }
    return false;
}

void PageFilterModel::setMatches(const QSet<QString> &pageIds)
{
    m_matches = pageIds;
    m_active = true;
    refilter();
}

void PageFilterModel::clearFilter()
{
    m_matches.clear();
    m_active = false;
    refilter();
}

void PageFilterModel::refilter()
{
    invalidate();
}

bool PageFilterModel::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    if (!m_active) {
        return true;
    }
    const QModelIndex index = sourceModel()->index(row, 0, parent);
    // Grupo só aparece se algum filho passar (filtro recursivo).
    return !index.data(page_tree::kGroupRole).toBool() && m_matches.contains(index.data(page_tree::kIdRole).toString());
}

PageTree::PageTree(QWidget *parent)
    : QTreeView(parent)
{
    setObjectName(QStringLiteral("pageTree"));
    setHeaderHidden(true);
    setFrameShape(QFrame::NoFrame);
    setIndentation(kIndent);
    setRootIsDecorated(true);
    setExpandsOnDoubleClick(false);
    setEditTriggers(QAbstractItemView::NoEditTriggers);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setSelectionBehavior(QAbstractItemView::SelectRows);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setUniformRowHeights(true);
}

void PageTree::drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const
{
    const QRect row(0, option.rect.y(), viewport()->width(), option.rect.height());
    const bool selected = selectionModel() && selectionModel()->isSelected(index);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (selected) {
        const QRectF box = QRectF(row).adjusted(4, 1, -4, -1);
        const qreal radius = qMin<qreal>(tk::radiusSm(), box.height() / 2);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(hasFocus() ? tk::selBg() : tk::hoverBg()));
        painter->drawRoundedRect(box, radius, radius);
    }

    const QRect item = visualRect(index);
    const bool group = index.data(page_tree::kGroupRole).toBool();
    if (model()->hasChildren(index)) {
        const QRect arrow(item.left() - kIndent + (kIndent - kIconSize) / 2,
                          item.center().y() - kIconSize / 2, kIconSize, kIconSize);
        LucideIcons::icon(isExpanded(index) ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right"),
                          QColor(tk::mutedFg()), kIconSize)
            .paint(painter, arrow);
    }

    QRect textRect = item.adjusted(2, 0, -10, 0);
    textRect.setRight(row.right() - 10);
    if (index.data(page_tree::kProjectRole).toBool()) {
        const QRect mark(textRect.right() - kIconSize, item.center().y() - kIconSize / 2, kIconSize, kIconSize);
        LucideIcons::icon(QStringLiteral("folder-git-2"), QColor(tk::mutedFg()), kIconSize).paint(painter, mark);
        textRect.setRight(mark.left() - 4);
    }
    QFont font = painter->font();
    font.setWeight(group ? QFont::DemiBold : QFont::Normal);
    painter->setFont(font);
    painter->setPen(QColor(tk::fg()));
    painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft,
                      QFontMetrics(font).elidedText(index.data().toString(), Qt::ElideRight, textRect.width()));
    painter->restore();
}

void PageTree::keyPressEvent(QKeyEvent *event)
{
    const QModelIndex current = currentIndex();
    if (current.isValid() && event->modifiers() == Qt::NoModifier) {
        switch (event->key()) {
        case Qt::Key_Right:
            if (model()->hasChildren(current)) {
                if (!isExpanded(current)) {
                    expand(current);
                } else {
                    setCurrentIndex(model()->index(0, 0, current));
                }
            }
            return;
        case Qt::Key_Left:
            if (model()->hasChildren(current) && isExpanded(current)) {
                collapse(current);
            } else if (current.parent().isValid()) {
                setCurrentIndex(current.parent());
            }
            return;
        case Qt::Key_Up:
        case Qt::Key_Down: {
            const bool down = event->key() == Qt::Key_Down;
            QModelIndex next = down ? indexBelow(current) : indexAbove(current);
            // Um grupo aberto não tem página: a navegação passa por ele.
            while (next.isValid() && next.data(page_tree::kGroupRole).toBool() && isExpanded(next)) {
                next = down ? indexBelow(next) : indexAbove(next);
            }
            if (next.isValid()) {
                setCurrentIndex(next);
            }
            return;
        }
        default:
            break;
        }
    }
    QTreeView::keyPressEvent(event); // inclui a busca por digitação
}

void PageTree::mouseReleaseEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->position().toPoint());
    QTreeView::mouseReleaseEvent(event);
    // Só o clique no nome: a área da seta apenas abre/fecha.
    if (event->button() == Qt::LeftButton && index.isValid() && index.data(page_tree::kGroupRole).toBool()
        && event->position().x() >= visualRect(index).left()) {
        emit groupClicked(index);
    }
}

void PageTree::focusInEvent(QFocusEvent *event)
{
    QTreeView::focusInEvent(event);
    viewport()->update();
}

void PageTree::focusOutEvent(QFocusEvent *event)
{
    QTreeView::focusOutEvent(event);
    viewport()->update();
}

} // namespace kai::ui
