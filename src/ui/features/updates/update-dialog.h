#pragma once

#include <QDialog>

#include <functional>

#include "core/install-kind.h"
#include "core/update-state.h"
#include "engine/update-checker.h"
#include "engine/update-downloader.h"

class QLabel;
class QProgressBar;
class QPushButton;
class QTextBrowser;

namespace kai::ui {

// "Última busca: ..." para a aba Geral.
QString updateStatusText(const core::UpdateState &state);

// "Buscar atualização": busca ao abrir, mostra a versão nova com as notas e deixa instalá-la (conforme o jeito como o
// Kai está instalado), abrir a página ou pulá-la. Nada é baixado nem aplicado sem clique.
class UpdateDialog : public QDialog {
    Q_OBJECT

public:
    struct Context {
        engine::UpdateChecker::Options checker;
        QString currentVersion;
        QString stateFile;
        bool includeBetas = false;
        core::InstallKind installKind = core::InstallKind::Unmanaged;
        QString appImagePath; // $APPIMAGE, só com InstallKind::AppImage
        QString downloadRoot; // <AppData>/updates
        QString fallbackDir;  // Downloads
        QByteArray publicKey; // vazio = a chave embutida
        // Efeitos fora do diálogo (os testes trocam). Vazios = os reais.
        std::function<bool(const QString &)> startInstaller;
        std::function<bool(const QString &)> restart;
        std::function<void(const QString &)> openFolder;
    };
    explicit UpdateDialog(const Context &context, QWidget *parent = nullptr);

signals:
    // O instalador abriu ou o Kai vai reiniciar: quem abriu o diálogo fecha o app.
    void quitRequested();

private:
    void startCheck();
    void showResult(const engine::UpdateCheckResult &result);
    void showError(const QString &code);
    void skipVersion();
    void record(const QString &result);
    void offerInstall();
    void startDownload();
    void cancelDownload();
    void downloaded(const QString &path);
    void continueInstall();
    void showInstallError(const QString &code);
    void setDetail(const QString &text);

    Context m_context;
    engine::UpdateChecker *m_checker = nullptr;
    core::ReleaseInfo m_release;
    QLabel *m_status = nullptr;
    QLabel *m_detail = nullptr;
    QTextBrowser *m_notes = nullptr;
    QPushButton *m_pageButton = nullptr;
    QPushButton *m_skipButton = nullptr;
    QPushButton *m_retryButton = nullptr;
    QPushButton *m_installButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QPushButton *m_continueButton = nullptr; // "Instalar agora" (Windows) ou "Reiniciar" (AppImage)
    QProgressBar *m_progress = nullptr;
    engine::UpdateDownloader *m_downloader = nullptr;
    QString m_readyPath; // o que "continuar" abre
    bool m_downloading = false;
};

} // namespace kai::ui
