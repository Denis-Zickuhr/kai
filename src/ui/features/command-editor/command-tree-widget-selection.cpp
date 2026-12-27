#include "ui/features/command-editor/command-tree-widget.h"

#include "ui/features/command-editor/command-tree-widget-internal.h"
#include "ui/features/command-editor/folder-cards-view.h"

#include <QApplication>

#include "ui/shared/draggable-tree-widget.h"

namespace kai::ui {

using namespace cmdtree;

void CommandTreeWidget::handleTreeCurrentItemChanged(QTreeWidgetItem *current,
                                                       QTreeWidgetItem *previous)
{
    Q_UNUSED(previous);
    // Mover um item passa o "atual" por vizinhos: a reconstrução que vem depois do drop é que informa a seleção.
    if (const auto *source = qobject_cast<DraggableTreeWidget *>(sender()); source && source->isMoving()) {
        return;
    }
    // Na grade, as árvores por baixo não estão à vista (salvo a seleção espelhada de uma árvore extra).
    if (isCardsHome() && (!m_mirrorTree || sender() != m_mirrorTree)) {
        return;
    }
    if (!m_rebuilding) {
        m_cardsActive = false; // a escolha agora é uma linha
        if (!isCardsHome() && current) {
            m_cards->setCurrentId(current->data(0, kCommandIdRole).toString());
        }
    }
    // Outra seleção tira o foco do ícone de ação (restaurar após rebuild não conta).
    if (!m_rebuilding && !m_focusedActionId.isEmpty()) {
        setFocusedAction(QString());
    }
    // Quem escolheu o item com o foco nesta árvore passa a ser a dona das marcas de foco.
    if (!m_rebuilding && current && isAncestorOf(QApplication::focusWidget())) {
        m_mirrorTree = nullptr;
        claimFocusMarks();
    }
    if (!current) {
        emit selectionChanged(QString(), false);
        return;
    }

    const QString itemId = current->data(0, kCommandIdRole).toString();
    const bool isCommand = current->data(0, kIsCommandRole).toBool();
    emit selectionChanged(itemId, !isCommand);
}

QTreeWidget *CommandTreeWidget::selectionTree() const
{
    if (m_mirrorTree && m_mirrorTree->currentItem()) {
        return m_mirrorTree;
    }
    if (isCardsHome()) {
        return nullptr;
    }
    return qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
}

QString CommandTreeWidget::currentSelectionId() const
{
    const QTreeWidgetItem *item = selectionItem();
    return item ? item->data(0, kCommandIdRole).toString() : markedRootCard();
}

void CommandTreeWidget::expandCurrentItem()
{
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (!tree || !tree->currentItem()) {
        return;
    }
    tree->currentItem()->setExpanded(true);
}

void CommandTreeWidget::collapseCurrentItem()
{
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (!tree || !tree->currentItem()) {
        return;
    }
    tree->currentItem()->setExpanded(false);
}

void CommandTreeWidget::expandAll()
{
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (!tree) {
        return;
    }
    tree->expandAll();
}

void CommandTreeWidget::collapseAll()
{
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (!tree) {
        return;
    }
    tree->collapseAll();
}

bool CommandTreeWidget::currentSelectionIsFolder() const
{
    const QTreeWidgetItem *item = selectionItem();
    // Coleção NÃO é pasta: o botão de editar da sidebar roteia ao editor certo.
    if (!item) {
        return !markedRootCard().isEmpty();
    }
    return !item->data(0, kIsCollectionRole).toBool() && !item->data(0, kIsCommandRole).toBool();
}

bool CommandTreeWidget::currentSelectionIsCollection() const
{
    // Nota é um item não-executável como a coleção, mas tem fluxo próprio (ver currentSelectionIsNote).
    const QTreeWidgetItem *item = selectionItem();
    return item && item->data(0, kIsCollectionRole).toBool() && !item->data(0, kIsNoteRole).toBool();
}

bool CommandTreeWidget::currentSelectionIsNote() const
{
    const QTreeWidgetItem *item = selectionItem();
    return item && item->data(0, kIsNoteRole).toBool();
}

QString CommandTreeWidget::currentRootFolderId() const
{
    const int index = m_tabWidget->currentIndex();
    if (index < 0) {
        return QString();
    }
    return m_tabWidget->tabBar()->tabData(index).toString();
}

void CommandTreeWidget::focusFirstVisibleItem()
{
    if (isCardsHome()) {
        m_cards->focusCurrent();
        // O card marcado vale como seleção, como o primeiro item da árvore.
        if (currentSelectionId().isEmpty() && m_cards->currentItem()) {
            highlightCard(m_cards->currentId());
        }
        return;
    }
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (tree) {
        focusFirstVisibleItem(tree);
    }
}

void CommandTreeWidget::focusFirstVisibleItem(QTreeWidget *tree)
{
    tree->setFocus();
    // Garante o item corrente visível também SELECIONADO (highlight).
    if (QTreeWidgetItem *current = tree->currentItem(); current && !current->isHidden()) {
        if (!current->isSelected()) {
            tree->clearSelection();
            current->setSelected(true);
        }
        return;
    }
    selectFirstVisible(tree);
}

void CommandTreeWidget::selectFirstVisible(QTreeWidget *tree)
{
    if (!tree) {
        return;
    }
    // setCurrentItem sozinho não garante o :selected que o QSS pinta, sobretudo
    // antes de a árvore ter foco/estar visível (rebuild das abas).
    auto applySelection = [tree](QTreeWidgetItem *item) {
        tree->setCurrentItem(item);
        tree->clearSelection();
        item->setSelected(true);
        tree->scrollToItem(item);
    };

    // Seleciona o primeiro item VISÍVEL sem expandir pastas colapsadas: só
    // desce em itens já expandidos; senão seleciona a própria pasta.
    std::function<bool(QTreeWidgetItem *)> selectFirst = [&](QTreeWidgetItem *item) {
        if (item->isHidden()) {
            return false;
        }
        if (item->childCount() > 0 && item->isExpanded()) {
            for (int i = 0; i < item->childCount(); ++i) {
                if (selectFirst(item->child(i))) {
                    return true;
                }
            }
        }
        applySelection(item);
        return true;
    };

    const QTreeWidgetItem *open = tree == m_tabWidget->currentWidget() ? openFolderItem() : nullptr;
    const int count = open ? open->childCount() : tree->topLevelItemCount();
    for (int i = 0; i < count; ++i) {
        if (selectFirst(open ? open->child(i) : tree->topLevelItem(i))) {
            return;
        }
    }
}

QSet<QString> CommandTreeWidget::collectExpandedIds() const
{
    QSet<QString> expanded;
    std::function<void(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *item) {
        if (item->childCount() > 0 && item->isExpanded()) {
            const QString id = item->data(0, kCommandIdRole).toString();
            if (!id.isEmpty()) {
                expanded.insert(id);
            }
        }
        for (int i = 0; i < item->childCount(); ++i) {
            visit(item->child(i));
        }
    };
    for (auto it = m_treesByRootId.constBegin(); it != m_treesByRootId.constEnd(); ++it) {
        QTreeWidget *tree = it.value();
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            visit(tree->topLevelItem(i));
        }
    }
    return expanded;
}

void CommandTreeWidget::restoreExpandedIds(const QSet<QString> &expandedIds)
{
    std::function<void(QTreeWidgetItem *)> visit = [&](QTreeWidgetItem *item) {
        const QString id = item->data(0, kCommandIdRole).toString();
        if (!id.isEmpty() && expandedIds.contains(id)) {
            item->setExpanded(true);
        }
        for (int i = 0; i < item->childCount(); ++i) {
            visit(item->child(i));
        }
    };
    for (auto it = m_treesByRootId.constBegin(); it != m_treesByRootId.constEnd(); ++it) {
        QTreeWidget *tree = it.value();
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            visit(tree->topLevelItem(i));
        }
    }
}

bool CommandTreeWidget::selectItemById(const QString &id, bool mirror)
{
    if (id.isEmpty()) {
        return false;
    }
    // Espelhando, a aba que já está à vista tem prioridade (nada muda para quem olha); as outras só se o item não estiver nela.
    QVector<QTreeWidget *> candidates;
    auto *visibleTree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (mirror && visibleTree) {
        candidates.append(visibleTree);
    }
    for (QTreeWidget *tree : std::as_const(m_treesByRootId)) {
        if (tree != visibleTree || !mirror) {
            candidates.append(tree);
        }
    }
    for (QTreeWidget *tree : std::as_const(candidates)) {
        std::function<QTreeWidgetItem *(QTreeWidgetItem *)> find =
            [&](QTreeWidgetItem *item) -> QTreeWidgetItem * {
                if (item->data(0, kCommandIdRole).toString() == id) {
                    return item;
                }
                for (int i = 0; i < item->childCount(); ++i) {
                    if (QTreeWidgetItem *found = find(item->child(i))) {
                        return found;
                    }
                }
                return nullptr;
            };
        for (int i = 0; i < tree->topLevelItemCount(); ++i) {
            QTreeWidgetItem *found = find(tree->topLevelItem(i));
            const bool folderCard = found && m_folderCards && !found->data(0, kIsCommandRole).toBool()
                && !found->data(0, kIsCollectionRole).toBool();
            if (found && (folderCard ? found->data(0, kMatchRole).toBool() : !found->isHidden())) {
                if (mirror) {
                    m_mirrorTree = tree == visibleTree && !m_folderCards ? nullptr : tree;
                } else {
                    m_mirrorTree = nullptr;
                    m_tabWidget->setCurrentWidget(tree);
                    // Ir para um item abre a pasta dele; a reconstrução só restaura, não navega.
                    if (m_folderCards && !m_rebuilding) {
                        const QTreeWidgetItem *folder = found->parent();
                        while (folder && (folder->data(0, kIsCommandRole).toBool())) {
                            folder = folder->parent();
                        }
                        enterFolder(folder ? folder->data(0, kCommandIdRole).toString() : currentRootFolderId());
                    }
                }
                if (folderCard && !mirror) {
                    m_cardsActive = true;
                    m_cards->setCurrentId(id);
                    emit selectionChanged(id, true);
                    return true;
                }
                tree->setCurrentItem(found);
                tree->clearSelection();
                found->setSelected(true);
                tree->scrollToItem(found);
                if (m_folderCards && !mirror) {
                    m_cardsActive = false;
                    m_cards->setCurrentId(id);
                }
                return true;
            }
        }
    }
    return false;
}

bool CommandTreeWidget::showRootTab(const QString &rootFolderId)
{
    QTreeWidget *tree = m_treesByRootId.value(rootFolderId, nullptr);
    const int index = tree ? m_tabWidget->indexOf(tree) : -1;
    if (index < 0 || !m_tabWidget->isTabVisible(index)) {
        return false;
    }
    m_tabWidget->setCurrentIndex(index);
    enterFolder(rootFolderId);
    tree->clearSelection();
    tree->setCurrentItem(nullptr);
    return true;
}

void CommandTreeWidget::selectNextTab()
{
    const int count = m_tabWidget->count();
    for (int step = 1; step < count; ++step) { // pula as abas escondidas pelo filtro
        const int index = (m_tabWidget->currentIndex() + step) % count;
        if (m_tabWidget->isTabVisible(index)) {
            m_tabWidget->setCurrentIndex(index);
            return;
        }
    }
}

void CommandTreeWidget::selectPreviousTab()
{
    const int count = m_tabWidget->count();
    for (int step = 1; step < count; ++step) {
        const int index = (m_tabWidget->currentIndex() - step + count * 2) % count;
        if (m_tabWidget->isTabVisible(index)) {
            m_tabWidget->setCurrentIndex(index);
            return;
        }
    }
}

} // namespace kai::ui
