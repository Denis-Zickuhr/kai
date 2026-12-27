

#include "utils/design-tokens.h"
#include "core/folder-actions.h"
#include "core/http-resolve.h"
#include "ui/features/output/terminal-drawer.h"
#include "ui/main-window.h"
#include "utils/translation-manager.h"

#include "ui/features/http/quick-http-edit-dialog.h"
#include "ui/layout/dock-host.h"

#include "utils/path-format.h"

#if defined(Q_OS_WIN)
#include <windows.h>
#include <dwmapi.h>
#endif

#include <QApplication>
#include <QPointer>
#include <QTimer>

#include "ui/features/environments/environment-manager-dialog.h"

#include "ui/features/output/run-mirror-panel.h"

#include "ui/features/docs/document-panel.h"
#include "ui/shared/welcome-screen.h"
#include "ui/shared/help-dialog.h"
#include "core/boot-state.h"

namespace kai::ui {

namespace {
constexpr const char *kLogTag = "MainWindow";
}

bool MainWindow::isCommandRunning(const QString &commandId) const
{
    if (commandId.isEmpty()) {
        return false;
    }
    if (m_processManager->isTracked(commandId)
        && m_processManager->statusOf(commandId) == engine::ProcessStatus::Running) {
        return true;
    }
    if (m_pipelineRunningIds.contains(commandId) || isRunbookRunning(commandId)) {
        return true;
    }
    return runnerFor(commandId) != nullptr;
}

void MainWindow::handleCommandSelectionChanged(const QString &selectedId, bool isFolder)
{
    const QString itemId = canonicalRunId(selectedId);
    // Comando com várias execuções: clicar nele não troca a Saída (cada execução tem a própria linha).
    const bool parentOfInstances = itemId == selectedId && !isFolder && hasInstances(itemId);
    // A guia em foco acompanha a saída mostrada, qualquer que seja o ramo abaixo.
    const auto syncTabs = qScopeGuard([this]() { refreshOutputTabs(); });
    // Uma seleção nova cancela o "documento acompanha o comando" que ainda estiver sendo conferido em segundo plano.
    ++m_docFollowToken;

    // Navegar pela árvore não tira o foco dela: o painel Documento, ao mostrar ou montar o texto, pegava o foco para o
    // próprio scroll e as setas passavam a rolar o documento. Devolve o foco se ele foi parar lá (a montagem é assíncrona).
    QPointer<QWidget> keptFocus = QApplication::focusWidget();
    if (keptFocus && !m_commandTree->isAncestorOf(keptFocus) && keptFocus != m_commandTree) {
        keptFocus.clear();
    }
    const auto restoreFocus = qScopeGuard([this, keptFocus]() {
        if (!keptFocus) {
            return;
        }
        const quint64 token = m_docFollowToken;
        const auto restore = [this, keptFocus, token]() {
            QWidget *now = QApplication::focusWidget();
            if (keptFocus && token == m_docFollowToken && now != keptFocus && keptFocus->isVisible()
                && keptFocus->window() == QApplication::activeWindow()) {
                keptFocus->setFocus(Qt::OtherFocusReason);
            }
        };
        restore();
        QTimer::singleShot(0, this, restore);
        QTimer::singleShot(250, this, restore);
    });

    const bool hasSelection = !itemId.isEmpty();
    const bool isCommand = hasSelection && !isFolder;
    const bool isRunning = isCommand && treeRowRunning(selectedId);
    const bool hasFailed = isCommand && m_failedCommandIds.contains(itemId);
    bool isHttp = false;
    bool isHidden = false;
    if (isCommand) {
        for (const core::Command &c : m_commandsData.commands) {
            if (c.id == commandOfRow(selectedId)) { isHttp = (c.type == core::CommandType::Http); isHidden = c.hidden; break; }
        }
    } else if (hasSelection && m_commandTree->currentSelectionIsNote()) {
        for (const core::Note &note : m_notes) {
            if (note.id == itemId) { isHidden = note.hidden; break; }
        }
    } else if (hasSelection && m_commandTree->currentSelectionIsCollection()) {
        for (const core::Collection &col : m_collections) {
            if (col.id == itemId) { isHidden = col.hidden; break; }
        }
    } else if (hasSelection && isFolder) {
        for (const core::Folder &f : m_commandsData.folders) {
            if (f.id == itemId) { isHidden = f.hidden; break; }
        }
        isHttp = core::folderHasHttpCommand(itemId, m_commandsData.folders, m_commandsData.commands);
    }
    m_actionSidebar->setRowContext(hasSelection, isCommand, isRunning, hasFailed, isHttp);
    updateFocusActions();
    if (m_itemActionsBar) {
        m_itemActionsBar->setRowContext(hasSelection);
    }
    if (m_expandCollapseBar) {
        m_expandCollapseBar->setSelectedHidden(hasSelection && isHidden);
    }
    syncExtraBars();
    syncPrimaryBars();
    // Sem o foco inteligente, navegar só muda o alvo das ações. O mesmo vale para a seleção refeita por uma
    // recarga dos dados (editar, mover, excluir).
    if (!m_smartFocus || m_commandTree->isRefreshing()) {
        return;
    }

    // Pasta com documentação (ou nota): o documento vai para o painel Documento e a Saída segue mostrando a última
    // execução. Pasta sem nada a mostrar, ou nada selecionado: a Saída fica ociosa, mesmo que o comando antes conectado
    // ainda rode em background (pasta não exibe saída de comando).
    if (itemId.isEmpty()) {
        resetDrawerForNonCommand();
        showFolderDocumentation(QString());
        return;
    }
    if (isFolder) {
        if (!isNoteId(itemId) && !showFolderDocumentation(itemId)) { // a nota é mostrada por handleNoteSelected
            resetDrawerForNonCommand();
        }
        return;
    }
    if (parentOfInstances) {
        followDocumentToCommand(itemId);
        return;
    }
    // App KIP com painel próprio: selecionar mostra o painel; a Saída não se conecta a ele.
    if (livesInPanel(itemId)) {
        followDocumentToCommand(itemId);
        revealCommandPanel(itemId);
        return;
    }
    // Um comando é da Saída: ela passa à frente do Documento (que, por trás, acompanha a pasta do comando).
    revealViewQuietly(layout::view_id::kOutput);
    const auto instance = m_instances.constFind(itemId);
    followDocumentToCommand(instance != m_instances.constEnd() ? instance->baseId : itemId);

    const bool hasLog = m_commandLogs.contains(itemId) && !m_commandLogs.value(itemId).isEmpty();
    const bool isTracked = m_processManager->isTracked(itemId);
    const bool isPipelineActive = isCommandRunning(itemId);
    // A sessão KIP sobrevive ao fim do processo e mostra o desfecho (mesmo de um app sem stderr).
    const bool hasKipSession = kipSessionFor(itemId) != nullptr;

    if (hasLog || isTracked || isPipelineActive || hasKipSession) {
        reconnectTerminalToCommand(itemId);
    } else if (m_connectedTerminalCommandId != itemId) {
        // Sem histórico: limpa em vez de mostrar um log vazio. O id conectado tem de acompanhar a seleção, senão um
        // chunk novo do comando anterior apareceria sob o cabeçalho deste e os chunks deste seriam descartados.
        m_connectedTerminalCommandId = itemId;
        m_terminalDrawer->setCurrentCommandId(itemId);
        m_terminalDrawer->clearKip();
        m_terminalDrawer->clear();
        m_terminalDrawer->setCommandName(QString());
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Idle);
        m_terminalDrawer->setInputEnabled(false);
        m_terminalDrawer->setInteractiveMode(false);
        m_terminalDrawer->setStdoutTabVisible(true);
        {
            bool formattedOutput = false;
            for (const core::Command &c : m_commandsData.commands) {
                if (c.id == itemId) {
                    formattedOutput = c.formattedOutput;
                    break;
                }
            }
            m_terminalDrawer->setFormattedOutputEnabled(formattedOutput);
        }
    }
}

// A Saída fica ociosa e sem comando conectado (nada selecionado).
void MainWindow::resetDrawerForNonCommand()
{
    m_terminalDrawer->clearKip();
    m_terminalDrawer->clear();
    m_terminalDrawer->setCommandName(QString());
    m_terminalDrawer->setExecutionStatus(ExecutionStatus::Idle);
    m_terminalDrawer->setInputEnabled(false);
    m_terminalDrawer->setInteractiveMode(false);
    m_terminalDrawer->setStdoutTabVisible(true);
    m_connectedTerminalCommandId.clear();
}

void MainWindow::updateRunningCommandStatus()
{
    if (m_processListDialog && m_processListDialog->isVisible()) {
        m_processListDialog->refreshProcessList();
    }

    QSet<QString> runningIds;
    for (const QString &commandId : m_processManager->trackedCommandIds()) {
        if (m_processManager->statusOf(commandId) == engine::ProcessStatus::Running) {
            runningIds.insert(commandId);
        }
    }
    // m_pipelineRunningIds é marcado no disparo e limpo só no pipelineFinished, então não some no gap entre hooks.
    runningIds.unite(m_pipelineRunningIds);
    // Os runners vivos garantem que o indicador reflita a realidade mesmo se o set divergir.
    for (const QString &id : allPipelineRunningCommandIds()) {
        runningIds.insert(id);
    }
    syncRunStarts(runningIds);
    // Na árvore, o comando conta como rodando se qualquer execução dele está, e a primeira filha espelha a dele.
    QSet<QString> treeRunning = runningIds;
    QSet<QString> treeFailed = m_failedCommandIds;
    for (const CommandInstance &instance : std::as_const(m_instances)) {
        const QString alias = core::instanceCommandId(instance.baseId, 0);
        if (runningIds.contains(instance.baseId)) {
            treeRunning.insert(alias);
        }
        if (m_failedCommandIds.contains(instance.baseId)) {
            treeFailed.insert(alias);
        }
    }
    const QStringList closed(m_closedInstances.cbegin(), m_closedInstances.cend());
    for (const CommandInstance &instance : std::as_const(m_instances)) {
        if (runningIds.contains(core::instanceCommandId(instance.baseId, instance.number))) {
            treeRunning.insert(instance.baseId);
        }
    }
    m_commandTree->setRunningCommandIds(treeRunning);
    m_commandTree->setFailedCommandIds(treeFailed);
    for (const QString &id : closed) {
        if (!runningIds.contains(id)) {
            QTimer::singleShot(0, this, [this, id]() { removeInstance(id); });
        }
    }
    if (m_statusLine) {
        int visibleCount = 0;
        for (const QString &id : std::as_const(runningIds)) {
            visibleCount += m_silentRunIds.contains(id) ? 0 : 1;
        }
        m_statusLine->setRunningCount(visibleCount);
    }

    // PID do comando conectado à Saída; 0 esconde o rótulo.
    if (m_terminalDrawer) {
        qint64 pid = 0;
        const QString cid = m_connectedTerminalCommandId;
        if (!cid.isEmpty()) {
            if (auto *pr = runnerFor(cid)) {
                pid = pr->processId();
            } else if (auto *r = m_processManager->runnerFor(cid)) {
                if (m_processManager->statusOf(cid) == engine::ProcessStatus::Running) {
                    pid = r->processId();
                }
            }
        }
        m_terminalDrawer->setProcessPid(pid);
    }

    if (m_actionSidebar && m_commandTree) {
        const QString selId = m_commandTree->currentSelectionId();
        const bool isFolder = m_commandTree->currentSelectionIsFolder();
        const bool hasSelection = !selId.isEmpty();
        const bool isCommand = hasSelection && !isFolder;
        const bool isRunning = isCommand && treeRowRunning(selId);
        const bool hasFailed = isCommand && m_failedCommandIds.contains(canonicalRunId(selId));
        bool isHttp = false;
        if (isCommand) {
            for (const core::Command &c : m_commandsData.commands) {
                if (c.id == commandOfRow(selId)) { isHttp = (c.type == core::CommandType::Http); break; }
            }
        } else if (hasSelection) {
            isHttp = core::folderHasHttpCommand(selId, m_commandsData.folders, m_commandsData.commands);
        }
        m_actionSidebar->setRowContext(hasSelection, isCommand, isRunning, hasFailed, isHttp);
        updateFocusActions();
        if (m_itemActionsBar) {
            m_itemActionsBar->setRowContext(hasSelection);
        }
    }
    syncExtraBars();
    syncPrimaryBars();
    refreshCommandActionStrips();
    // O título da janela destacada reflete o comando de origem, mesmo com outro selecionado.
    if (m_terminalDrawer->hasDetachedWindow()) {
        const QString did = m_terminalDrawer->detachedCommandId();
        if (!did.isEmpty()) {
            QString st = utils::tr(QStringLiteral("mainwindow.detached.stopped"));
            if (isCommandRunning(did)) {
                qint64 pid = 0;
                if (auto *r = runnerFor(did)) {
                    pid = r->processId();
                } else if (auto *br = m_processManager->runnerFor(did)) {
                    pid = br->processId();
                }
                st = pid > 0 ? utils::tr(QStringLiteral("mainwindow.detached.running_pid")).arg(pid)
                             : utils::tr(QStringLiteral("mainwindow.detached.running"));
            } else if (m_failedCommandIds.contains(did)) {
                st = utils::tr(QStringLiteral("mainwindow.detached.failed"));
            }
            m_terminalDrawer->setDetachedStatusText(st);
        }
    }
    refreshOutputTabs();
}

void MainWindow::reloadCommandTree()
{
    // Um comando apagado que ainda roda continua conhecido: a guia dele segue com nome e pode ser focada.
    QVector<core::Command> stillRunning;
    for (const QString &id : std::as_const(m_outputTabOrder)) {
        if (const auto found = m_commandsById.constFind(id); found != m_commandsById.constEnd()
            && (isCommandRunning(id) || core::isProfileShellCommandId(id))) {
            stillRunning.append(*found);
        }
    }
    m_commandsById.clear();
    for (const core::Command &command : m_commandsData.commands) {
        m_commandsById[command.id] = command;
    }
    rebuildActionCommands();
    for (const core::Command &command : std::as_const(stillRunning)) {
        if (!m_commandsById.contains(command.id)) {
            m_commandsById.insert(command.id, command);
        }
    }
    m_commandTree->setGlobalActions(m_globalActions);
    m_commandTree->setData(m_commandsData.folders, m_commandsData.commands, m_collections, m_notes);
    rebuildInstanceCommands();
    refreshDocSources();
    if (m_environmentsPanel) {
        m_environmentsPanel->setFolders(m_commandsData.folders);
    }
    // Os painéis de um comando acompanham o nome dele e saem quando ele é apagado.
    if (m_dock) {
        bool renamed = false;
        for (auto it = m_mirrors.begin(); it != m_mirrors.end();) {
            RunMirrorPanel *panel = it.value();
            const auto found = panel ? m_commandsById.constFind(panel->commandId()) : m_commandsById.constEnd();
            if (found != m_commandsById.constEnd()) {
                panel->setName(found->name);
                panel->setFormattedOutput(found->formattedOutput && !(core::showsKipView(*found)));
                renamed = true;
                ++it;
            } else {
                it = m_mirrors.erase(it);
            }
        }
        m_dock->revalidate();
        if (renamed) {
            m_dock->refreshTabs();
        }
    }
    refreshOutputTabs();
    updateRunningCommandStatus();
    updateWelcomeScreenVisibility();
}

void MainWindow::updateWelcomeScreenVisibility()
{
    // Instalação limpa = nenhum comando e nenhuma pasta (uma pasta vazia num app em uso não conta).
    const bool isFreshInstall = m_commandsData.commands.isEmpty() && m_commandsData.folders.isEmpty();
    // Fechar a tela não a reabre com o app vazio; só handleShowWelcomeRequested() zera m_welcomeScreenDismissed.
    const bool showWelcome = (isFreshInstall && !m_welcomeScreenDismissed) || m_whatsNew;
    // A Saída começa recolhida na tela de boas-vindas; a expansão volta pelo primeiro comando executado.
    // Nas novidades não: recolher mexeria no layout de quem já usa o app.
    if (showWelcome && !m_whatsNew && m_terminalDrawer) {
        m_terminalDrawer->setExpanded(false);
    }
    setWelcomeMode(showWelcome);
    if (m_statusLine) {
        updateStatusLineVisibility();
    }
}

void MainWindow::updateStatusLineVisibility()
{
    if (m_statusLine) {
        m_statusLine->setVisible(!m_welcomeMode && !utils::tokens::flatChrome() && !(m_dock && m_dock->isOutputOnly()));
    }
    // Só a Saída: ela ocupa a janela até as bordas, sem moldura.
    if (m_content && m_content->layout()) {
        const bool bare = !m_welcomeMode && m_dock && m_dock->isOutputOnly();
        const bool flat = utils::tokens::flatChrome();
        // Compacto: só um respiro em volta; a perspectiva Terminal vai até as bordas.
        const int rim = utils::tokens::space(3);
        const QMargins margins = bare ? QMargins() : flat ? QMargins(rim, rim, rim, rim) : QMargins(16, 8, 16, 16);
        // Com o quadro na tela a margem é dele, não do conteúdo: assim as faixas de ícones encostam nas bordas.
        const bool boardShown = m_dock && !m_welcomeMode;
        m_content->layout()->setContentsMargins(boardShown ? QMargins() : margins);
        if (m_dock) {
            m_dock->setBoardMargins(margins);
        }
        m_content->layout()->setSpacing(flat ? 0 : 12);
        if (m_terminalDrawer) {
            m_terminalDrawer->setBare(bare);
        }
    }
}

void MainWindow::setWelcomeMode(bool welcome)
{
    m_welcomeMode = welcome;
    // A tela substitui o quadro inteiro; nenhum widget de dentro é escondido individualmente, então ao sair tudo volta
    // como estava.
    if (m_welcomeScreen) {
        m_welcomeScreen->setVisible(welcome);
    }
    if (m_dock) {
        m_dock->setVisible(!welcome);
    }
}

void MainWindow::handleWelcomeScreenClosed()
{
    m_welcomeScreenDismissed = true;
    m_whatsNew = false;
    updateWelcomeScreenVisibility();
}

void MainWindow::handleShowWelcomeRequested()
{
    // Reabre mesmo com comandos cadastrados, ao contrário de updateWelcomeScreenVisibility().
    m_welcomeScreenDismissed = false;
    if (m_welcomeScreen) {
        m_welcomeScreen->setUpdateMode(false);
    }
    setWelcomeMode(true);
}

void MainWindow::announceVersion(const QString &version)
{
    const QString path = core::bootStatePath(m_configManager.configDirPath());
    const core::BootState state = core::loadBootState(path);
    if (state.lastBootVersion == version) {
        return;
    }
    const bool hasData = !m_commandsData.commands.isEmpty() || !m_commandsData.folders.isEmpty();
    if (!core::hasVersionBump(state, version, hasData)) {
        core::saveBootState(path, {version});
        return;
    }
    // Só registra quando a tela aparecer: com "Iniciar visível" desligado o usuário pode nem abrir a janela neste boot.
    m_unseenVersion = version;
    m_whatsNew = true;
    if (m_welcomeScreen) {
        m_welcomeScreen->setUpdateMode(true);
    }
    updateWelcomeScreenVisibility();
    if (isVisible()) {
        markVersionSeen();
    }
}

void MainWindow::markVersionSeen()
{
    if (m_unseenVersion.isEmpty()) {
        return;
    }
    if (!core::saveBootState(core::bootStatePath(m_configManager.configDirPath()), {m_unseenVersion})) {
        utils::Logger::warning(kLogTag, QStringLiteral("Não foi possível gravar o boot-state.json."));
    }
    m_unseenVersion.clear();
}

void MainWindow::dismissWhatsNew()
{
    if (m_whatsNew) {
        handleWelcomeScreenClosed();
    }
}

void MainWindow::handleWelcomeHelpRequested(const QString &topicId)
{
    HelpDialog dialog(this);
    connect(&dialog, &HelpDialog::checkUpdatesRequested, this, [this, &dialog]() { showUpdateDialog(&dialog); });
    dialog.showTopic(topicId);
    dialog.exec();
}

void MainWindow::centerOnActiveScreen()
{
    const QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen) {
        return;
    }

    const QRect screenGeometry = screen->availableGeometry();
    QPoint target = screenGeometry.center() - rect().center();

    // WSLg multi-monitor pode dar coordenadas negativas/deslocadas: o canto superior esquerdo é clampado em
    // availableGeometry para a janela nunca sumir.
    const int maxX = screenGeometry.right() - qMin(width(), screenGeometry.width());
    const int maxY = screenGeometry.bottom() - qMin(height(), screenGeometry.height());
    target.setX(qBound(screenGeometry.left(), target.x(), qMax(screenGeometry.left(), maxX)));
    target.setY(qBound(screenGeometry.top(), target.y(), qMax(screenGeometry.top(), maxY)));

    move(target);
}

void MainWindow::handleCommandActivated(const QString &requestedId)
{
    const QString commandId = canonicalRunId(requestedId);
    // Rodar o comando que já tem várias execuções (botão, paleta) cria mais uma; a primeira se roda pela linha dela.
    if (commandId == requestedId && hasInstances(commandId) && !m_quietRun && !m_scheduledRun) {
        runNewInstance(commandId);
        return;
    }
    const auto it = m_commandsById.constFind(commandId);
    if (it == m_commandsById.constEnd()) {
        utils::Logger::warning(kLogTag, QStringLiteral("Comando '%1' não encontrado.").arg(commandId));
        return;
    }

    // CÓPIA, nunca referência para dentro de m_commandsById: o formulário de
    // parâmetros é um loop modal, e ao confirmar o índice é reconstruído (comandos
    // virtuais das ações apagados e recriados) — uma referência ficaria pendurada.
    const core::Command command = it.value();
    dismissWhatsNew(); // rodar algo com a tela aberta esconderia a saída

    if (m_instances.contains(commandId) && isCommandRunning(commandId)) {
        reconnectTerminalToCommand(commandId);
        return;
    }

    // Em execução em background: reconecta em vez de disparar outra por cima. Precisa checar o status Running além de
    // isTracked(), que continua true depois do fim do processo (o ProcessManager guarda o último até outra execução).
    if (m_processManager->isTracked(commandId)
        && m_processManager->statusOf(commandId) == engine::ProcessStatus::Running) {
        if (livesInPanel(commandId)) {
            revealCommandPanel(commandId); // o app já está aberto no painel dele
        } else {
            reconnectTerminalToCommand(commandId);
        }
        return;
    }

    // "Perguntar antes": só em execução manual; agendada/segundo plano segue direto.
    if (command.type == core::CommandType::Http && command.httpConfig && command.httpConfig->askFirst
        && !m_quietRun && !m_scheduledRun) {
        QuickHttpEditDialog dialog(command.name, *command.httpConfig, dialogParent());
        dialog.setAcceptText(utils::tr(QStringLiteral("http.ask_first.send")));
        if (dialog.exec() != QDialog::Accepted) {
            return;
        }
        core::Command edited = command;
        edited.httpConfig = dialog.config();
        for (core::Command &c : m_commandsData.commands) {
            if (c.id == commandId) {
                c.httpConfig = edited.httpConfig;
                persistCommands();
                break;
            }
        }
        promptParamsAndRun(edited);
        return;
    }

    promptParamsAndRun(command);
}

} // namespace kai::ui
