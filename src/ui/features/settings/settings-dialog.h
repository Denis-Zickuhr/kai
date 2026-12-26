#pragma once

#include <QMap>
#include <functional>
#include <optional>

#include "core/config-manager.h"
#include "core/store-model.h"
#include "ui/layout/layout-model.h"
#include "ui/shared/paged-dialog/paged-dialog.h"

namespace kai::ui {

class LayoutTab;

// Configurações Globais: as abas de features/settings/tabs/ como páginas de um PagedDialog. Aplicar/OK escrevem só os
// campos das páginas modificadas, por cima do que está salvo, e entregam o resultado a setApplyHandler().
class SettingsDialog : public PagedDialog {
    Q_OBJECT

public:
    struct Changes {
        core::SettingsData before;
        core::SettingsData after;
        std::optional<core::AiSettings> ai;                          // só se a página IA mudou
        std::optional<QVector<core::StoreProviderConfig>> providers; // só se a página Loja mudou
    };

    // `themesDirPath` é ThemeManager::themesDirPath() (destino do "Importar tema..."). `commandsData`/`collections` e
    // os callbacks de persistência alimentam a página Armazenamento: são referências ao estado vivo do MainWindow,
    // mutadas direto por ela (ação imediata, não presa ao OK/Cancelar).
    explicit SettingsDialog(const core::SettingsData &currentSettings,
                             const QStringList &availableThemeNames,
                             const QString &themesDirPath,
                             core::CommandsData &commandsData,
                             QVector<core::Collection> &collections,
                             std::function<void()> persistCommands,
                             std::function<void()> persistCollections,
                             QVector<core::Note> *notes = nullptr,
                             std::function<void()> persistNotes = {},
                             QWidget *parent = nullptr);

    // Grava o que mudou; false mantém o diálogo aberto com tudo pendente.
    void setApplyHandler(std::function<bool(const Changes &)> handler) { m_applyHandler = std::move(handler); }
    // De onde ler o estado salvo na hora de aplicar (padrão: o que o diálogo recebeu e já aplicou).
    void setBaselineSource(std::function<core::SettingsData()> source) { m_source = std::move(source); }

    // O estado salvo com os valores das páginas já abertas, aplicados ou não.
    core::SettingsData buildSettings() const;
    // Perfis de IA editados na página "IA" (ficam no ai.json, nunca no settings.json).
    core::AiSettings buildAiSettings() const;
    bool aiSettingsChanged() const;
    // Provedores da Kai Store (ficam no store-providers.json, nunca no settings.json) e se mudaram.
    QVector<core::StoreProviderConfig> buildStoreProviders() const;
    bool storeProvidersChanged() const;

    // Copia `sourcePath` para themesDirPath(), refaz o combo e seleciona o tema importado. Devolve o nome do tema
    // (basename sem extensão) ou vazio se falhar (arquivo inexistente, cópia falhou, colisão sem `overwriteExisting`).
    // Separado do clique para ser testável sem QFileDialog.
    QString importThemeFromPath(const QString &sourcePath, bool overwriteExisting);

    // O layout dos painéis de agora (a página Layout mostra e muda a grade dele).
    void setLayoutModel(const layout::LayoutModel &model);
    LayoutTab *layoutTab();

    // Linha da última busca de atualização (página Geral).
    void setUpdateStatus(const QString &text);
    // Situação de um atalho de captura ("screenshot.<id>"), mostrada ao lado do campo.
    void setScreenshotHotkeyStatus(const QString &id, const QString &text);

signals:
    void checkUpdatesRequested(bool includeBetas);
    // "Restaurar layout" (página Layout): quem abriu o diálogo devolve os painéis ao lugar padrão, na hora.
    void restoreLayoutRequested();
    void gridChangeRequested(int cols, int rows, int expansion);
    void zoneSpanRequested(int row, int col, int colSpan, int rowSpan);

protected:
    void beginApply() override;
    void pageCreated(ISettingsPage *page) override;
    bool commit(const QList<ISettingsPage *> &modified) override;

private:
    using Writer = std::function<void(QWidget *, core::SettingsData &)>;

    void registerPages(const QStringList &availableThemeNames);
    void addSettingsPage(const QString &id, const QString &group, const QString &titleKey, const QString &helpTopic,
                         std::function<QWidget *(QWidget *)> create, Writer write,
                         std::function<PageResult(QWidget *)> validate = {},
                         std::function<QByteArray(QWidget *)> extraState = {}, bool scrolls = true);
    PageResult checkDuplicateHotkeys(QWidget *page) const;
    // As páginas de captura dependem da chave "ativar", que fica na primeira.
    void syncCaptureEnabled();
    template <class Tab> Tab *createdTab(const QString &id) const
    {
        const ISettingsPage *p = page(id);
        return p ? static_cast<Tab *>(p->widget()) : nullptr;
    }
    // Re-escaneia m_themesDirPath por *.json e repopula o combo, preservando a seleção se ainda existir.
    void refreshThemeList();
    void handleImportThemeClicked();
    void showHelp(const QString &topicId);

    core::CommandsData &m_commandsData;
    QVector<core::Collection> &m_collections;
    std::function<void()> m_persistCommands;
    std::function<void()> m_persistCollections;
    QVector<core::Note> *m_notes = nullptr;
    std::function<void()> m_persistNotes;

    std::function<bool(const Changes &)> m_applyHandler;
    std::function<core::SettingsData()> m_source;
    core::SettingsData m_applied; // o último estado salvo que o diálogo conhece
    Changes m_draft;
    core::AiSettings m_originalAi;
    QVector<core::StoreProviderConfig> m_originalStoreProviders;
    QStringList m_writeOrder; // páginas que escrevem no settings.json
    QMap<QString, Writer> m_writers;
    QString m_themesDirPath;
    layout::LayoutModel m_layoutModel;
    bool m_hasLayoutModel = false;
    QString m_updateStatus;
    QMap<QString, QString> m_hotkeyStatus;
};

} // namespace kai::ui
