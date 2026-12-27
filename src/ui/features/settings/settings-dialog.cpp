#include "ui/features/settings/theme-picker.h"
#include "ui/features/settings/tabs/screenshot-tab.h"
#include "ui/features/settings/settings-dialog.h"
#include "core/update-model.h"
#include "ui/features/settings/tabs/layout-tab.h"
#include "ui/features/settings/tabs/shortcuts-tab.h"
#include "ui/features/settings/tabs/terminals-tab.h"
#include "ui/features/settings/tabs/actions-tab.h"
#include "ui/features/settings/tabs/kip-tab.h"
#include "ui/features/settings/tabs/store-tab.h"
#include "core/store-local.h"
#include "ui/features/settings/tabs/identification-tab.h"
#include "ui/features/settings/tabs/ai-tab.h"
#include "core/ai-conversation.h"
#include "ui/features/settings/tabs/notifications-tab.h"
#include "ui/features/settings/form-pages.h"
#include "ui/features/settings/settings-search-keys.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/help-dialog.h"
#include "ui/shared/paged-dialog/function-page.h"
#include "ui/shared/shortcut-capture-field.h"
#include "ui/shared/shortcuts-manager-widget.h"
#include "ui/shared/storage-manager-widget.h"
#include "ui/features/output/terminal-profiles-editor-widget.h"
#include "utils/translation-manager.h"

#include <QVBoxLayout>
#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QSlider>
#include <QSpinBox>
#include <QCheckBox>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QDir>
#include <QMessageBox>
#include "ui/shared/file-dialogs.h"

namespace kai::ui {

SettingsDialog::SettingsDialog(const core::SettingsData &currentSettings,
                                const QStringList &availableThemeNames,
                                const QString &themesDirPath,
                                core::CommandsData &commandsData,
                                QVector<core::Collection> &collections,
                                std::function<void()> persistCommands,
                                std::function<void()> persistCollections,
                                QVector<core::Note> *notes,
                                std::function<void()> persistNotes,
                                QWidget *parent)
    : PagedDialog(core::ConfigManager().configDirPath() + QStringLiteral("/settings-ui.json"), parent)
    , m_commandsData(commandsData)
    , m_collections(collections)
    , m_persistCommands(std::move(persistCommands))
    , m_persistCollections(std::move(persistCollections))
    , m_notes(notes)
    , m_persistNotes(std::move(persistNotes))
    , m_applied(currentSettings)
    , m_themesDirPath(themesDirPath)
{
    setWindowTitle(utils::tr(QStringLiteral("settings.title")));
    core::ConfigManager config;
    m_originalAi = config.loadAiSettings();
    m_originalStoreProviders = core::StoreLocalState(config.configDirPath()).loadProviders();
    registerPages(availableThemeNames);
    connect(this, &PagedDialog::helpRequested, this, &SettingsDialog::showHelp);
    finishSetup();
    centerOnParent(this);
}

void SettingsDialog::addSettingsPage(const QString &id, const QString &group, const QString &titleKey,
                                     const QString &helpTopic, std::function<QWidget *(QWidget *)> create, Writer write,
                                     std::function<PageResult(QWidget *)> validate,
                                     std::function<QByteArray(QWidget *)> extraState, bool scrolls)
{
    FunctionPage::Spec spec;
    spec.id = id;
    spec.groupId = group;
    spec.titleKey = titleKey;
    spec.helpTopic = helpTopic;
    spec.searchKeys = settingsSearchKeys(id);
    spec.scrolls = scrolls;
    spec.create = std::move(create);
    if (write || extraState) {
        spec.state = [this, write, extraState](QWidget *w) {
            QByteArray state;
            if (write) {
                core::SettingsData probe = m_applied;
                write(w, probe);
                state = QJsonDocument(core::ConfigManager::settingsToJson(probe)).toJson(QJsonDocument::Compact);
            }
            if (extraState) {
                state += extraState(w);
            }
            return state;
        };
        spec.apply = [this, write, validate](QWidget *w) {
            const PageResult result = validate ? validate(w) : PageResult{};
            if (result.ok && write) {
                write(w, m_draft.after);
            }
            return result;
        };
    }
    if (write) {
        m_writeOrder << id;
        m_writers.insert(id, std::move(write));
    }
    addPage(std::make_unique<FunctionPage>(std::move(spec)));
}

void SettingsDialog::registerPages(const QStringList &availableThemeNames)
{
    using Builder = FormPage *(*)(const core::SettingsData &, QWidget *);
    const auto group = [this](const char *id, const char *titleKey, const char *parent = "") {
        addGroup(QLatin1String(id), QLatin1String(titleKey), QLatin1String(parent));
    };
    const Writer writeForm = [](QWidget *w, core::SettingsData &s) { static_cast<FormPage *>(w)->write(s); };
    const auto form = [this, writeForm](const char *id, const char *groupId, const char *titleKey, const char *help,
                                        Builder build) {
        addSettingsPage(QLatin1String(id), QLatin1String(groupId), QLatin1String(titleKey), QLatin1String(help),
                        [this, build](QWidget *parent) { return build(m_applied, parent); }, writeForm);
    };

    group("application", "settings.nav.application");
    form("system", "application", "settings.page.system", "settings", &form_pages::system);
    form("window", "application", "settings.page.window", "settings", &form_pages::window);
    form("documents", "application", "settings.page.documents", "settings", &form_pages::documents);
    addSettingsPage(QStringLiteral("updates"), QStringLiteral("application"), QStringLiteral("settings.page.updates"),
        QStringLiteral("updates"),
        [this](QWidget *parent) {
            FormPage *page = form_pages::updates(m_applied, parent);
            page->findChild<QLabel *>(QStringLiteral("updatesStatusLabel"))->setText(m_updateStatus);
            connect(page->findChild<QPushButton *>(QStringLiteral("updatesCheckNowButton")), &QPushButton::clicked, this,
                    [this, page]() {
                        emit checkUpdatesRequested(
                            page->findChild<QCheckBox *>(QStringLiteral("updatesIncludeBetasField"))->isChecked());
                    });
            return page;
        },
        writeForm);
    addSettingsPage(QStringLiteral("notifications"), QStringLiteral("application"),
        QStringLiteral("settings.group.notifications"), QStringLiteral("notifications"),
        [this](QWidget *parent) { return new NotificationsTab(m_applied, parent); },
        [](QWidget *w, core::SettingsData &s) {
            auto *tab = static_cast<NotificationsTab *>(w);
            s.notificationsEnabled = tab->notificationsEnabledField()->isChecked();
            s.notifyOnCommandFailure = tab->notifyCommandFailureField()->isChecked();
            s.notifyOnBackgroundProcessCrash = tab->notifyBackgroundCrashField()->isChecked();
            s.notifyOnBackgroundProcessSuccess = tab->notifyBackgroundSuccessField()->isChecked();
            s.notifyOnConfigRecovered = tab->notifyConfigRecoveredField()->isChecked();
            s.notifyOnFirstErrorInFormattedOutput = tab->notifyFirstErrorInFormattedOutputField()->isChecked();
            s.notifyEvenWhenFocused = tab->notifyEvenWhenFocusedField()->isChecked();
        });

    group("appearance", "settings.nav.appearance");
    addSettingsPage(QStringLiteral("theme"), QStringLiteral("appearance"), QStringLiteral("settings.page.theme"),
        QStringLiteral("themes"),
        [this, availableThemeNames](QWidget *parent) {
            FormPage *page = form_pages::theme(m_applied, availableThemeNames, m_themesDirPath, parent);
            connect(page->findChild<QPushButton *>(QStringLiteral("themeImport")), &QPushButton::clicked, this,
                    &SettingsDialog::handleImportThemeClicked);
            return page;
        },
        writeForm);
    addSettingsPage(QStringLiteral("panels"), QStringLiteral("appearance"), QStringLiteral("settings.page.panels"),
        QStringLiteral("layout"),
        [this](QWidget *parent) {
            auto *tab = new LayoutTab(parent);
            if (m_hasLayoutModel) {
                tab->setLayoutModel(m_layoutModel);
            }
            connect(tab, &LayoutTab::restoreLayoutRequested, this, &SettingsDialog::restoreLayoutRequested);
            connect(tab, &LayoutTab::gridChangeRequested, this, &SettingsDialog::gridChangeRequested);
            connect(tab, &LayoutTab::zoneSpanRequested, this, &SettingsDialog::zoneSpanRequested);
            return tab;
        },
        {}, {}, [](QWidget *w) { return static_cast<LayoutTab *>(w)->gridState(); });
    form("actionbars", "appearance", "settings.page.actionbars", "layout", &form_pages::actionBars);

    group("tree", "settings.nav.tree");
    form("treebehavior", "tree", "settings.page.treebehavior", "organizing", &form_pages::treeBehavior);
    form("treelook", "tree", "settings.page.treelook", "layout", &form_pages::treeLook);
    addSettingsPage(QStringLiteral("identification"), QStringLiteral("tree"),
        QStringLiteral("settings.group.identification"), QStringLiteral("settings"),
        [this](QWidget *parent) { return new IdentificationTab(m_applied.identification, parent); },
        [](QWidget *w, core::SettingsData &s) { s.identification = static_cast<IdentificationTab *>(w)->settings(); });

    group("output", "settings.nav.output");
    form("outputview", "output", "settings.page.outputview", "output", &form_pages::outputView);
    form("outputtabs", "output", "settings.page.outputtabs", "output", &form_pages::outputTabs);

    group("keys", "settings.group.shortcuts");
    const auto shortcuts = [this](const char *id, const char *titleKey, int section, bool scrolls) {
        addSettingsPage(QLatin1String(id), QStringLiteral("keys"), QLatin1String(titleKey), QStringLiteral("shortcuts"),
            [this, section](QWidget *parent) { return new ShortcutsTab(m_applied, parent, section); },
            [](QWidget *w, core::SettingsData &s) { static_cast<ShortcutsTab *>(w)->writeTo(s); },
            [this](QWidget *w) { return checkDuplicateHotkeys(w); }, {}, scrolls);
    };
    shortcuts("globalshortcuts", "settings.page.globalshortcuts", ShortcutsTab::Global, true);
    shortcuts("shortcuts", "settings.page.appshortcuts", ShortcutsTab::App, false);

    group("execution", "settings.nav.execution");
    form("processes", "execution", "settings.page.processes", "runs", &form_pages::processes);
    form("languages", "execution", "settings.group.languages", "languages", &form_pages::languages);
    addSettingsPage(QStringLiteral("terminals"), QStringLiteral("execution"),
        QStringLiteral("settings.group.terminals"), QStringLiteral("terminal_targets"),
        [this](QWidget *parent) { return new TerminalsTab(m_applied, parent); },
        [](QWidget *w, core::SettingsData &s) {
            s.terminalProfiles = static_cast<TerminalsTab *>(w)->terminalProfilesEditor()->targets();
        });
    addSettingsPage(QStringLiteral("actions"), QStringLiteral("execution"), QStringLiteral("settings.page.actions"),
        QStringLiteral("organizing"),
        [this](QWidget *parent) {
            return new ActionsTab(m_applied.globalActions, m_commandsData.commands, m_commandsData.folders, parent);
        },
        [](QWidget *w, core::SettingsData &s) { s.globalActions = static_cast<ActionsTab *>(w)->globalActions(); });
    addSettingsPage(QStringLiteral("kip"), QStringLiteral("execution"), QStringLiteral("settings.group.kip"),
        QStringLiteral("kip"),
        [this](QWidget *parent) {
            auto *tab = new KipTab(m_applied.kip, parent);
            // Esquecer as respostas lembradas é imediato (como no Armazenamento): não espera o OK.
            connect(tab, &KipTab::clearRememberedRequested, this, [this, tab]() {
                int cleared = 0;
                for (core::Command &command : m_commandsData.commands) {
                    if (!command.kipLastValues.isEmpty()) {
                        command.kipLastValues = QJsonObject();
                        ++cleared;
                    }
                }
                if (cleared > 0 && m_persistCommands) {
                    m_persistCommands();
                }
                tab->showClearedCount(cleared);
            });
            return tab;
        },
        [](QWidget *w, core::SettingsData &s) { s.kip = static_cast<KipTab *>(w)->settings(); });

    group("screenshot", "settings.group.screenshot");
    const auto screenshot = [this](const char *id, const char *titleKey, int section) {
        addSettingsPage(QLatin1String(id), QStringLiteral("screenshot"), QLatin1String(titleKey),
            QStringLiteral("screenshot"),
            [this, section](QWidget *parent) {
                auto *tab = new ScreenshotTab(m_applied.screenshot, parent, section);
                for (auto it = m_hotkeyStatus.constBegin(); it != m_hotkeyStatus.constEnd(); ++it) {
                    tab->setHotkeyStatus(it.key(), it.value());
                }
                connect(tab, &ScreenshotTab::openShortcutsRequested, this,
                        [this]() { openPage(QStringLiteral("globalshortcuts")); });
                if (tab->enabledField()) {
                    connect(tab->enabledField(), &QCheckBox::toggled, this, &SettingsDialog::syncCaptureEnabled);
                }
                return tab;
            },
            [](QWidget *w, core::SettingsData &s) { static_cast<ScreenshotTab *>(w)->writeTo(s.screenshot); },
            [this](QWidget *w) { return checkDuplicateHotkeys(w); });
    };
    screenshot("capture", "settings.page.capture", ScreenshotTab::Capture);
    screenshot("captureshortcuts", "settings.page.globalshortcuts_capture", ScreenshotTab::Shortcuts);
    screenshot("capturesave", "settings.page.capturesave", ScreenshotTab::Saving);
    screenshot("captureeditor", "settings.page.captureeditor", ScreenshotTab::Editor);

    group("integrations", "settings.nav.integrations");
    group("ai", "settings.group.ai", "integrations");
    const auto ai = [this](const char *id, const char *titleKey, int section) {
        const auto make = [this, section](QWidget *parent) {
            const core::AiConversationStore store(core::ConfigManager().aiConversationsDirPath());
            auto *tab = new AiTab(m_originalAi, int(store.list().size()), parent, section);
            // Apagar o histórico é uma ação imediata (como limpar as respostas lembradas do KIP).
            connect(tab, &AiTab::clearConversationsRequested, this, [tab]() {
                core::AiConversationStore s(core::ConfigManager().aiConversationsDirPath());
                s.clearAll();
                tab->showClearedCount(0);
            });
            return tab;
        };
        addSettingsPage(QLatin1String(id), QStringLiteral("ai"), QLatin1String(titleKey), QStringLiteral("ai"), make, {},
            [this](QWidget *w) {
                if (!m_draft.ai) {
                    m_draft.ai = m_originalAi;
                }
                static_cast<AiTab *>(w)->writeTo(*m_draft.ai);
                return PageResult{};
            },
            [](QWidget *w) {
                return QJsonDocument(static_cast<AiTab *>(w)->settings().toJson(true)).toJson(QJsonDocument::Compact);
            });
    };
    ai("aiproviders", "settings.page.aiproviders", AiTab::Providers);
    ai("aiassistant", "settings.page.aiassistant", AiTab::Assistant);
    ai("aimcp", "settings.page.aimcp", AiTab::Mcp);
    addSettingsPage(QStringLiteral("store"), QStringLiteral("integrations"), QStringLiteral("settings.group.store"),
        QStringLiteral("store"),
        [this](QWidget *parent) { return new StoreTab(m_originalStoreProviders, parent); },
        {},
        [this](QWidget *w) {
            m_draft.providers = static_cast<StoreTab *>(w)->providers();
            return PageResult{};
        },
        [](QWidget *w) {
            QJsonArray providers;
            for (const core::StoreProviderConfig &p : static_cast<StoreTab *>(w)->providers()) {
                providers.append(p.toJson());
            }
            return QJsonDocument(providers).toJson(QJsonDocument::Compact);
        });

    group("data", "settings.nav.data");
    addSettingsPage(QStringLiteral("storage"), QStringLiteral("data"), QStringLiteral("settings.group.storage"),
        QStringLiteral("settings"),
        [this](QWidget *parent) {
            return new StorageManagerWidget(m_commandsData, m_collections, m_persistCommands, m_persistCollections,
                                            m_notes, m_persistNotes, parent);
        },
        {}, {}, {}, false);
}

void SettingsDialog::syncCaptureEnabled()
{
    bool enabled = m_applied.screenshot.enabled;
    if (auto *tab = createdTab<ScreenshotTab>(QStringLiteral("capture"))) {
        enabled = tab->enabledField()->isChecked();
    }
    for (const char *id : {"captureshortcuts", "capturesave", "captureeditor"}) {
        if (auto *tab = createdTab<ScreenshotTab>(QLatin1String(id))) {
            tab->setCaptureEnabled(enabled);
        }
    }
}

void SettingsDialog::pageCreated(ISettingsPage *)
{
    syncCaptureEnabled();
}

// A mesma combinação em duas ações globais (inclusive mostrar/ocultar e paleta) não registraria nenhuma.
PageResult SettingsDialog::checkDuplicateHotkeys(QWidget *page) const
{
    const core::SettingsData now = buildSettings();
    if (!now.screenshot.enabled) {
        return {};
    }
    QStringList sequences = now.screenshot.hotkeys.values();
    sequences << now.globalHotkey << now.paletteHotkey << now.aiChatHotkey;
    QStringList used;
    for (const QString &sequence : std::as_const(sequences)) {
        if (sequence.isEmpty()) {
            continue;
        }
        if (!used.contains(sequence)) {
            used << sequence;
            continue;
        }
        QWidget *field = nullptr;
        if (auto *screenshot = qobject_cast<ScreenshotTab *>(page)) {
            field = screenshot->fieldWithSequence(sequence);
        } else if (auto *shortcuts = qobject_cast<ShortcutsTab *>(page)) {
            for (ShortcutCaptureField *f :
                 {shortcuts->hotkeyField(), shortcuts->paletteHotkeyField(), shortcuts->aiChatHotkeyField()}) {
                if (f->keySequenceString() == sequence) {
                    field = f;
                }
            }
        }
        return {false, utils::tr(QStringLiteral("settings.screenshot.hotkey.status.duplicate")) + QStringLiteral(": ")
                           + sequence, field};
    }
    return {};
}

core::SettingsData SettingsDialog::buildSettings() const
{
    core::SettingsData settings = m_applied;
    for (const QString &id : m_writeOrder) {
        if (QWidget *w = page(id)->widget()) {
            m_writers.value(id)(w, settings);
        }
    }
    return settings;
}

void SettingsDialog::beginApply()
{
    m_draft = Changes{};
    m_draft.before = m_source ? m_source() : m_applied;
    m_draft.after = m_draft.before;
}

bool SettingsDialog::commit(const QList<ISettingsPage *> &modified)
{
    Q_UNUSED(modified)
    if (m_applyHandler && !m_applyHandler(m_draft)) {
        return false;
    }
    const Changes done = m_draft;
    m_applied = done.after;
    if (done.ai) {
        m_originalAi = *done.ai;
    }
    if (done.providers) {
        m_originalStoreProviders = *done.providers;
    }
    // A grade de painéis não vai para o settings.json: vale pelos sinais, só depois de tudo validado e gravado.
    if (auto *layout = createdTab<LayoutTab>(QStringLiteral("panels")); layout && layout->gridDirty()) {
        m_layoutModel = layout->draftModel();
        m_hasLayoutModel = true;
        layout->commitGrid();
    }
    // Tema, cantos, densidade e idioma mudam o que as páginas desenharam: são refeitas.
    if (done.after.activeTheme != done.before.activeTheme || done.after.uiCornerStyle != done.before.uiCornerStyle
        || done.after.uiBorderless != done.before.uiBorderless
        || done.after.uiDensity != done.before.uiDensity || done.after.language != done.before.language) {
        rebuildPages();
    }
    return true;
}

core::AiSettings SettingsDialog::buildAiSettings() const
{
    core::AiSettings settings = m_originalAi;
    for (const char *id : {"aiproviders", "aiassistant", "aimcp"}) {
        if (const auto *tab = createdTab<AiTab>(QLatin1String(id))) {
            tab->writeTo(settings);
        }
    }
    return settings;
}

bool SettingsDialog::aiSettingsChanged() const
{
    return buildAiSettings().toJson(true) != m_originalAi.toJson(true);
}

QVector<core::StoreProviderConfig> SettingsDialog::buildStoreProviders() const
{
    const auto *tab = createdTab<StoreTab>(QStringLiteral("store"));
    return tab ? tab->providers() : m_originalStoreProviders;
}

bool SettingsDialog::storeProvidersChanged() const
{
    const auto *p = page(QStringLiteral("store"));
    return p && p->isModified();
}

void SettingsDialog::setLayoutModel(const layout::LayoutModel &model)
{
    m_layoutModel = model;
    m_hasLayoutModel = true;
    if (auto *tab = createdTab<LayoutTab>(QStringLiteral("panels"))) {
        tab->setLayoutModel(model);
    }
}

LayoutTab *SettingsDialog::layoutTab()
{
    return static_cast<LayoutTab *>(ensurePage(QStringLiteral("panels")));
}

void SettingsDialog::setUpdateStatus(const QString &text)
{
    m_updateStatus = text;
    if (const auto *p = page(QStringLiteral("updates")); p && p->widget()) {
        p->widget()->findChild<QLabel *>(QStringLiteral("updatesStatusLabel"))->setText(text);
    }
}

void SettingsDialog::setScreenshotHotkeyStatus(const QString &id, const QString &text)
{
    m_hotkeyStatus.insert(id, text);
    if (auto *tab = createdTab<ScreenshotTab>(QStringLiteral("captureshortcuts"))) {
        tab->setHotkeyStatus(id, text);
    }
}

void SettingsDialog::showHelp(const QString &topicId)
{
    HelpDialog help(this);
    help.showTopic(topicId);
    connect(&help, &HelpDialog::checkUpdatesRequested, this,
            [this]() { emit checkUpdatesRequested(buildSettings().updates.includeBetas.value_or(false)); });
    help.exec();
}

void SettingsDialog::refreshThemeList()
{
    const ISettingsPage *themePage = page(QStringLiteral("theme"));
    if (!themePage || !themePage->widget()) {
        return;
    }
    auto *themeField = themePage->widget()->findChild<ThemePicker *>(QStringLiteral("themeField"));

    QStringList names;
    const QDir dir(m_themesDirPath);
    for (const QFileInfo &info : dir.entryInfoList({QStringLiteral("*.json")}, QDir::Files)) {
        names << info.baseName();
    }
    if (names.isEmpty()) {
        names << QStringLiteral("dracula");
    }
    themeField->setThemes(names);
}

QString SettingsDialog::importThemeFromPath(const QString &sourcePath, bool overwriteExisting)
{
    if (sourcePath.isEmpty() || !QFile::exists(sourcePath) || m_themesDirPath.isEmpty()) {
        return QString();
    }

    QDir().mkpath(m_themesDirPath);
    const QString baseName = QFileInfo(sourcePath).fileName();
    const QString destPath = QDir(m_themesDirPath).filePath(baseName);

    auto *themeField = ensurePage(QStringLiteral("theme"))->findChild<ThemePicker *>(QStringLiteral("themeField"));

    if (QDir::cleanPath(sourcePath) == QDir::cleanPath(destPath)) {
        refreshThemeList();
        const QString themeName = QFileInfo(destPath).baseName();
        themeField->setCurrentTheme(themeName);
        return themeName;
    }

    if (QFile::exists(destPath)) {
        if (!overwriteExisting) {
            return QString();
        }
        QFile::remove(destPath);
    }

    if (!QFile::copy(sourcePath, destPath)) {
        return QString();
    }

    refreshThemeList();
    const QString themeName = QFileInfo(destPath).baseName();
    themeField->setCurrentTheme(themeName);
    return themeName;
}

void SettingsDialog::handleImportThemeClicked()
{
    const QString sourcePath = pickOpenFile(this,
        utils::tr(QStringLiteral("settings.theme.import.dialog_title")),
        utils::tr(QStringLiteral("settings.theme.import.filter")));
    if (sourcePath.isEmpty()) {
        return;
    }

    const QString destPath = QDir(m_themesDirPath).filePath(QFileInfo(sourcePath).fileName());
    bool overwrite = true;
    if (QFile::exists(destPath) && QDir::cleanPath(sourcePath) != QDir::cleanPath(destPath)) {
        overwrite = confirmYesNo(this,
            utils::tr(QStringLiteral("settings.theme.import.overwrite.title")),
            utils::tr(QStringLiteral("settings.theme.import.overwrite.body")).arg(QFileInfo(destPath).fileName()));
        if (!overwrite) {
            return;
        }
    }

    const QString imported = importThemeFromPath(sourcePath, overwrite);
    if (imported.isEmpty()) {
        QMessageBox::warning(this,
            utils::tr(QStringLiteral("settings.theme.import.failed.title")),
            utils::tr(QStringLiteral("settings.theme.import.failed.body")));
    }
}

} // namespace kai::ui
