#include "core/asset-ref.h"
#include "ui/features/command-editor/command-tree-widget.h"

#include "core/folder-actions.h"

#include "ui/features/command-editor/inline-row-actions.h"

#include "ui/features/command-editor/command-tree-widget-internal.h"

namespace kai::ui {

using namespace cmdtree;

void CommandTreeWidget::setGlobalActions(const QVector<core::GlobalAction> &actions)
{
    forFollowers([&](CommandTreeWidget *f) { f->setGlobalActions(actions); });
    m_globalActions = actions;
    refreshActionViews();
}

bool CommandTreeWidget::ownsFocusMarks() const
{
    if (s_markOwner) {
        return s_markOwner == this;
    }
    return !isFiltered();
}

bool CommandTreeWidget::effectiveInlineActions() const
{
    if (m_view && m_view->inlineActions == QLatin1String("on")) return true;
    if (m_view && m_view->inlineActions == QLatin1String("off")) return false;
    return m_inlineActions;
}

void CommandTreeWidget::claimFocusMarks()
{
    if (s_markOwner == this) {
        return;
    }
    const QPointer<CommandTreeWidget> previous = s_markOwner;
    s_markOwner = this;
    refreshActionViews();
    if (previous) {
        previous->refreshActionViews();
    }
    emit activeTreeChanged();
    if (previous) {
        emit previous->activeTreeChanged();
    }
    // A principal (dona por omissão) também precisa se redesenhar.
    for (CommandTreeWidget *other : window()->findChildren<CommandTreeWidget *>()) {
        if (other != this && other != previous.data()) other->refreshActionViews();
    }
}

void CommandTreeWidget::setFocusedAction(const QString &virtualId)
{
    forFollowers([&](CommandTreeWidget *f) { f->setFocusedAction(virtualId); });
    if (m_focusedActionId == virtualId) {
        return;
    }
    m_focusedActionId = virtualId;
    refreshActionViews();
}

void CommandTreeWidget::setActionsWithOutput(const QSet<QString> &virtualIds)
{
    forFollowers([&](CommandTreeWidget *f) { f->setActionsWithOutput(virtualIds); });
    m_actionsWithOutput = virtualIds;
    refreshActionViews();
}

void CommandTreeWidget::setOutputMarksEnabled(bool enabled)
{
    forFollowers([&](CommandTreeWidget *f) { f->setOutputMarksEnabled(enabled); });
    if (m_outputMarks == enabled) {
        return;
    }
    m_outputMarks = enabled;
    refreshActionViews();
}

void CommandTreeWidget::setShownCommand(const QString &commandId)
{
    forFollowers([&](CommandTreeWidget *f) { f->setShownCommand(commandId); });
    if (m_shownCommandId == commandId) {
        return;
    }
    m_shownCommandId = commandId;
    refreshActionViews();
}

void CommandTreeWidget::setInlineActionsEnabled(bool enabled)
{
    forFollowers([&](CommandTreeWidget *f) { f->setInlineActionsEnabled(enabled); });
    m_inlineActions = enabled;
    for (QTreeWidget *tree : std::as_const(m_treesByRootId)) {
        for (auto *delegate : tree->findChildren<InlineRowActions *>(QString(), Qt::FindDirectChildrenOnly)) {
            delegate->setEnabled(effectiveInlineActions());
        }
    }
}

void CommandTreeWidget::refreshActionViews()
{
    // Os ícones de ação dividem a coluna de status/tempo com o play; ela cresce
    // só se a pasta com MAIS ações precisar.
    int most = 0;
    for (const core::Folder &folder : std::as_const(m_folders)) {
        if (folder.parentId.has_value()) {
            most = std::max(most, FolderActionsView::slotCount(folderActionIcons(folder.id)));
        }
    }
    const int width = FolderActionsView::columnWidthFor(most);
    for (QTreeWidget *tree : std::as_const(m_treesByRootId)) {
        const int markWidth = m_outputMarks ? FolderActionsView::kMargin + FolderActionsView::kBox : 0;
        const int target = std::max(width, statusColumnBaseWidth(tree) + markWidth);
        if (tree->columnWidth(FolderActionsView::kActionsColumn) != target) {
            tree->setColumnWidth(FolderActionsView::kActionsColumn, target);
        }
        tree->viewport()->update();
    }
    if (m_folderCards) {
        updatePathBar(); // as ações da pasta aberta ficam na barra do caminho
    }
}

QVector<FolderActionIcon> CommandTreeWidget::folderActionIcons(const QString &folderId) const
{
    QVector<FolderActionIcon> icons;
    const auto folderIt = std::find_if(m_folders.cbegin(), m_folders.cend(),
                                       [&folderId](const core::Folder &f) { return f.id == folderId; });
    // Pasta de primeiro nível é uma ABA, sem linha: só as subpastas têm ações.
    if (folderIt == m_folders.cend() || !folderIt->parentId.has_value()) {
        return icons;
    }
    for (const core::FolderAction &action : core::actionsForFolder(*folderIt, m_globalActions, m_commandIndex)) {
        const core::Command &command = m_commandIndex.value(action.commandId);
        icons.append({action.commandId, core::folderActionCommandId(action.commandId, folderId), folderId,
                      command.name, core::displayIconName(command.icon, command.folderId, m_folders), action.expansion, action.group, action.groupIcon});
    }
    return icons;
}

} // namespace kai::ui
