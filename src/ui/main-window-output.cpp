
#include "core/folder-actions.h"

#include "ui/main-window.h"

#include "ui/layout/dock-host.h"

#include "utils/path-format.h"

#include "ui/app-stylesheet.h"

#if defined(Q_OS_WIN)
#include <windows.h>
#include <dwmapi.h>
#endif

#include <QClipboard>

#include "ui/shared/lucide-icons.h"

#include <QMessageBox>

#include <QSaveFile>

#include <QApplication>

#include "ui/features/docs/document-panel.h"
#include "ui/features/output/output-tabs-bar.h"

#include "ui/shared/token-style.h"
#include "ui/shared/welcome-screen.h"

#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include "ui/shared/tray-menu.h"

#include "ui/shared/file-dialogs.h"

namespace kai::ui {

namespace {
constexpr const char *kLogTag = "MainWindow";
}

void MainWindow::handleThemeReloaded(const utils::ResolvedTheme &theme)
{
    // Os tokens vêm antes do QSS: todo widget que lê cor/métrica tem de ver o tema recém-carregado.
    utils::tokens::publishTheme(theme.variables);

    utils::Logger::info(kLogTag, QStringLiteral("Aplicando tema '%1' (live reload).").arg(theme.name));
    // A camada moderna (raio, elevação, tipografia, scrollbars, seleção) vai depois do tema do core para sobrescrevê-lo.
    setStyleSheet(themeStyleSheet(theme.qss));
    applyWindowBackdrop(this);
    // Widgets com estilo local ligado aos tokens (bindTokenStyle) só pegam o tema novo assim; sem isto uma troca de tema
    // pelo live reload ou pela IA deixava caixas, listas e cards com a cor do tema anterior.
    refreshTokenStyles();
    if (m_dock) {
        m_dock->refreshFloatingStyle();
    }
    // O leitor de docs monta paleta e QSS na construção/refreshStyle(); sem isto a bandeja, a IA e o live reload o
    // deixavam com as cores do tema anterior (ex.: fundo escuro do kai-material sob o xmas-light).
    if (m_documentPanel) {
        m_documentPanel->refreshStyle();
    }
    m_terminalDrawer->applyThemeVariables(theme.variables);
    if (m_processListDialog) {
        m_processListDialog->applyThemeVariables(theme.variables);
    }
    if (m_statusLine) {
        m_statusLine->applyTheme();
    }
    if (m_topBar) {
        m_topBar->refreshStyle();
    }
    // A tela de boas-vindas monta o estilo na construção, com um accent de fallback.
    if (m_welcomeScreen) {
        m_welcomeScreen->applyTheme();
    }
    // Reaplica o estilo das abas das pastas raiz, que só era montado na construção.
    syncPanelBarHeights();
    // Os ícones dos grupos de ações são neutros; o accent fica para seleção e ação primária.
    const QColor neutralIconColor(utils::tokens::mutedFg());
    if (m_actionSidebar) {
        m_actionSidebar->applyAccentColor(neutralIconColor);
    }
    if (m_expandCollapseBar) {
        m_expandCollapseBar->applyAccentColor(neutralIconColor);
    }
    if (m_itemActionsBar) {
        m_itemActionsBar->applyAccentColor(neutralIconColor);
    }
    // Reconstrói a árvore: os ícones recoloridos com o accent (IconPickerWidget::iconForName) só pegam a nova cor assim.
    if (m_commandTree) {
        m_commandTree->setData(m_commandsData.folders, m_commandsData.commands, m_collections, m_notes);
        m_commandTree->refreshTreeConnectorColor(QColor(utils::tokens::accent()));
    }
}

void MainWindow::loadConfig()
{
    m_commandsData = m_configManager.loadCommands();
    m_docUsage = m_configManager.loadDocUsage();
    m_paletteUsage = m_configManager.loadPaletteUsage();
    m_treeViews = m_configManager.loadTreeViews();
    m_collections = m_configManager.loadCollections();
    m_notes = m_configManager.loadNotes();
    core::bindPendingCollectionReferences(m_commandsData.commands, m_collections);
    m_cronScheduler.reschedule(m_commandsData.commands);

    const core::SettingsData settings = m_configManager.loadSettings();
    applyActiveEnvironment();
    // Antes de qualquer comando poder rodar: restaura as dinâmicas com EnvExtractor::persist da sessão anterior.
    m_envManager.seedPersistedDynamicVars(m_configManager.loadPersistedDynamicVars());
    m_envManager.seedSecretDynamicVarKeys(m_configManager.loadSecretDynamicVarKeys());

    // Não há botão para reabrir: a Saída sempre nasce expandida.
    m_terminalDrawer->setExpanded(true);
    if (settings.commandsCollapsed) {
        m_restoringUiState = true;
        setCommandsCollapsed(true);
        m_restoringUiState = false;
    }

    reloadCommandTree();
}

void MainWindow::appendToCommandLog(const QString &commandId, const QString &text)
{
    QString &log = m_commandLogs[commandId];
    const bool fresh = log.isEmpty();
    if (fresh) {
        m_commandLogDroppedLines.remove(commandId); // log novo (a execução limpou o anterior): o aviso de descarte recomeça
        m_commandLogTotal.remove(commandId);
        const int generation = ++m_commandLogGeneration[commandId];
        // A tela deste comando já foi limpa pela execução: o que entrar nela agora é deste log novo.
        if (m_terminalDrawer && m_terminalDrawer->currentCommandId() == commandId && m_terminalDrawer->shownTotal() == 0) {
            m_terminalDrawer->markShown(0, generation);
        }
    }
    log += text;
    if (core::isProfileShellCommandId(commandId) && text.contains(QLatin1Char('\x07'))) {
        trackShellCwd(commandId);
    }
    m_commandLogTotal[commandId] += text.size();
    if (m_terminalDrawer) {
        m_terminalDrawer->outputTabs()->markActivity(commandId);
        m_terminalDrawer->feedTerminal(commandId, m_commandLogGeneration.value(commandId), text, fresh);
    }

    // Limita o buffer por comando (configurável em Configurações → Saída): descarta o início, mantém o fim. Corta numa
    // QUEBRA DE LINHA (nada de linha pela metade no começo) e conta as linhas descartadas, para a reexibição avisar; passa
    // do teto, corta até 90% dele de uma vez (uma linha nova não repetia o corte, e o custo, a cada acréscimo).
    if (log.size() > m_outputMaxLogSizeChars) {
        qsizetype cut = log.size() - static_cast<qsizetype>(m_outputMaxLogSizeChars * 0.9);
        const qsizetype lineEnd = log.indexOf(QLatin1Char('\n'), cut);
        if (lineEnd >= 0) {
            cut = lineEnd + 1;
        }
        int dropped = 0;
        for (qsizetype i = 0; i < cut; ++i) {
            if (log.at(i) == QLatin1Char('\n')) {
                ++dropped;
            }
        }
        m_commandLogDroppedLines[commandId] += dropped;
        // Um programa de tela cheia entra na tela alternativa uma vez só, no começo: se o corte levou essa entrada, ela
        // volta, senão a tela reconstruída acumula quadros na tela principal.
        const QStringView removed = QStringView(log).left(cut);
        const bool altScreen = removed.lastIndexOf(QLatin1String("\x1b[?1049h"))
            > removed.lastIndexOf(QLatin1String("\x1b[?1049l"));
        log.remove(0, cut);
        if (altScreen) {
            log.prepend(QLatin1String("\x1b[?1049h"));
        }
    }
}

void MainWindow::reconnectTerminalToCommand(const QString &commandId)
{
    const bool switched = m_terminalDrawer->currentCommandId() != commandId;
    m_connectedTerminalCommandId = commandId;
    // Troca a SESSÃO de texto da Saída: o texto de cada comando recente fica montado (documento, saída formatada, rolagem), então
    // voltar a um comando não reimprime o log (parse ANSI, cards, layout), que era o que pesava. Abaixo se vê o que falta.
    m_terminalDrawer->setCurrentCommandId(commandId);

    const QString storedLog = m_commandLogs.value(commandId);
    const qint64 total = m_commandLogTotal.value(commandId);
    const int generation = m_commandLogGeneration.value(commandId);
    const qint64 shown = m_terminalDrawer->shownTotal();
    enum class Fill { Nothing, Delta, Full };
    Fill fill = Fill::Full;
    // Em dia (a sessão tem tudo) ou falta só o final (texto que entrou enquanto o comando não estava na tela); refaz por inteiro
    // se a sessão é nova, se o log foi refeito (outra geração) ou se o que falta já saiu do log guardado pelo teto.
    if (!storedLog.isEmpty() && shown > 0 && m_terminalDrawer->sessionGeneration() == generation && shown <= total) {
        const qint64 missing = total - shown;
        if (missing == 0) {
            fill = Fill::Nothing;
        } else if (missing <= storedLog.size()) {
            fill = Fill::Delta;
        }
    }
    if (fill == Fill::Full) {
        m_terminalDrawer->clear();
    }
    // O painel zera o que não é da sessão (HTTP, JSON...) ao trocar de comando: o que for do novo é reaplicado abaixo.
    const bool reapply = switched || fill != Fill::Nothing;
    // Prompt "user@<caminho>": diretório de execução do comando, senão o do projeto ativo.
    {
        QString dir;
        const auto wdIt = m_commandsById.constFind(commandId); // inclui o comando virtual de uma ação
        if (wdIt != m_commandsById.constEnd()) {
            dir = m_pipeline->effectiveWorkingDir(*wdIt, m_envManager);
        }
        if (dir.trimmed().isEmpty()) {
            dir = m_envManager.interpolate(QStringLiteral("{{PROJECT_DIR}}"));
            if (dir.contains(QStringLiteral("{{"))) {
                dir.clear();
            }
        }
        // Sem fallback para o CWD: seria o caminho de instalação do próprio Kai, enganoso. Vazio mostra só o usuário.
        m_terminalDrawer->setWorkingDirectory(dir.trimmed());
    }

    const auto it = m_commandsById.constFind(commandId);
    const QString displayName = runDisplayName(commandId);

    // Terminal interativo: o corpo do painel vira o terminal real do comando (cada
    // comando tem o seu emulador, guardado entre trocas; ver OutputPanel::showTerminal).
    const bool isKip = (it != m_commandsById.constEnd()) && core::showsKipView(*it);
    const bool isInteractive = (it != m_commandsById.constEnd())
        && it->type == core::CommandType::Command && it->interactiveTerminal && !isKip;
    m_terminalDrawer->setInteractiveMode(isInteractive);
    m_terminalDrawer->setStdoutTabVisible(
        it == m_commandsById.constEnd() || it->type != core::CommandType::Http);
    m_terminalDrawer->setFormattedOutputEnabled(
        it != m_commandsById.constEnd() && it->formattedOutput && !isKip);

    m_terminalDrawer->setCommandName(displayName);
    if (isInteractive) {
        // o terminal é refeito abaixo; a vista de texto escondida não recebe nada
    } else if (fill == Fill::Full) {
        // O log guardado já obedece ao teto das Configurações → Saída (appendToCommandLog), então é ele inteiro que volta. Se o
        // teto descartou o começo, um aviso no topo diz quantas linhas.
        const int droppedLines = m_commandLogDroppedLines.value(commandId);
        if (droppedLines > 0 && !storedLog.isEmpty()) {
            m_terminalDrawer->appendNotice(
                utils::tr(QStringLiteral("output.log_truncated")).arg(droppedLines).arg(m_outputMaxLogSizeChars / 1024)
                    + QLatin1Char('\n'));
        }
        // A sessão começa no total já descartado pelo teto: ao aplicar o log guardado inteiro ela chega ao total do log.
        m_terminalDrawer->markShown(qMax<qint64>(0, total - storedLog.size()), generation);
        m_terminalDrawer->appendRawText(storedLog, false);
        // appendRawText só enfileira (coalescing de 16ms). Sem o flush, uma reconexão imediata (ex.: showEvent()
        // reselecionando o primeiro item) rodaria clear() antes do timer e apagaria o histórico enfileirado, sem nada
        // que o repopule (reselecionar o mesmo item não reemite currentItemChanged).
        m_terminalDrawer->flushPendingOutput();
        m_terminalDrawer->scrollToEndWhenLoaded(); // um log recarregado mostra o fim
    } else if (fill == Fill::Delta) {
        m_terminalDrawer->appendRawText(storedLog.right(total - shown), false);
        m_terminalDrawer->flushPendingOutput();
    }
    if (isInteractive && reapply) {
        m_terminalDrawer->showTerminal(commandId, generation, storedLog);
    }

    // "Ver JSON" só para HTTP: em logs de shell a detecção por conteúdo dava falso positivo (a Saída formatada cobre
    // esse caso).
    if (!reapply) {
        // nada mudou na tela: o JSON, as abas HTTP e o motivo de "pulado" já estão como estavam
    } else if (it != m_commandsById.constEnd() && it->type == core::CommandType::Http) {
        m_terminalDrawer->setJsonAvailable(m_commandLogs.value(commandId));
    } else {
        m_terminalDrawer->setJsonAvailable(QString());
    }

    // Restaura as abas Headers/JSON de um comando HTTP já executado (só eram populadas ao vivo). Uma execução pulada
    // por condição mostra o painel "não executada", mesmo havendo resultado em cache de uma rodada anterior.
    if (!reapply) {
        // idem
    } else if (m_skippedReason.contains(commandId)) {
        m_terminalDrawer->setSkipped(true, m_skippedReason.value(commandId));
    } else if (m_lastHttpResult.contains(commandId)) {
        m_terminalDrawer->setHttpResult(m_lastHttpResult.value(commandId));
    }
    if (const auto wait = m_httpWaits.constFind(commandId); wait != m_httpWaits.constEnd()) {
        m_terminalDrawer->setHttpWaiting(wait->startedAt, wait->timeoutSec);
    } else {
        m_terminalDrawer->clearHttpWaiting();
    }

    // O estado de colapso da Saída persiste entre trocas de comando: não expandir aqui.

    // O input vale para um processo em background rastreado ou um runner do pipeline deste comando (registry por id).
    const bool runningInManager = m_processManager->isTracked(commandId)
        && m_processManager->statusOf(commandId) == engine::ProcessStatus::Running;
    const bool runningInPipeline = runnerFor(commandId) != nullptr;
    const bool stillRunning = runningInManager || runningInPipeline;
    m_terminalDrawer->setInputEnabled(stillRunning);
    if (isInteractive) {
        m_terminalDrawer->setInteractiveAcceptingInput(stillRunning);
    }

    if (runningInPipeline) {
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Running);
    } else if (stillRunning) {
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Background);
    } else if (m_skippedReason.contains(commandId)) {
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Skipped);
    } else if (m_failedCommandIds.contains(commandId)) {
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Failed);
    } else {
        m_terminalDrawer->setExecutionStatus(ExecutionStatus::Success);
    }

    // A sessão KIP sobrevive ao fim do processo (o estado final fica visível até rodar de novo); o badge reflete o desfecho.
    if (isKip) {
        engine::KipSession *session = kipSessionFor(commandId);
        m_terminalDrawer->bindKipSession(commandId, session);
        m_terminalDrawer->setInputEnabled(false);
        if (session && !runningInPipeline) {
            switch (session->state()) {
            case core::KipSessionState::Finished: m_terminalDrawer->setExecutionStatus(ExecutionStatus::Success); break;
            case core::KipSessionState::Cancelled: m_terminalDrawer->setExecutionStatus(ExecutionStatus::Idle); break;
            case core::KipSessionState::Unsupported:
            case core::KipSessionState::ProtocolError:
            case core::KipSessionState::Failed: m_terminalDrawer->setExecutionStatus(ExecutionStatus::Failed); break;
            default: break;
            }
        }
    } else {
        m_terminalDrawer->clearKip();
    }

    if (hasOutputToShow(commandId)) {
        ensureOutputTab(commandId);
    } else {
        refreshOutputTabs();
    }
}

engine::ProcessRunner *MainWindow::runnerForCommandId(const QString &commandId) const
{
    if (commandId.isEmpty()) {
        return nullptr;
    }
    engine::ProcessRunner *r = runnerFor(commandId);
    if (!r) {
        r = m_processManager->runnerFor(commandId);
    }
    return r;
}

void MainWindow::clearOutputPanel()
{
    m_terminalDrawer->clearKip();
    m_terminalDrawer->clear();
    m_terminalDrawer->setCommandName(QString());
    m_terminalDrawer->setExecutionStatus(ExecutionStatus::Idle);
    m_terminalDrawer->setInputEnabled(false);
    m_terminalDrawer->setInteractiveMode(false);
    m_terminalDrawer->setStdoutTabVisible(true);
    m_terminalDrawer->setInteractiveAcceptingInput(false);
    m_connectedTerminalCommandId.clear();
}

void MainWindow::handleTerminalCloseRequested()
{
    // Só limpa a Saída; o processo, se estiver em background, continua rodando.
    const QString closedId = m_connectedTerminalCommandId;
    clearOutputPanel();
    if (!closedId.isEmpty()) {
        m_outputTabOrder.removeAll(closedId);
    }
    refreshOutputTabs();
}

// Há algo para mostrar na saída deste comando? (log guardado, processo vivo ou sessão KIP.)
bool MainWindow::hasOutputToShow(const QString &commandId) const
{
    return !m_commandLogs.value(commandId).isEmpty() || isCommandRunning(commandId) || kipSessionFor(commandId) != nullptr;
}

void MainWindow::ensureOutputTab(const QString &commandId)
{
    if (commandId.isEmpty() || !m_commandsById.contains(commandId) || livesInPanel(commandId)) {
        return;
    }
    m_closedInstances.remove(commandId); // reabriu a saída: a execução não sai mais sozinha
    if (!m_outputTabOrder.contains(commandId)) {
        m_outputTabOrder.append(commandId);
    }
    refreshOutputTabs();
}

void MainWindow::setTreeTabsPosition(const QString &position)
{
    core::SettingsData settings = m_configManager.loadSettings();
    settings.treeTabsPosition = position;
    m_configManager.saveSettings(settings);
    m_treeTabsPosition = position;
    m_commandTree->setTabsPosition(position);
}

void MainWindow::setTreeSideTabsWidth(int width)
{
    core::SettingsData settings = m_configManager.loadSettings();
    settings.treeSideTabsWidth = width;
    m_configManager.saveSettings(settings);
    m_treeSideTabsWidth = width;
}

void MainWindow::populateTreeTabsPositionMenu(QMenu *menu)
{
    QMenu *positions = menu->addMenu(utils::tr(QStringLiteral("output_tabs.menu.position")));
    for (const char *position : {"top", "bottom", "left", "right"}) {
        const QString value = QString::fromLatin1(position);
        QAction *action = positions->addAction(utils::tr(QStringLiteral("settings.output.tabs_position.") + value));
        action->setCheckable(true);
        action->setChecked(m_treeTabsPosition == value);
        connect(action, &QAction::triggered, this, [this, value]() { setTreeTabsPosition(value); });
    }
}

void MainWindow::setOutputOptions(const QString &tabsPosition, bool hideFinished)
{
    core::SettingsData settings = m_configManager.loadSettings();
    settings.outputTabsPosition = tabsPosition;
    settings.outputHideFinished = hideFinished;
    m_configManager.saveSettings(settings);
    m_outputTabsPosition = tabsPosition;
    m_outputHideFinished = hideFinished;
    m_terminalDrawer->setTabsPosition(tabsPosition);
    refreshOutputTabs();
}

void MainWindow::refreshOutputTabs()
{
    if (!m_terminalDrawer) {
        return;
    }
    updateFocusActions();
    if (m_commandTree) {
        m_commandTree->setShownCommand(m_connectedTerminalCommandId);
    }
    // A saída que está na tela sempre tem guia (um comando em segundo plano que volta a falar depois de a guia ser
    // fechada, por exemplo), mas um comando selecionado que nunca rodou não ganha uma.
    const QString shown = m_connectedTerminalCommandId;
    if (!shown.isEmpty() && !m_outputTabOrder.contains(shown) && m_commandsById.contains(shown) && hasOutputToShow(shown)) {
        m_outputTabOrder.append(shown);
    }
    // Um comando apagado (ou uma ação de pasta que deixou de existir) sai da barra, mesmo com log: sem o comando a
    // guia só teria o id como nome e não poderia ser focada.
    const auto gone = [this](const QString &id) { return !m_commandsById.contains(id) && !isCommandRunning(id); };
    const bool shownIsGone = m_outputTabOrder.contains(shown) && gone(shown);
    m_outputTabOrder.removeIf(gone);
    if (shownIsGone) {
        clearOutputPanel();
        if (m_commandTree) {
            m_commandTree->setShownCommand(QString());
        }
    }
    m_outputTabOrder.removeIf([this](const QString &id) { return livesInPanel(id); });
    if (m_outputHideFinished) {
        // Só o que terminou bem (ou foi pulado) e não está na tela: uma falha continua à vista.
        m_outputTabOrder.removeIf([this](const QString &id) {
            return id != m_connectedTerminalCommandId && !isCommandRunning(id) && !m_failedCommandIds.contains(id)
                && hasOutputToShow(id);
        });
    }
    QVector<OutputTabInfo> tabs;
    for (const QString &id : std::as_const(m_outputTabOrder)) {
        OutputTabInfo info;
        info.id = id;
        info.terminal = core::isProfileShellCommandId(id);
        info.pinned = m_pinnedTerminals.contains(id);
        info.title = runDisplayName(id);
        info.instance = m_instances.contains(id) || hasInstances(id);
        info.startedAt = m_runSince.value(id);
        QString where;
        if (const auto actionIds = core::parseFolderActionCommandId(id)) {
            where = folderDisplayName(actionIds->folderId);
            if (!where.isEmpty()) {
                info.title += QStringLiteral(" · ") + where;
            }
        }
        const bool running = isCommandRunning(id);
        const engine::KipSession *kip = kipSessionFor(id);
        if (running) {
            info.status = kip && kip->screen().awaitingInput() ? OutputTabStatus::Waiting : OutputTabStatus::Running;
        } else if (m_skippedReason.contains(id)) {
            info.status = OutputTabStatus::Skipped;
        } else if (m_failedCommandIds.contains(id)) {
            info.status = OutputTabStatus::Failed;
        } else if (hasOutputToShow(id)) {
            info.status = OutputTabStatus::Success;
        }
        info.tooltip = info.title + QLatin1Char('\n') + OutputTabsBar::statusText(info.status);
        tabs.append(info);
    }
    OutputTabsBar *bar = m_terminalDrawer->outputTabs();
    bar->setTabs(tabs);
    bar->setCurrent(m_connectedTerminalCommandId);
}

void MainWindow::activateOutputTab(const QString &tabId)
{
    const QString commandId = tabId; // cópia: o sinal pode apontar para dados da barra, que a seleção abaixo reconstrói
    if (!m_commandsById.contains(commandId)) {
        return;
    }
    // Sem o foco inteligente a guia não mexe na árvore.
    if (!m_smartFocus) {
        if (m_connectedTerminalCommandId != commandId) {
            reconnectTerminalToCommand(commandId);
        }
        if (core::parseFolderActionCommandId(commandId)) {
            m_commandTree->setFocusedAction(commandId);
        }
        revealViewQuietly(layout::view_id::kOutput);
        refreshOutputTabs();
        return;
    }
    if (const auto actionIds = core::parseFolderActionCommandId(commandId)) {
        // A seleção da pasta traz o documento dela; a saída da ação é reconectada depois, para passar à frente.
        m_commandTree->selectCommand(actionIds->folderId);
        if (m_connectedTerminalCommandId != commandId) {
            reconnectTerminalToCommand(commandId);
        }
        m_commandTree->setFocusedAction(commandId);
        revealViewQuietly(layout::view_id::kOutput);
        return;
    }
    // Se já era o item atual, ou não está na árvore (oculto, filtrado), a seleção não reconecta sozinha.
    const bool selected = m_commandTree->selectCommand(commandId);
    if (!selected || m_connectedTerminalCommandId != commandId) {
        reconnectTerminalToCommand(commandId);
    }
    revealViewQuietly(layout::view_id::kOutput);
}

// "Mostrar saída" (botão do grupo Execução ou menu do item): conecta a Saída ao comando (ou mostra o painel do app KIP),
// sem executar nem selecionar.
void MainWindow::showCommandOutput(const QString &commandId)
{
    if (livesInPanel(commandId)) {
        revealCommandPanel(commandId);
        return;
    }
    if (m_connectedTerminalCommandId != commandId) {
        reconnectTerminalToCommand(commandId);
    }
    revealViewQuietly(layout::view_id::kOutput);
    refreshOutputTabs();
}

void MainWindow::closeOutputTab(const QString &tabId)
{
    const QString commandId = tabId; // cópia (ver activateOutputTab)
    const int index = m_outputTabOrder.indexOf(commandId);
    if (index < 0) {
        return;
    }
    m_outputTabOrder.removeAt(index);
    if (m_pinnedTerminals.remove(commandId)) {
        savePinnedState(); // fechar a guia (ou `exit`) desafixa
    }
    if (m_commandTree->focusedAction() == commandId) {
        m_commandTree->setFocusedAction(QString());
    }
    if (commandId == m_connectedTerminalCommandId) {
        // Fechou a guia da tela: vai para a vizinha (a anterior, se era a última).
        if (m_outputTabOrder.isEmpty()) {
            clearOutputPanel();
            refreshOutputTabs();
        } else {
            activateOutputTab(m_outputTabOrder.at(qMin(index, int(m_outputTabOrder.size()) - 1)));
        }
    } else {
        refreshOutputTabs();
    }
    m_terminalDrawer->dropTerminalFor(commandId);
    if (m_instances.contains(commandId)) {
        removeInstance(commandId); // a instância sai com a guia (rodando, só quando terminar)
    }
    // Fechar um terminal encerra a sessão dele (nos comandos o processo continua). Só depois de a tela sair da guia:
    // o refresh do kill recolocaria a guia em exibição até o processo morrer.
    if (core::isProfileShellCommandId(commandId) && isCommandRunning(commandId)) {
        handleKillCommandRequested(commandId, true);
    }
}

void MainWindow::cycleOutputTab(int direction)
{
    const int count = int(m_outputTabOrder.size());
    if (count == 0) {
        return;
    }
    const int current = m_outputTabOrder.indexOf(m_connectedTerminalCommandId);
    const int next = current < 0 ? (direction > 0 ? 0 : count - 1) : (current + direction + count) % count;
    activateOutputTab(m_outputTabOrder.at(next));
}

void MainWindow::showOutputTabMenu(const QString &commandId, const QPoint &globalPos)
{
    if (!m_commandsById.contains(commandId)) {
        return;
    }
    // O clique direito não traz a guia para a tela; só "Mostrar na árvore" a ativa.
    const bool running = isCommandRunning(commandId);
    const bool othersExist = m_outputTabOrder.size() > 1;
    bool anyFinished = false;
    for (const QString &id : std::as_const(m_outputTabOrder)) {
        anyFinished = anyFinished || !isCommandRunning(id);
    }

    const QColor accent(utils::tokens::accent());
    QMenu menu(this);
    QAction *stopAction = menu.addAction(LucideIcons::icon(QStringLiteral("square"), QColor(utils::tokens::warningFg()), 16),
                                         utils::tr(QStringLiteral("output_tabs.menu.stop")));
    stopAction->setEnabled(running);
    QAction *rerunAction = menu.addAction(LucideIcons::icon(QStringLiteral("play"), QColor(utils::tokens::successFg()), 16),
                                          utils::tr(QStringLiteral("output_tabs.menu.rerun")));
    rerunAction->setEnabled(!running);
    QAction *treeAction = menu.addAction(LucideIcons::icon(QStringLiteral("folder-search"), accent, 16),
                                         utils::tr(QStringLiteral("output_tabs.menu.show_in_tree")));
    QAction *panelAction = menu.addAction(LucideIcons::icon(QStringLiteral("panel-right"), accent, 16),
                                          utils::tr(QStringLiteral("output_tabs.menu.open_panel")));
    QAction *pinAction = nullptr;
    QAction *renameAction = nullptr;
    if (core::isProfileShellCommandId(commandId)) {
        const bool pinned = m_pinnedTerminals.contains(commandId);
        pinAction = menu.addAction(LucideIcons::icon(pinned ? QStringLiteral("pin-off") : QStringLiteral("pin"), accent, 16),
                                   utils::tr(pinned ? QStringLiteral("output_tabs.menu.unpin")
                                                    : QStringLiteral("output_tabs.menu.pin")));
        renameAction = menu.addAction(LucideIcons::icon(QStringLiteral("pencil"), accent, 16),
                                      utils::tr(QStringLiteral("output_tabs.menu.rename")));
    }
    menu.addSeparator();
    QAction *closeAction = menu.addAction(LucideIcons::icon(QStringLiteral("x"), accent, 16),
                                          utils::tr(QStringLiteral("output_tabs.menu.close")));
    QAction *closeOthersAction = menu.addAction(utils::tr(QStringLiteral("output_tabs.menu.close_others")));
    closeOthersAction->setEnabled(othersExist);
    QAction *closeFinishedAction = menu.addAction(utils::tr(QStringLiteral("output_tabs.menu.close_finished")));
    closeFinishedAction->setEnabled(anyFinished);
    menu.addSeparator();
    // Limpar, copiar e exportar agem sobre o log da guia clicada, não sobre o que o painel mostra.
    const QColor muted(utils::tokens::mutedFg());
    const bool hasLog = !m_commandLogs.value(commandId).isEmpty();
    QAction *clearAction = menu.addAction(LucideIcons::icon(QStringLiteral("trash-2"), muted, 15),
                                          utils::tr(QStringLiteral("output.menu.clear")));
    QAction *copyAction = menu.addAction(LucideIcons::icon(QStringLiteral("clipboard-copy"), muted, 15),
                                         utils::tr(QStringLiteral("output.menu.copy_all")));
    QAction *exportAction = menu.addAction(LucideIcons::icon(QStringLiteral("download"), muted, 15),
                                           utils::tr(QStringLiteral("output.menu.export_to_file")));
    QAction *noteAction = menu.addAction(LucideIcons::icon(QStringLiteral("notebook-pen"), muted, 15),
                                         utils::tr(QStringLiteral("output.menu.save_as_note")));
    noteAction->setEnabled(!m_commandLogs.value(commandId).isEmpty());
    clearAction->setEnabled(hasLog);
    copyAction->setEnabled(hasLog);
    exportAction->setEnabled(hasLog);
    menu.addSeparator();
    m_terminalDrawer->embeddedPanel()->fillOptionsMenu(&menu);

    QAction *chosen = menu.exec(globalPos);
    if (!chosen) {
        return;
    }
    auto plainLog = [this, commandId]() { return plainLogFor(commandId); };
    if (renameAction && chosen == renameAction) {
        promptRenameTerminal(commandId);
    } else if (pinAction && chosen == pinAction) {
        setTerminalPinned(commandId, !m_pinnedTerminals.contains(commandId));
    } else if (chosen == panelAction) {
        openRunPanel(commandId);
    } else if (chosen == clearAction) {
        if (commandId == m_connectedTerminalCommandId) {
            m_terminalDrawer->embeddedPanel()->clearAll();
        }
        discardStoredOutput(commandId);
    } else if (chosen == noteAction) {
        saveOutputAsNote(commandId);
    } else if (chosen == copyAction) {
        QGuiApplication::clipboard()->setText(plainLog());
    } else if (chosen == exportAction) {
        const auto cmdIt = m_commandsById.constFind(commandId);
        const QString baseName = cmdIt != m_commandsById.constEnd() ? cmdIt->name : QStringLiteral("saida");
        const QString suggested = QStringLiteral("%1_%2.log")
            .arg(baseName, QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HHmmss")));
        const QString path = pickSaveFile(this, utils::tr(QStringLiteral("output.export.dialog_title")), suggested,
                                          utils::tr(QStringLiteral("output.export.filter")));
        if (!path.isEmpty()) {
            QSaveFile file(path);
            if (!file.open(QIODevice::WriteOnly) || file.write(plainLog().toUtf8()) < 0 || !file.commit()) {
                QMessageBox::warning(this, utils::tr(QStringLiteral("output.export.dialog_title")),
                    utils::tr(QStringLiteral("output.export.failed")));
            }
        }
    } else if (chosen == stopAction) {
        handleKillCommandRequested(commandId, false);
    } else if (chosen == rerunAction) {
        handleCommandActivated(commandId);
    } else if (chosen == treeAction) {
        activateOutputTab(commandId);
        m_commandTree->setFocus();
    } else if (chosen == closeAction) {
        closeOutputTab(commandId);
    } else if (chosen == closeOthersAction) {
        for (const QString &id : QStringList(m_outputTabOrder)) {
            if (id != commandId) {
                closeOutputTab(id);
            }
        }
    } else if (chosen == closeFinishedAction) {
        for (const QString &id : QStringList(m_outputTabOrder)) {
            if (!isCommandRunning(id)) {
                closeOutputTab(id);
            }
        }
    }
}

void MainWindow::discardStoredOutput(const QString &commandId)
{
    if (commandId.isEmpty()) {
        return;
    }
    m_commandLogs[commandId].clear();
    m_commandLogDroppedLines.remove(commandId);
    m_commandLogTotal.remove(commandId);
    ++m_commandLogGeneration[commandId];
    if (m_terminalDrawer) {
        m_terminalDrawer->dropSessionFor(commandId); // o texto montado dele (se não é o da tela) deixa de valer
    }
    m_lastHttpResult.remove(commandId);
    m_skippedReason.remove(commandId);
    refreshOutputTabs();
}

} // namespace kai::ui
