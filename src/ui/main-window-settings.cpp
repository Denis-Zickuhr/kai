

#include "ui/shared/top-utility-bar.h"
#include "ui/shared/global-hotkey-registry.h"
#include "ui/main-window.h"
#include "ui/features/updates/update-auto-check.h"
#include "ui/features/updates/update-dialog.h"
#include "core/store-local.h"
#include "ui/features/docs/document-panel.h"
#include "ui/features/store/store-window.h"

#include "ui/layout/dock-host.h"
#include "ui/layout/layout-controller.h"

#include "ui/features/ai/ai-chat-window.h"

#include "ui/features/ai/mcp-bridge.h"

#include "utils/asset-paths.h"
#include "utils/path-format.h"

#if defined(Q_OS_WIN)
#include <windows.h>
#include <dwmapi.h>
#endif

#include <QMessageBox>

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <QApplication>

#include "ui/features/settings/settings-dialog.h"
#include "ui/shared/dialog-utils.h"
#include "engine/update-applier.h"
#include "ui/features/environments/environment-manager-dialog.h"

#include "utils/translation-manager.h"
#include "utils/autostart-manager.h"
#include "utils/scoped-timer.h"

#include <optional>

namespace kai::ui {

namespace {
constexpr const char *kLogTag = "MainWindow";
}

void MainWindow::trackScreenChanges()
{
    const auto markChange = [this]() { m_lastScreenChange.restart(); };
    const auto watchScreen = [this, markChange](QScreen *screen) {
        connect(screen, &QScreen::geometryChanged, this, markChange);
        markChange();
    };
    for (QScreen *screen : QGuiApplication::screens()) {
        connect(screen, &QScreen::geometryChanged, this, markChange);
    }
    connect(qGuiApp, &QGuiApplication::screenAdded, this, watchScreen);
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, markChange);
    connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, markChange);
}

void MainWindow::handleTrayIconActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::Trigger) {
        // Trocar de monitor ou fechar a tampa faz o Windows recriar a bandeja, o que chega aqui como um "clique" falso.
        if (m_lastScreenChange.isValid() && m_lastScreenChange.elapsed() < 3000) {
            utils::Logger::info(kLogTag,
                QStringLiteral("Ativação da bandeja ignorada logo após mudança de tela."));
            return;
        }
        toggleVisibility();
    }
}

QStringList MainWindow::availableThemeNames() const
{
    QStringList names;
    const QDir themesDir(m_themeManager->themesDirPath());
    for (const QFileInfo &info : themesDir.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        names << info.baseName();
    }
    if (names.isEmpty()) {
        names << QStringLiteral("dracula");
    }
    return names;
}

QStringList MainWindow::bundledThemeNames() const
{
    QStringList names;
    const QString dir = utils::assetDir(QStringLiteral("themes"));
    for (const QFileInfo &info : QDir(dir).entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        names << info.baseName();
    }
    return names;
}

QJsonObject MainWindow::themeDocument(const QString &name) const
{
    QFile file(QDir(m_themeManager->themesDirPath()).filePath(name + QStringLiteral(".json")));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

bool MainWindow::saveThemeFromAgent(const QString &name, const QJsonObject &doc, QString &error)
{
    QDir dir(m_themeManager->themesDirPath());
    if (!dir.mkpath(QStringLiteral("."))) {
        error = QStringLiteral("The themes folder could not be created.");
        return false;
    }
    QSaveFile file(dir.filePath(name + QStringLiteral(".json")));
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(doc).toJson(QJsonDocument::Indented)) < 0 || !file.commit()) {
        error = QStringLiteral("The theme file could not be written.");
        return false;
    }
    return true;
}

bool MainWindow::applySettingsFromAgent(const core::SettingsData &newSettings, QString &error)
{
    const core::SettingsData old = m_configManager.loadSettings();
    if (!m_configManager.saveSettings(newSettings)) {
        error = QStringLiteral("The settings could not be saved.");
        return false;
    }
    m_outputMaxLogSizeChars = qMax(1, newSettings.outputMaxLogSizeKb) * 1024;
    applyGlobalHotkeys();
    if (m_updateAutoCheck) {
        m_updateAutoCheck->refresh();
    }
    if (newSettings.smartFocus != old.smartFocus) {
        m_smartFocus = newSettings.smartFocus;
        m_commandTree->setOutputMarksEnabled(!m_smartFocus);
        m_commandTree->refreshRowMarks();
    }
    m_inlineActions = newSettings.inlineActions;
    m_outputHideFinished = newSettings.outputHideFinished;
    m_outputTabsPosition = newSettings.outputTabsPosition;
    m_terminalDrawer->setTabsPosition(newSettings.outputTabsPosition);
    m_treeTabsPosition = newSettings.treeTabsPosition;
    m_commandTree->setTabsPosition(m_treeTabsPosition);
    m_treeSideTabsAutoWidth = newSettings.treeSideTabsAutoWidth;
    m_treeSideTabsWidth = newSettings.treeSideTabsWidth;
    m_commandTree->setSideTabsWidth(m_treeSideTabsAutoWidth, m_treeSideTabsWidth);
    refreshOutputTabs();
    m_commandTree->setInlineActionsEnabled(m_inlineActions);
    if (m_documentPanel) {
        m_documentPanel->setAutoLoadRemoteImages(newSettings.autoLoadRemoteImages);
    }
    core::setKipSettings(newSettings.kip);
    if (!(newSettings.identification == old.identification)) {
        core::setIdentificationSettings(newSettings.identification);
        m_commandTree->setData(m_commandsData.folders, m_commandsData.commands, m_collections, m_notes);
    }
    if (newSettings.activeTheme != old.activeTheme && !m_themeManager->loadTheme(newSettings.activeTheme)) {
        utils::Logger::warning(kLogTag, QStringLiteral("Tema '%1' não pôde ser carregado (pedido da IA).").arg(newSettings.activeTheme));
    }
    if (newSettings.uiDensity != old.uiDensity || newSettings.uiCornerStyle != old.uiCornerStyle
        || newSettings.uiBorderless != old.uiBorderless || newSettings.uiAcrylic != old.uiAcrylic
        || newSettings.treeConnectorStyle != old.treeConnectorStyle || newSettings.treeLook != old.treeLook || newSettings.treeFolderCards != old.treeFolderCards || newSettings.autoHideOnFocusLoss != old.autoHideOnFocusLoss) {
        applyAppearanceSettings();
    }
    if (newSettings.commandsBackgroundImage != old.commandsBackgroundImage
        || newSettings.commandsBackgroundOpacity != old.commandsBackgroundOpacity) {
        m_commandTree->setBackground(newSettings.commandsBackgroundImage, newSettings.commandsBackgroundOpacity);
    }
    if (newSettings.windowMode != old.windowMode || newSettings.windowWidth != old.windowWidth
        || newSettings.windowHeight != old.windowHeight) {
        if (isFullScreen() || isMaximized()) {
            showNormal();
        }
        applyWindowGeometryPreference();
    }
    if (newSettings.language != old.language) {
        utils::TranslationManager::instance().loadLanguage(newSettings.language);
    }
    if (newSettings.autostart != old.autostart
        && !utils::AutostartManager::setEnabled(newSettings.autostart, QCoreApplication::applicationFilePath())) {
        utils::Logger::warning(kLogTag, QStringLiteral("Não foi possível alterar o autostart do Kai (pedido da IA)."));
    }
    if (newSettings.shortcuts != old.shortcuts) {
        setupActionShortcuts();
    }
    if (newSettings.executionActionsPlacement != old.executionActionsPlacement
        || newSettings.displayActionsPlacement != old.displayActionsPlacement
        || newSettings.itemActionsPlacement != old.itemActionsPlacement
        || newSettings.inlineActions != old.inlineActions
        || newSettings.showHiddenCommands != old.showHiddenCommands) {
        applyActionGroupPlacement();
    }
    return true;
}

void MainWindow::handleSettingsRequested()
{
    const core::SettingsData currentSettings = m_configManager.loadSettings();
    std::optional<utils::ScopedTimer> buildTimer(std::in_place, kLogTag, QStringLiteral("Configurações (construção)"));
    SettingsDialog dialog(currentSettings, availableThemeNames(), m_themeManager->themesDirPath(),
        m_commandsData, m_collections,
        [this]() { persistCommands(); }, [this]() { persistCollections(); },
        &m_notes, [this]() { persistNotes(); }, this);
    const QString updateStateFile = core::updateStatePath(m_configManager.configDirPath());
    dialog.setUpdateStatus(updateStatusText(core::loadUpdateState(updateStateFile)));
    connect(&dialog, &SettingsDialog::checkUpdatesRequested, this, [this, &dialog, updateStateFile](bool betas) {
        showUpdateDialog(&dialog, betas);
        dialog.setUpdateStatus(updateStatusText(core::loadUpdateState(updateStateFile)));
    });
    const auto showHotkeyStatus = [this, &dialog]() {
        for (const QString &id : core::ScreenshotSettings::hotkeyIds()) {
            QString text;
            // Chaves: settings.screenshot.hotkey.status.registered não aparece; in_use|unsupported|duplicate|invalid sim.
            switch (m_hotkeys->status(QStringLiteral("screenshot.") + id)) {
            case GlobalHotkeyRegistry::Status::InUse: text = utils::tr(QStringLiteral("settings.screenshot.hotkey.status.in_use")); break;
            case GlobalHotkeyRegistry::Status::Unsupported: text = utils::tr(QStringLiteral("settings.screenshot.hotkey.status.unsupported")); break;
            case GlobalHotkeyRegistry::Status::DuplicateInKai: text = utils::tr(QStringLiteral("settings.screenshot.hotkey.status.duplicate")); break;
            case GlobalHotkeyRegistry::Status::Invalid: text = utils::tr(QStringLiteral("settings.screenshot.hotkey.status.invalid")); break;
            default: break;
            }
            dialog.setScreenshotHotkeyStatus(id, text);
        }
    };
    showHotkeyStatus();
    // Restaurar o layout vale na hora, independente do OK/Cancelar.
    connect(&dialog, &SettingsDialog::restoreLayoutRequested, this, [this, &dialog]() {
        restoreDefaultLayout();
        if (m_dock) {
            dialog.setLayoutModel(m_dock->model());
        }
    });
    // A grade só vale ao aplicar.
    if (m_dock) {
        dialog.setLayoutModel(m_dock->model());
        connect(&dialog, &SettingsDialog::gridChangeRequested, this,
                [this](int cols, int rows, int expansion) { m_dock->setGrid(cols, rows, layout::Expansion(expansion)); });
        connect(&dialog, &SettingsDialog::zoneSpanRequested, this,
                [this](int row, int col, int colSpan, int rowSpan) { m_dock->setZoneSpan(layout::Zone{row, col}, colSpan, rowSpan); });
    }

    dialog.setBaselineSource([this]() { return m_configManager.loadSettings(); });
    dialog.setApplyHandler([this, &dialog, &showHotkeyStatus](const SettingsDialog::Changes &changes) {
        if (!applySettingsChanges(changes, &dialog)) {
            return false;
        }
        showHotkeyStatus();
        return true;
    });

    buildTimer.reset();
    dialog.exec();
}

bool MainWindow::applySettingsChanges(const SettingsDialog::Changes &changes, QWidget *dialogParent)
{
    const core::SettingsData &currentSettings = changes.before;
    const core::SettingsData &newSettings = changes.after;
    if (!m_configManager.saveSettings(newSettings)) {
        QMessageBox::warning(dialogParent, utils::tr(QStringLiteral("mainwindow.settings.title")),
            utils::tr(QStringLiteral("mainwindow.settings.save_failed")));
        return false;
    }
    m_outputMaxLogSizeChars = qMax(1, newSettings.outputMaxLogSizeKb) * 1024;
    applyGlobalHotkeys();
    if (m_updateAutoCheck) {
        m_updateAutoCheck->refresh();
    }
    m_smartFocus = newSettings.smartFocus;
    refreshDocSources();
    m_commandTree->setOutputMarksEnabled(!m_smartFocus);
    m_inlineActions = newSettings.inlineActions;
    m_outputHideFinished = newSettings.outputHideFinished;
    m_outputTabsPosition = newSettings.outputTabsPosition;
    m_terminalDrawer->setTabsPosition(newSettings.outputTabsPosition);
    m_treeTabsPosition = newSettings.treeTabsPosition;
    m_commandTree->setTabsPosition(m_treeTabsPosition);
    m_treeSideTabsAutoWidth = newSettings.treeSideTabsAutoWidth;
    m_treeSideTabsWidth = newSettings.treeSideTabsWidth;
    m_commandTree->setSideTabsWidth(m_treeSideTabsAutoWidth, m_treeSideTabsWidth);
    refreshOutputTabs();
    m_commandTree->setInlineActionsEnabled(m_inlineActions);
    if (m_documentPanel) {
        m_documentPanel->setAutoLoadRemoteImages(newSettings.autoLoadRemoteImages);
    }
    OutputPanel::ViewOptions view;
    view.lineNumbers = newSettings.outputLineNumbers;
    view.wrapLines = newSettings.outputWrap;
    view.timestamps = newSettings.outputTimestamps;
    view.autoScroll = newSettings.outputAutoScroll;
    view.compact = newSettings.outputCompact;
    view.fontPointSize = newSettings.outputFontSize;
    m_terminalDrawer->setViewOptions(view);
    m_commandTree->refreshRowMarks();
    // Perfis de IA ficam no ai.json (chaves de API), nunca no settings.json.
    if (changes.ai) {
        if (!m_configManager.saveAiSettings(*changes.ai)) {
            QMessageBox::warning(this, utils::tr(QStringLiteral("mainwindow.settings.title")),
                utils::tr(QStringLiteral("mainwindow.settings.save_failed")));
        }
        refreshAiAvailability();
    }
    if (changes.providers) {
        if (!core::StoreLocalState(m_configManager.configDirPath()).saveProviders(*changes.providers)) {
            QMessageBox::warning(this, utils::tr(QStringLiteral("mainwindow.settings.title")),
                utils::tr(QStringLiteral("mainwindow.settings.save_failed")));
        }
        refreshStoreAvailability();
    }
    core::setKipSettings(newSettings.kip);
    const bool identificationChanged = !(newSettings.identification == currentSettings.identification);
    core::setIdentificationSettings(newSettings.identification);
    m_globalActions = newSettings.globalActions;
    rebuildActionCommands();
    m_commandTree->setGlobalActions(m_globalActions);
    if (identificationChanged) {
        m_commandTree->setData(m_commandsData.folders, m_commandsData.commands, m_collections, m_notes);
    }

    if (newSettings.activeTheme != currentSettings.activeTheme) {
        if (!m_themeManager->loadTheme(newSettings.activeTheme)) {
            utils::Logger::warning(kLogTag,
                QStringLiteral("Tema '%1' não pôde ser carregado após alteração em Configurações.")
                    .arg(newSettings.activeTheme));
        }
    }

    if (newSettings.uiDensity != currentSettings.uiDensity
        || newSettings.uiCornerStyle != currentSettings.uiCornerStyle
        || newSettings.uiBorderless != currentSettings.uiBorderless
        || newSettings.treeConnectorStyle != currentSettings.treeConnectorStyle
        || newSettings.treeLook != currentSettings.treeLook
        || newSettings.treeFolderCards != currentSettings.treeFolderCards
        || newSettings.autoHideOnFocusLoss != currentSettings.autoHideOnFocusLoss) {
        applyAppearanceSettings();
    }

    if (newSettings.commandsBackgroundImage != currentSettings.commandsBackgroundImage
        || newSettings.commandsBackgroundOpacity != currentSettings.commandsBackgroundOpacity) {
        if (m_commandTree) {
            m_commandTree->setBackground(newSettings.commandsBackgroundImage,
                                         newSettings.commandsBackgroundOpacity);
        }
    }

    if (newSettings.windowMode != currentSettings.windowMode
        || newSettings.windowWidth != currentSettings.windowWidth
        || newSettings.windowHeight != currentSettings.windowHeight) {
        // Sai de maximizada/tela cheia antes, senão um resize seria ignorado.
        if (isFullScreen() || isMaximized()) {
            showNormal();
        }
        applyWindowGeometryPreference();
    }

    // Widgets já construídos só refletem o novo idioma após reiniciar: oferece o reinício.
    if (newSettings.language != currentSettings.language) {
        utils::TranslationManager::instance().loadLanguage(newSettings.language);
        offerRestart(dialogParent);
    }

    // Só quando o valor muda, para não reescrever o .desktop/registro à toa.
    if (newSettings.autostart != currentSettings.autostart) {
        const bool ok = utils::AutostartManager::setEnabled(
            newSettings.autostart, QCoreApplication::applicationFilePath());
        if (!ok) {
            utils::Logger::warning(kLogTag,
                QStringLiteral("Não foi possível %1 o autostart do Kai neste sistema.")
                    .arg(newSettings.autostart ? QStringLiteral("habilitar") : QStringLiteral("desabilitar")));
        }
    }

    setupActionShortcuts();
    // Condicional: applyActionGroupPlacement() remonta os containers de ícones e faz o layout "pular".
    if (newSettings.executionActionsPlacement != currentSettings.executionActionsPlacement
        || newSettings.displayActionsPlacement != currentSettings.displayActionsPlacement
        || newSettings.itemActionsPlacement != currentSettings.itemActionsPlacement
        || newSettings.inlineActions != currentSettings.inlineActions
        || newSettings.showHiddenCommands != currentSettings.showHiddenCommands) {
        applyActionGroupPlacement();
    }

    utils::Logger::info(kLogTag, QStringLiteral("Configurações globais atualizadas."));
    return true;
}

void MainWindow::offerRestart(QWidget *dialogParent)
{
#if defined(Q_OS_WIN)
    QMessageBox::information(dialogParent, utils::tr(QStringLiteral("settings.title")),
        utils::tr(QStringLiteral("settings.language_restart")));
#else
    if (!confirmYesNo(dialogParent, utils::tr(QStringLiteral("settings.restart.title")),
                      utils::tr(QStringLiteral("settings.restart.body")))) {
        return;
    }
    const QString appImage = qEnvironmentVariable("APPIMAGE");
    const QString path = appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
    if (!engine::startAfterExit(path, QCoreApplication::applicationPid())) {
        utils::Logger::warning(kLogTag, QStringLiteral("Não foi possível agendar o reinício do Kai."));
        return;
    }
    QMetaObject::invokeMethod(this, &MainWindow::quitApplication, Qt::QueuedConnection);
#endif
}

void MainWindow::applyActiveEnvironment()
{
    const core::SettingsData settings = m_configManager.loadSettings();
    QMap<QString, QString> vars;
    for (const core::Environment &e : settings.environments) {
        if (e.id == settings.activeEnvironmentId) {
            vars = e.vars;
            break;
        }
    }
    m_envManager.setGlobalVars(vars);
    refreshDocSources(); // o diretório da documentação pode depender das variáveis
    // O ativo mudou por outro caminho (a bandeja, a paleta, a importação): o painel Variáveis acompanha.
    if (m_environmentsPanel && !m_savingEnvironmentsFromPanel) {
        m_environmentsPanel->setData(settings.environments, settings.activeEnvironmentId);
    }
}

bool MainWindow::anyStoreProviderEnabled() const
{
    for (const core::StoreProviderConfig &p : core::StoreLocalState(m_configManager.configDirPath()).loadProviders()) {
        if (p.enabled) {
            return true;
        }
    }
    return false;
}

void MainWindow::refreshStoreAvailability()
{
    m_storeAvailable = anyStoreProviderEnabled();
    // Sem provedor o item "Loja" some e a janela aberta se fecha.
    if (m_topBar) {
        m_topBar->setStoreVisible(m_storeAvailable);
    }
    if (m_storeWindow && !m_storeAvailable) {
        m_storeWindow->close();
    }
    if (m_storeWindow) {
        m_storeWindow->setProviders(core::StoreLocalState(m_configManager.configDirPath()).loadProviders());
    }
}

void MainWindow::showStore()
{
    if (!m_storeAvailable) {
        return;
    }
    if (!m_storeWindow) {
        StoreWindow::Host host;
        host.configDir = m_configManager.configDirPath();
        host.install = [this](const core::StoreInstallRequest &request, QString &message) {
            return installStorePackage(request, message);
        };
        host.uninstall = [this](const QString &folderId, QString &message) { return uninstallStorePackage(folderId, message); };
        host.commands = [this]() { return m_commandsData; };
        m_storeWindow = new StoreWindow(core::StoreLocalState(m_configManager.configDirPath()).loadProviders(), host, this);
    }
    m_storeWindow->show();
    m_storeWindow->raise();
    m_storeWindow->activateWindow();
}

void MainWindow::refreshAiAvailability()
{
    const core::AiSettings ai = m_configManager.loadAiSettings();
    m_aiConfigured = ai.isConfigured();
    // Sem provedor o painel do chat deixa de existir.
    if (m_dock) {
        m_dock->revalidate();
    }
    // A ponte MCP só escuta com a opção ligada.
    if (m_mcpBridge) {
        m_mcpBridge->apply(ai);
    }
    if (m_aiChat) {
        m_aiChat->reloadProfiles();
    }
}

void MainWindow::showAiChat()
{
    if (!m_aiConfigured) {
        return;
    }
    m_layoutController->focusView(layout::view_id::kAiChat);
}

void MainWindow::showAiChatFromAnywhere()
{
    if (!m_aiConfigured) {
        return;
    }
    showAndRaise("ai chat");
    showAiChat();
}

void MainWindow::handleEnvironmentSelected(const QString &environmentId)
{
    core::SettingsData settings = m_configManager.loadSettings();
    if (settings.activeEnvironmentId == environmentId) {
        return;
    }
    settings.activeEnvironmentId = environmentId;
    if (!m_configManager.saveSettings(settings)) {
        utils::Logger::warning(kLogTag, QStringLiteral("Falha ao persistir o environment ativo."));
        return;
    }
    applyActiveEnvironment();
    utils::Logger::info(kLogTag,
        QStringLiteral("Environment ativo alterado para '%1'.").arg(environmentId));
}

QStringList MainWindow::availableDynamicVarNames() const
{
    QStringList names;
    const QMap<QString, QMap<QString, QString>> all = m_envManager.allDynamicVars();
    for (auto scopeIt = all.constBegin(); scopeIt != all.constEnd(); ++scopeIt) {
        names += scopeIt.value().keys();
    }
    names.removeDuplicates();
    return names;
}

void MainWindow::handleManageEnvironmentsRequested()
{
    showAndRaise("manage environments");
    if (m_layoutController) {
        m_layoutController->focusView(layout::view_id::kVariables);
    }
    if (m_environmentsPanel) {
        const core::SettingsData settings = m_configManager.loadSettings();
        m_environmentsPanel->setData(settings.environments, settings.activeEnvironmentId);
    }
}

void MainWindow::saveEnvironmentsFromPanel()
{
    if (!m_environmentsPanel) {
        return;
    }
    core::SettingsData settings = m_configManager.loadSettings();
    settings.environments = m_environmentsPanel->environments();
    settings.activeEnvironmentId = m_environmentsPanel->activeEnvironmentId();
    if (!m_configManager.saveSettings(settings)) {
        QMessageBox::warning(this, utils::tr(QStringLiteral("env.manage.title")),
            utils::tr(QStringLiteral("mainwindow.error.save_environments")));
        return;
    }
    m_savingEnvironmentsFromPanel = true;
    applyActiveEnvironment();
    m_savingEnvironmentsFromPanel = false;
    utils::Logger::info(kLogTag, QStringLiteral("Environments atualizados pelo painel Variáveis."));
}

} // namespace kai::ui
