// Navegação por pastas (Configurações → Layout): pastas e itens são cards numa grade só. As abas e as árvores continuam
// existindo por baixo, escondidas: elas são o modelo, e a seleção de um item é o item atual da árvore.
#include "ui/features/command-editor/command-tree-widget.h"

#include <QKeyEvent>
#include <QShortcut>
#include <QVBoxLayout>

#include "core/asset-ref.h"
#include "ui/features/command-editor/command-tree-widget-internal.h"
#include "ui/features/command-editor/folder-cards-view.h"
#include "ui/features/command-editor/folder-path-bar.h"
#include "ui/shared/icon-picker-widget.h"
#include "ui/shared/overflow-indicator.h"
#include "ui/shared/tab-bar-style.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

using namespace cmdtree;

namespace {

bool isFolderItem(const QTreeWidgetItem *item)
{
    return !item->data(0, kIsCommandRole).toBool() && !item->data(0, kIsCollectionRole).toBool();
}

QTreeWidgetItem *findById(QTreeWidgetItem *item, const QString &id)
{
    if (item->data(0, kCommandIdRole).toString() == id) {
        return item;
    }
    for (int i = 0; i < item->childCount(); ++i) {
        if (QTreeWidgetItem *found = findById(item->child(i), id)) {
            return found;
        }
    }
    return nullptr;
}

QTreeWidgetItem *findById(QTreeWidget *tree, const QString &id)
{
    for (int i = 0; tree && i < tree->topLevelItemCount(); ++i) {
        if (QTreeWidgetItem *found = findById(tree->topLevelItem(i), id)) {
            return found;
        }
    }
    return nullptr;
}

} // namespace

void CommandTreeWidget::setupCards(QVBoxLayout *layout)
{
    m_pathBar = new FolderPathBar(this);
    m_pathBar->hide();
    connect(m_pathBar, &FolderPathBar::backRequested, this, &CommandTreeWidget::goUpFolder);
    connect(m_pathBar, &FolderPathBar::navigateRequested, this, &CommandTreeWidget::navigateToFolder);
    // O menu da pasta aberta (editar, excluir...), que antes ficava na aba ou na linha dela.
    connect(m_pathBar, &FolderPathBar::menuRequested, this, [this](const QPoint &pos) {
        if (QTreeWidgetItem *item = openFolderItem()) {
            showContextMenu(item, pos);
        } else {
            showTabContextMenu(m_tabWidget->currentIndex(), pos);
        }
    });
    connect(m_pathBar, &FolderPathBar::actionTriggered, this, &CommandTreeWidget::folderActionActivated);
    connect(m_pathBar, &FolderPathBar::actionContextRequested, this, &CommandTreeWidget::folderActionContextRequested);

    m_cards = new FolderCardsView(this);
    m_cards->hide();
    connect(m_cards, &FolderCardsView::opened, this, &CommandTreeWidget::openCard);
    connect(m_cards, &FolderCardsView::selected, this, &CommandTreeWidget::highlightCard);
    connect(m_cards, &FolderCardsView::moveRequested, this, &CommandTreeWidget::moveCard);
    connect(m_cards, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
        const QPoint globalPos = m_cards->viewport()->mapToGlobal(pos);
        const QModelIndex index = m_cards->indexAt(pos);
        if (!index.isValid()) {
            showContextMenu(nullptr, globalPos);
        } else if (isCardsHome()) {
            showTabContextMenu(index.row(), globalPos);
        } else {
            showContextMenu(findById(qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget()), m_cards->idAt(index.row())),
                            globalPos);
        }
    });

    layout->insertWidget(0, m_pathBar);
    layout->insertWidget(1, m_cards);

    for (const QKeySequence &keys : {QKeySequence(Qt::Key_Backspace), QKeySequence(Qt::ALT | Qt::Key_Left)}) {
        auto *back = new QShortcut(keys, this);
        back->setContext(Qt::WidgetWithChildrenShortcut);
        connect(back, &QShortcut::activated, this, &CommandTreeWidget::goUpFolder);
        m_backShortcuts.append(back);
        back->setEnabled(false);
    }
}

void CommandTreeWidget::setFolderCards(bool on)
{
    forFollowers([on](CommandTreeWidget *f) { f->setFolderCards(on); });
    if (m_folderCards == on) {
        return;
    }
    m_folderCards = on;
    m_openFolderId.clear();
    m_cardsActive = false;
    setFilterQuery(m_currentFilter); // esconde (ou devolve) as linhas de pasta
    applyCardsMode();
    if (on) {
        emit selectionChanged(QString(), false);
    }
}

bool CommandTreeWidget::isCardsHome() const
{
    return m_folderCards && m_openFolderId.isEmpty();
}

QString CommandTreeWidget::currentFolderId() const
{
    return m_folderCards && !m_openFolderId.isEmpty() ? m_openFolderId : currentRootFolderId();
}

// Pasta raiz marcada na grade inicial: não é uma linha de árvore nenhuma (é uma aba).
QString CommandTreeWidget::markedRootCard() const
{
    return isCardsHome() && m_cardsActive && !(m_mirrorTree && m_mirrorTree->currentItem()) ? m_cards->currentId()
                                                                                           : QString();
}

// Linha da pasta aberta; nullptr na grade inicial e numa pasta raiz (que é a árvore inteira).
QTreeWidgetItem *CommandTreeWidget::openFolderItem() const
{
    if (!m_folderCards || m_openFolderId.isEmpty()) {
        return nullptr;
    }
    return findById(qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget()), m_openFolderId);
}

// O item sobre o qual as ações valem (barra lateral, editar, excluir).
QTreeWidgetItem *CommandTreeWidget::selectionItem() const
{
    if (m_mirrorTree && m_mirrorTree->currentItem()) {
        return m_mirrorTree->currentItem();
    }
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (!tree) {
        return nullptr;
    }
    if (!m_folderCards) {
        return tree->currentItem();
    }
    if (isCardsHome()) {
        return nullptr;
    }
    if (m_cardsActive) {
        return findById(tree, m_cards->currentId());
    }
    QTreeWidgetItem *item = tree->currentItem();
    if (!item || item->isHidden()) {
        return nullptr;
    }
    const QTreeWidgetItem *open = openFolderItem();
    const QTreeWidgetItem *up = item->parent();
    for (; up && up != open; up = up->parent()) {
        if (isFolderItem(up)) {
            return nullptr; // ficou de uma pasta que já não está à vista
        }
    }
    return up == open ? item : nullptr;
}

// Mostra o conteúdo de `folderId` (vazio = grade inicial), sem mexer no foco nem na seleção.
bool CommandTreeWidget::enterFolder(const QString &folderId)
{
    if (!m_folderCards) {
        return false;
    }
    if (folderId.isEmpty()) {
        m_openFolderId.clear();
    } else if (QTreeWidget *root = m_treesByRootId.value(folderId, nullptr)) {
        m_openFolderId = folderId;
        m_tabWidget->setCurrentWidget(root);
            } else {
        QTreeWidget *owner = nullptr;
        QTreeWidgetItem *item = nullptr;
        for (QTreeWidget *tree : std::as_const(m_treesByRootId)) {
            if ((item = findById(tree, folderId))) {
                owner = tree;
                break;
            }
        }
        if (!item || !isFolderItem(item)) {
            return false;
        }
        m_openFolderId = folderId;
        m_tabWidget->setCurrentWidget(owner);
    }
    m_cardsActive = false;
    applyCardsMode();
    return true;
}

// Navegação pedida pelo usuário: entra, foca e anuncia o que ficou selecionado.
void CommandTreeWidget::navigateToFolder(const QString &folderId)
{
    const QString from = m_openFolderId;
    // Subindo, o card de onde se veio fica marcado.
    QString cameFrom;
    for (QString id = from; !id.isEmpty();) {
        const auto it = std::find_if(m_folders.constBegin(), m_folders.constEnd(),
                                     [&id](const core::Folder &f) { return f.id == id; });
        const QString parent = it != m_folders.constEnd() ? it->parentId.value_or(QString()) : QString();
        if (parent == folderId) {
            cameFrom = id;
            break;
        }
        id = parent;
    }
    m_mirrorTree = nullptr;
    claimFocusMarks();
    if (!enterFolder(folderId)) {
        return;
    }
    if (!cameFrom.isEmpty()) {
        m_cards->setCurrentId(cameFrom);
    }
    m_cards->focusCurrent();
    if (m_cards->currentItem()) {
        highlightCard(m_cards->currentId());
    } else {
        emit selectionChanged(QString(), false);
    }
}

// Dois cliques (ou Enter): a pasta abre; o item faz o que faria na árvore (roda, abre a nota, edita a coleção).
void CommandTreeWidget::openCard(const QString &id)
{
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    QTreeWidgetItem *item = isCardsHome() ? nullptr : findById(tree, id);
    if (!item || isFolderItem(item)) {
        navigateToFolder(id);
        return;
    }
    handleItemActivated(item, 0);
}

void CommandTreeWidget::goUpFolder()
{
    if (!m_folderCards || isCardsHome()) {
        return;
    }
    const QTreeWidgetItem *open = openFolderItem();
    if (!open) {
        navigateToFolder(QString());
    } else {
        navigateToFolder(open->parent() ? open->parent()->data(0, kCommandIdRole).toString() : currentRootFolderId());
    }
}

void CommandTreeWidget::highlightCard(const QString &id)
{
    m_mirrorTree = nullptr;
    claimFocusMarks();
    if (isCardsHome()) {
        // A aba atual acompanha o card: é dela que sai a pasta de destino das criações.
        if (QTreeWidget *tree = m_treesByRootId.value(id, nullptr)) {
            m_tabWidget->setCurrentWidget(tree);
        }
        m_cardsActive = true;
        emit selectionChanged(id, true);
        return;
    }
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    QTreeWidgetItem *item = findById(tree, id);
    if (!item) {
        return;
    }
    if (isFolderItem(item)) {
        m_cardsActive = true;
        emit selectionChanged(id, true);
        emit folderClicked(id);
        return;
    }
    m_cardsActive = false;
    const bool changed = tree->currentItem() != item;
    if (changed) {
        tree->setCurrentItem(item); // emite selectionChanged
    } else {
        emit selectionChanged(id, !item->data(0, kIsCommandRole).toBool());
    }
    if (item->data(0, kIsCommandRole).toBool()) {
        emit commandClicked(id);
    } else if (item->data(0, kIsNoteRole).toBool()) {
        emit folderClicked(id);
    }
}

// Arrastar um card sobre outro troca a ordem; sobre uma pasta, um item vai para dentro dela.
void CommandTreeWidget::moveCard(int from, int to)
{
    if (isCardsHome()) {
        m_tabWidget->tabBar()->moveTab(from, to); // tabMoved persiste a ordem
        syncCards();
        return;
    }
    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    QTreeWidgetItem *source = findById(tree, m_cards->idAt(from));
    QTreeWidgetItem *target = findById(tree, m_cards->idAt(to));
    if (!source || !target || source == target || source->data(0, kIsInstanceRole).toBool()
        || target->data(0, kIsInstanceRole).toBool()) {
        return;
    }
    const bool into = isFolderItem(target) && !isFolderItem(source);
    if (!into && source->parent() != target->parent()) {
        return;
    }
    {
        const QSignalBlocker blocker(tree);
        QTreeWidgetItem *parent = source->parent();
        const int sourceIndex = parent ? parent->indexOfChild(source) : tree->indexOfTopLevelItem(source);
        const int targetIndex = parent ? parent->indexOfChild(target) : tree->indexOfTopLevelItem(target);
        QTreeWidgetItem *taken = parent ? parent->takeChild(sourceIndex) : tree->takeTopLevelItem(sourceIndex);
        if (into) {
            target->addChild(taken);
        } else if (parent) {
            parent->insertChild(targetIndex, taken);
        } else {
            tree->insertTopLevelItem(targetIndex, taken);
        }
        taken->setHidden(isFolderItem(taken)); // tirar e recolocar perde o "oculta"
    }
    handleItemsReordered();
}

void CommandTreeWidget::applyCardsMode()
{
    const bool home = isCardsHome();
    m_tabWidget->tabBar()->setVisible(!m_folderCards);
    if (m_tabOverflow) {
        m_tabOverflow->setSuppressed(m_folderCards || m_tabWidget->tabPosition() != QTabWidget::North);
    }
    for (QShortcut *shortcut : std::as_const(m_backShortcuts)) {
        shortcut->setEnabled(m_folderCards && !home);
    }
    if (!m_folderCards) {
        m_cards->hide();
        m_pathBar->hide();
        m_tabWidget->show();
        return;
    }
    syncCards();
    updateRunningOnlyHint();
}

void CommandTreeWidget::syncCards()
{
    if (!m_folderCards) {
        return;
    }
    const auto folderCard = [this](const QString &id) {
        FolderCard card;
        card.id = id;
        const auto folder = std::find_if(m_folders.constBegin(), m_folders.constEnd(),
                                         [&id](const core::Folder &f) { return f.id == id; });
        if (folder != m_folders.constEnd()) {
            card.name = folder->name;
            const QString icon = core::displayIconName(folder->icon, folder->id, m_folders);
            if (!icon.isEmpty() && icon != QLatin1String("folder")) {
                card.icon = IconPickerWidget::iconForName(icon);
            }
            card.hiddenFolder = folder->hidden;
        }
        card.drift = m_syncDrift.value(id, core::SyncDrift::InSync) != core::SyncDrift::InSync;
        card.draft = m_draftFolderIds.contains(id);
        return card;
    };
    std::function<bool(const QTreeWidgetItem *)> running = [&](const QTreeWidgetItem *item) {
        if (item->data(0, kIsCommandRole).toBool()
            && m_runningCommandIds.contains(item->data(0, kCommandIdRole).toString())) {
            return true;
        }
        for (int i = 0; i < item->childCount(); ++i) {
            if (running(item->child(i))) {
                return true;
            }
        }
        return false;
    };

    const auto fileIcon = [this](const QString &id) {
        QString name;
        QString folderId;
        if (const auto it = m_commandIndex.constFind(id); it != m_commandIndex.constEnd()) {
            name = it->icon;
            folderId = it->folderId;
        }
        for (const core::Note &note : std::as_const(m_notes)) {
            if (note.id == id) {
                name = note.icon.isEmpty() ? QStringLiteral("notebook") : note.icon;
                folderId = note.folderId;
            }
        }
        for (const core::Collection &collection : std::as_const(m_collections)) {
            if (collection.id == id) {
                name = collection.icon.isEmpty() ? QStringLiteral("database") : collection.icon;
                folderId = collection.folderId;
            }
        }
        return name.isEmpty() ? QIcon()
                              : IconPickerWidget::iconForName(core::displayIconName(name, folderId, m_folders), kCardIconSize);
    };

    QVector<FolderCard> cards;
    QVector<FolderCard> files;
    // Um item e o que está aninhado nele (execuções, comandos filhos), um card cada, na sequência.
    std::function<void(const QTreeWidgetItem *)> addFile = [&](const QTreeWidgetItem *item) {
        FolderCard card;
        card.file = true;
        card.id = item->data(0, kCommandIdRole).toString();
        card.name = item->text(0);
        card.tooltip = item->toolTip(0).isEmpty() ? card.name : card.name + QStringLiteral("\n") + item->toolTip(0);
        // O ícone do próprio item é o desenho do card; a folha genérica fica para quem não tem.
        card.icon = fileIcon(card.id);
        if (card.icon.isNull()) {
            card.icon = item->icon(0);
        }
        card.hiddenFolder = std::any_of(m_commands.cbegin(), m_commands.cend(),
                                        [&card](const core::Command &c) { return c.id == card.id && c.hidden; });
        card.draft = m_draftNoteIds.contains(card.id);
        card.badge = item->data(0, kChipTextRole).toString();
        card.badgeColor = item->data(0, kChipColorRole).value<QColor>();
        if (item->data(0, kIsCommandRole).toBool()) {
            card.running = m_runningCommandIds.contains(card.id);
            card.failed = !card.running && m_failedCommandIds.contains(card.id);
            if (card.running && !item->text(kStatusColumn).isEmpty()) {
                card.badge = item->text(kStatusColumn);
                card.badgeColor = QColor(utils::tokens::successFg());
            }
        }
        card.visible = !item->isHidden();
        files.append(card);
        for (int i = 0; i < item->childCount(); ++i) {
            addFile(item->child(i));
        }
    };

    auto *tree = qobject_cast<QTreeWidget *>(m_tabWidget->currentWidget());
    if (isCardsHome()) {
        for (int i = 0; i < m_tabWidget->count(); ++i) {
            auto *rootTree = qobject_cast<QTreeWidget *>(m_tabWidget->widget(i));
            FolderCard card = folderCard(m_tabWidget->tabBar()->tabData(i).toString());
            card.name = m_tabWidget->tabText(i);
            card.tooltip = m_tabWidget->tabToolTip(i);
            bool anyMatch = false;
            for (int t = 0; rootTree && t < rootTree->topLevelItemCount(); ++t) {
                anyMatch = anyMatch || rootTree->topLevelItem(t)->data(0, kMatchRole).toBool();
                card.running = card.running || running(rootTree->topLevelItem(t));
            }
            card.visible = m_tabWidget->isTabVisible(i) && (m_currentFilter.isEmpty() || anyMatch);
            cards.append(card);
        }
    } else if (tree) {
        const QTreeWidgetItem *open = openFolderItem();
        const int count = open ? open->childCount() : tree->topLevelItemCount();
        for (int i = 0; i < count; ++i) {
            const QTreeWidgetItem *item = open ? open->child(i) : tree->topLevelItem(i);
            if (!isFolderItem(item)) {
                addFile(item);
                continue;
            }
            FolderCard card = folderCard(item->data(0, kCommandIdRole).toString());
            card.tooltip = item->toolTip(0).isEmpty() ? card.name : card.name + QStringLiteral("\n") + item->toolTip(0);
            card.running = running(item);
            card.visible = item->data(0, kMatchRole).toBool();
            cards.append(card);
        }
    }
    cards += files; // pastas primeiro, como num explorador

    const bool filtering = !m_currentFilter.isEmpty() || m_showRunningOnly;
    m_cards->setReorderable(!filtering && (!isCardsHome() || !m_view));
    m_cards->setEmptyText(m_showRunningOnly ? utils::tr(QStringLiteral("tree.running_only_empty")) : QString());
    QString marked = m_cards->currentId();
    if (isCardsHome()) {
        marked = currentRootFolderId();
    } else if (!m_cardsActive && tree && tree->currentItem()) {
        marked = tree->currentItem()->data(0, kCommandIdRole).toString();
    }
    m_cards->setCards(cards);
    m_cards->setCurrentId(marked);
    if (isCardsHome() && !m_cardsActive) {
        m_cards->clearSelection();
    }
    m_tabWidget->hide();
    m_cards->show();
    updatePathBar();
}

void CommandTreeWidget::updatePathBar()
{
    if (!m_folderCards || isCardsHome()) {
        m_pathBar->hide();
        return;
    }
    QVector<PathSegment> path;
    for (const QTreeWidgetItem *item = openFolderItem(); item; item = item->parent()) {
        path.prepend({item->data(0, kCommandIdRole).toString(), item->text(0)});
    }
    const int index = m_tabWidget->currentIndex();
    path.prepend({currentRootFolderId(), index >= 0 ? m_tabWidget->tabText(index) : QString()});
    path.prepend({QString(), utils::tr(QStringLiteral("tree.cards.home"))});
    m_pathBar->setState(path, folderActionIcons(m_openFolderId), m_runningCommandIds,
                        m_tabBarHeight > 0 ? m_tabBarHeight : standardTabBarHeight());
    m_pathBar->show();
}

} // namespace kai::ui
