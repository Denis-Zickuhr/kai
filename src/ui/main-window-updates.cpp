// MainWindow: "Buscar atualização" (menu Ajuda, Configurações, Ajuda e boas-vindas).
#include "ui/main-window.h"

#include <QCoreApplication>
#include <QPainter>
#include <QStandardPaths>

#include "core/install-kind.h"
#include "core/update-model.h"
#include "ui/features/updates/update-auto-check.h"
#include "ui/features/updates/update-dialog.h"
#include "utils/asset-paths.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"
#include "kai-build-version.h"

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
    // A busca manual (ou o "pular") muda o que a bandeja deve mostrar.
    if (m_updateAutoCheck) {
        m_updateAutoCheck->refresh();
    }
}

void MainWindow::setupUpdateAutoCheck()
{
    const QString version = QStringLiteral(KAI_VERSION_STRING);
    const QString configDir = m_configManager.configDirPath();
    UpdateAutoCheck::Context context;
    context.settings = [this]() { return m_configManager.loadSettings().updates; };
    context.checker = engine::UpdateChecker::defaultOptions(core::updateCachePath(configDir), version);
    context.currentVersion = version;
    context.stateFile = core::updateStatePath(configDir);
    m_updateAutoCheck = new UpdateAutoCheck(context, this);
    connect(m_updateAutoCheck, &UpdateAutoCheck::availableChanged, this, &MainWindow::showAvailableUpdate);
    m_updateAutoCheck->refresh();
    m_updateAutoCheck->start();
}

void MainWindow::showAvailableUpdate(const QString &version)
{
    if (version == m_availableUpdate) {
        return;
    }
    m_availableUpdate = version;
    if (!m_trayIcon) {
        return;
    }
    QIcon icon = loadAppIcon();
    if (!version.isEmpty()) {
        QPixmap pixmap = icon.pixmap(64, 64);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(utils::tokens::accent()));
        const qreal side = pixmap.width() * 0.4;
        painter.drawEllipse(QRectF(pixmap.width() - side, 0, side, side));
        painter.end();
        icon = QIcon(pixmap);
    }
    m_trayIcon->setIcon(icon);
    // Um aviso só por versão, e só com as notificações ligadas. Nunca abre a janela.
    if (!version.isEmpty() && version != m_notifiedUpdate && m_configManager.loadSettings().notificationsEnabled) {
        m_notifiedUpdate = version;
        m_trayIcon->showMessage(QStringLiteral("Kai"),
            utils::tr(QStringLiteral("tray.update_available")).arg(version), QSystemTrayIcon::Information, 6000);
    }
}

} // namespace kai::ui
