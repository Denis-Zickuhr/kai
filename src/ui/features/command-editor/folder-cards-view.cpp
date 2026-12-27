#include "ui/features/command-editor/folder-cards-view.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QTextLayout>

#include "utils/design-tokens.h"

namespace kai::ui {

namespace tk = kai::utils::tokens;

namespace {

constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kHiddenRole = Qt::UserRole + 2;
constexpr int kRunningRole = Qt::UserRole + 3;
constexpr int kDriftRole = Qt::UserRole + 4;
constexpr int kDraftRole = Qt::UserRole + 5;
constexpr int kFileRole = Qt::UserRole + 6;
constexpr int kBadgeRole = Qt::UserRole + 7;
constexpr int kBadgeColorRole = Qt::UserRole + 8;
constexpr int kFailedRole = Qt::UserRole + 9;

constexpr int kFolderWidth = 60;
constexpr int kFolderHeight = 46;
constexpr int kInnerIcon = 24;
constexpr int kCardWidth = 134;
constexpr int kNameLines = 2;

class CardDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return QSize(kCardWidth, kFolderHeight + option.fontMetrics.height() * kNameLines + tk::space(2) * 3);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        const QRectF card = QRectF(option.rect).adjusted(1, 1, -1, -1);
        const bool selected = option.state & QStyle::State_Selected;
        if (selected || (option.state & QStyle::State_MouseOver)) {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(selected ? tk::selBg() : tk::hoverBg()));
            painter->drawRoundedRect(card, tk::radiusMd(), tk::radiusMd());
        }

        const QRectF folder(card.center().x() - kFolderWidth / 2.0, card.top() + tk::space(2), kFolderWidth,
                            kFolderHeight);
        const bool file = index.data(kFileRole).toBool();
        const QIcon icon = index.data(Qt::DecorationRole).value<QIcon>();
        if (file && !icon.isNull()) {
            if (index.data(kHiddenRole).toBool()) {
                painter->setOpacity(0.45);
            }
            icon.paint(painter, QRect(qRound(folder.center().x() - kCardIconSize / 2.0),
                                      qRound(folder.center().y() - kCardIconSize / 2.0), kCardIconSize, kCardIconSize));
            painter->setOpacity(1.0);
        } else if (file) {
            paintSheet(painter, folder, index.data(kHiddenRole).toBool());
        } else {
            paintFolder(painter, folder, index.data(kHiddenRole).toBool());
        }

        if (!file && !icon.isNull()) {
            const QRect target(qRound(folder.center().x() - kInnerIcon / 2.0),
                               qRound(folder.center().y() - kInnerIcon / 2.0) + 3, kInnerIcon, kInnerIcon);
            icon.paint(painter, target);
        }

        const auto dot = [painter](const QPointF &center, const QString &color) {
            painter->setPen(QPen(QColor(tk::bg()), 1.5));
            painter->setBrush(QColor(color));
            painter->drawEllipse(center, 5.0, 5.0);
        };
        const QString badge = index.data(kBadgeRole).toString();
        if (!badge.isEmpty()) {
            paintBadge(painter, folder, badge, index.data(kBadgeColorRole).value<QColor>(), option.font);
        }
        if (index.data(kFailedRole).toBool()) {
            dot(folder.topRight() + QPointF(-8, 6), tk::errorFg());
        }
        if (index.data(kRunningRole).toBool()) {
            dot(folder.topRight() + QPointF(-2, 8), tk::successFg());
        }
        if (index.data(kDriftRole).toBool()) {
            dot(folder.topLeft() + QPointF(2, 8), tk::warningFg());
        }
        if (index.data(kDraftRole).toBool()) {
            dot(folder.bottomRight() + QPointF(-2, -2), tk::accent());
        }

        painter->setPen(QColor(index.data(kHiddenRole).toBool() ? tk::mutedFg() : tk::fg()));
        painter->setFont(option.font);
        const QRectF name(card.left() + tk::space(1), folder.bottom() + tk::space(2),
                          card.width() - 2 * tk::space(1), option.fontMetrics.height() * kNameLines);
        paintName(painter, name, index.data(Qt::DisplayRole).toString(), option.fontMetrics);
        painter->restore();
    }

private:
    static void paintFolder(QPainter *painter, const QRectF &r, bool dimmed)
    {
        const qreal radius = qMin<qreal>(tk::radiusSm(), 8.0);
        QColor back(tk::accent());
        back.setAlpha(dimmed ? 40 : 110);
        QColor front(tk::accent());
        front.setAlpha(dimmed ? 20 : 55);
        QColor edge(tk::accent());
        edge.setAlpha(dimmed ? 90 : 200);

        QPainterPath flap;
        flap.addRoundedRect(QRectF(r.left(), r.top(), r.width() * 0.44, 14), radius, radius);
        QPainterPath sheet;
        sheet.addRoundedRect(r.adjusted(0, 6, 0, 0), radius, radius);
        painter->setPen(Qt::NoPen);
        painter->setBrush(back);
        painter->drawPath(flap.united(sheet));

        painter->setPen(QPen(edge, 1.2));
        painter->setBrush(front);
        painter->drawRoundedRect(r.adjusted(0.5, 12, -0.5, -0.5), radius, radius);
    }

    // A folha de um item: retângulo com o canto dobrado.
    static void paintSheet(QPainter *painter, const QRectF &area, bool dimmed)
    {
        const qreal radius = qMin<qreal>(tk::radiusSm(), 8.0);
        const QRectF r(area.center().x() - 19, area.top(), 38, area.height());
        constexpr qreal fold = 11;
        QPainterPath page;
        page.moveTo(r.left() + radius, r.top());
        page.lineTo(r.right() - fold, r.top());
        page.lineTo(r.right(), r.top() + fold);
        page.lineTo(r.right(), r.bottom() - radius);
        page.quadTo(r.bottomRight(), QPointF(r.right() - radius, r.bottom()));
        page.lineTo(r.left() + radius, r.bottom());
        page.quadTo(r.bottomLeft(), QPointF(r.left(), r.bottom() - radius));
        page.lineTo(r.left(), r.top() + radius);
        page.quadTo(r.topLeft(), QPointF(r.left() + radius, r.top()));
        QColor fill(tk::fg());
        fill.setAlpha(dimmed ? 8 : 18);
        QColor edge(tk::mutedFg());
        edge.setAlpha(dimmed ? 80 : 170);
        painter->setPen(QPen(edge, 1.2));
        painter->setBrush(fill);
        painter->drawPath(page);
        painter->drawPolyline(QPolygonF({QPointF(r.right() - fold, r.top()), QPointF(r.right() - fold, r.top() + fold),
                                         QPointF(r.right(), r.top() + fold)}));
    }

    static void paintBadge(QPainter *painter, const QRectF &area, const QString &text, const QColor &color,
                           QFont font)
    {
        font.setBold(true);
        font.setPixelSize(10);
        const QFontMetrics fm(font);
        const QString shown = fm.elidedText(text, Qt::ElideRight, int(area.width()));
        const qreal width = fm.horizontalAdvance(shown) + 8;
        const QRectF box(area.center().x() - width / 2.0, area.bottom() - 8, width, 13);
        const qreal radius = qMin<qreal>(tk::radiusSm(), box.height() / 2.0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRoundedRect(box, radius, radius);
        painter->setPen(QColor(tk::bg()));
        painter->setFont(font);
        painter->drawText(box, Qt::AlignCenter, shown);
    }

    // Até duas linhas, centralizadas; o que não couber termina em reticências.
    static void paintName(QPainter *painter, const QRectF &area, const QString &name, const QFontMetrics &fm)
    {
        QTextLayout layout(name, painter->font());
        QTextOption wrap;
        wrap.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
        layout.setTextOption(wrap);
        layout.beginLayout();
        qreal y = area.top();
        for (int i = 0; i < kNameLines; ++i) {
            QTextLine line = layout.createLine();
            if (!line.isValid()) {
                break;
            }
            line.setLineWidth(area.width());
            QString text = name.mid(line.textStart(), line.textLength()).trimmed();
            if (i == kNameLines - 1 && line.textStart() + line.textLength() < name.size()) {
                text = fm.elidedText(name.mid(line.textStart()), Qt::ElideRight, int(area.width()));
            }
            painter->drawText(QRectF(area.left(), y, area.width(), fm.height()), Qt::AlignHCenter, text);
            y += fm.height();
        }
        layout.endLayout();
    }
};

} // namespace

FolderCardsView::FolderCardsView(QWidget *parent)
    : QListWidget(parent)
{
    setObjectName(QStringLiteral("folderCards"));
    setViewMode(QListView::IconMode);
    setFlow(QListView::LeftToRight);
    setWrapping(true);
    setResizeMode(QListView::Adjust);
    setMovement(QListView::Static);
    setDragDropMode(QAbstractItemView::NoDragDrop);
    setSelectionMode(QAbstractItemView::SingleSelection);
    setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setFrameShape(QFrame::NoFrame);
    setSpacing(tk::space(1));
    setMouseTracking(true);
    setContextMenuPolicy(Qt::CustomContextMenu);
    setItemDelegate(new CardDelegate(this));
    connect(this, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *current) {
        if (current) {
            emit selected(current->data(kIdRole).toString());
        }
    });
}

void FolderCardsView::setCards(const QVector<FolderCard> &cards)
{
    const QSignalBlocker blocker(this);
    // Mesmos cards na mesma ordem: atualiza no lugar. Recriar a cada segundo (o tempo em execução) quebraria o duplo
    // clique e o arraste.
    bool same = count() == cards.size();
    for (int i = 0; same && i < cards.size(); ++i) {
        same = item(i)->data(kIdRole).toString() == cards.at(i).id;
    }
    const QString current = currentId();
    if (!same) {
        clear();
    }
    for (int i = 0; i < cards.size(); ++i) {
        const FolderCard &card = cards.at(i);
        QListWidgetItem *entry = same ? item(i) : new QListWidgetItem(this);
        entry->setText(card.name);
        entry->setIcon(card.icon);
        entry->setToolTip(card.tooltip);
        entry->setData(kIdRole, card.id);
        entry->setData(kHiddenRole, card.hiddenFolder);
        entry->setData(kRunningRole, card.running);
        entry->setData(kDriftRole, card.drift);
        entry->setData(kDraftRole, card.draft);
        entry->setData(kFileRole, card.file);
        entry->setData(kBadgeRole, card.badge);
        entry->setData(kBadgeColorRole, card.badgeColor);
        entry->setData(kFailedRole, card.failed);
        entry->setHidden(!card.visible);
    }
    if (!same) {
        setCurrentId(current);
    }
    viewport()->update();
}

void FolderCardsView::setCurrentId(const QString &id)
{
    const QSignalBlocker blocker(this);
    int firstVisible = -1;
    for (int i = 0; i < count(); ++i) {
        if (item(i)->isHidden()) {
            continue;
        }
        if (item(i)->data(kIdRole).toString() == id) {
            setCurrentRow(i);
            return;
        }
        if (firstVisible < 0) {
            firstVisible = i;
        }
    }
    setCurrentRow(firstVisible);
}

QString FolderCardsView::currentId() const
{
    return currentItem() ? currentItem()->data(kIdRole).toString() : QString();
}

void FolderCardsView::setEmptyText(const QString &text)
{
    m_emptyText = text;
    viewport()->update();
}

void FolderCardsView::focusCurrent()
{
    setFocus();
    if (!currentItem() || currentItem()->isHidden()) {
        setCurrentId(QString());
    }
    if (currentItem()) {
        currentItem()->setSelected(true);
    }
}

void FolderCardsView::mousePressEvent(QMouseEvent *event)
{
    // O botão direito só abre o menu: não troca a seleção (a Saída e o Documento seguiriam o item do menu).
    if (event->button() == Qt::RightButton) {
        event->accept();
        return;
    }
    const QModelIndex index = indexAt(event->position().toPoint());
    const bool wasCurrent = index.isValid() && index == currentIndex();
    QListWidget::mousePressEvent(event);
    m_pressRow = event->button() == Qt::LeftButton && index.isValid() ? index.row() : -1;
    m_pressPos = event->position().toPoint();
    if (wasCurrent && m_pressRow >= 0) {
        emit selected(currentId()); // já era o marcado: o Qt não avisa, mas o foco pode ter estado em outro lugar
    }
}

void FolderCardsView::mouseReleaseEvent(QMouseEvent *event)
{
    QListWidget::mouseReleaseEvent(event);
    if (event->button() != Qt::LeftButton || m_pressRow < 0) {
        return;
    }
    const int from = m_pressRow;
    m_pressRow = -1;
    const QPoint pos = event->position().toPoint();
    const QModelIndex index = indexAt(pos);
    if (index.isValid() && index.row() != from && m_reorderable
        && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance()) {
        emit moveRequested(from, index.row());
    }
}

void FolderCardsView::mouseDoubleClickEvent(QMouseEvent *event)
{
    const QModelIndex index = indexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index.isValid()) {
        m_pressRow = -1;
        emit opened(idAt(index.row()));
    }
}

void FolderCardsView::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && currentItem()) {
        emit opened(currentId());
        return;
    }
    QListWidget::keyPressEvent(event);
}

QString FolderCardsView::idAt(int row) const
{
    return item(row) ? item(row)->data(kIdRole).toString() : QString();
}

void FolderCardsView::paintEvent(QPaintEvent *event)
{
    QListWidget::paintEvent(event);
    for (int i = 0; i < count(); ++i) {
        if (!item(i)->isHidden()) {
            return;
        }
    }
    QPainter painter(viewport());
    painter.setPen(QColor(tk::mutedFg()));
    painter.drawText(viewport()->rect(), Qt::AlignCenter | Qt::TextWordWrap, m_emptyText);
}

} // namespace kai::ui
