// MainWindow: "Buscar atualização" (menu Ajuda, Configurações, Ajuda e boas-vindas).
#include "ui/main-window.h"

#include <QCoreApplication>
#include <QStandardPaths>

#include "core/install-kind.h"
#include "core/update-model.h"
#include "ui/features/updates/update-dialog.h"

namespace kai::ui {

void MainWindow::showUpdateDialog(QWidget *parent, std::optional<bool> includeBetas)
{
    const QString version = QStringLiteral(KAI_VERSION_STRING);
    const QString configDir = m_configManager.configDirPath();
    UpdateDialog::Context context;
    context.checker = engine::UpdateChecker::defaultOptions(core::updateCachePath(configDir), version);
    context.currentVersion = version;
    context.stateFile = core::updateStatePath(configDir);
    context.includeBetas = includeBetas.value_or(
        m_configManager.loadSettings().updates.includeBetas.value_or(core::defaultIncludeBetas(version)));
    context.installKind = core::detectInstallKind(QCoreApplication::applicationDirPath());
    if (context.installKind == core::InstallKind::AppImage) {
        context.appImagePath = qEnvironmentVariable("APPIMAGE");
    }
    context.downloadRoot = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/updates");
    context.fallbackDir = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    UpdateDialog dialog(context, parent ? parent : this);
    // Enfileirado: o diálogo (e o de Configurações por baixo) termina de fechar antes de o app sair.
    connect(&dialog, &UpdateDialog::quitRequested, this, &MainWindow::quitApplication, Qt::QueuedConnection);
    dialog.exec();
}

} // namespace kai::ui
