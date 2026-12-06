#pragma once

#include <QMenu>
#include <QString>
#include <QStringList>

namespace kai::ui {

// Menu de contexto da bandeja. Só desenha e emite sinais: quem o possui
// (MainWindow) entrega o estado atual em rebuild() a cada abertura e liga os
// sinais aos slots que já existem. Toda ação aqui é pedida pelo usuário.
class TrayMenu : public QMenu {
    Q_OBJECT
public:
    struct State {
        int runningCount = 0;
        bool screenshotEnabled = false;
        bool aiChatEnabled = false; // só com provedor de IA configurado
        QStringList recentCaptures; // caminhos, a mais nova primeiro
        QString updateVersion; // versão nova conhecida pela busca automática; vazio = sem item
        bool notificationsEnabled = false;
        QStringList environmentIds;
        QStringList environmentNames;
        QString activeEnvironmentId;
        QStringList themes;
        QString activeTheme;
        // Comandos executados há pouco (mais recente primeiro), para rodar de novo com um clique.
        QStringList recentIds;
        QStringList recentNames;
    };

    explicit TrayMenu(QWidget *parent = nullptr);

    void rebuild(const State &state);

    // QSS do menu a partir dos tokens do tema e do estilo de cantos atual.
    static QString menuStyleSheet();

signals:
    void toggleRequested();
    // "gui", "gui_current", "gui_all", "screen", "full" ou "ocr"; delaySec -1 = o das configurações.
    void screenshotRequested(const QString &kind, int delaySec);
    void screenshotFolderRequested();
    void screenshotOpenRequested(const QString &path);
    void updateRequested();
    void quickRunRequested();
    void aiChatRequested();
    void stopAllRequested();
    void recentCommandChosen(const QString &commandId);
    void notificationsHistoryRequested();
    void notificationsToggled(bool enabled);
    void environmentChosen(const QString &environmentId);
    void themeChosen(const QString &themeName);
    void settingsRequested();
    void logsRequested();
    void importRequested();
    void quitRequested();
};

} // namespace kai::ui
