// MainWindow: captura de tela — só liga atalhos, bandeja, IPC e notificação ao ScreenshotController.
#include "ui/main-window.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#include "core/screenshot-history.h"
#include "engine/screenshot/session-detect.h"
#include "ui/features/screenshot/screenshot-controller.h"
#include "ui/shared/file-dialogs.h"
#include "ui/shared/global-hotkey-registry.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"

namespace kai::ui {

ScreenshotController *MainWindow::ensureScreenshotController()
{
    if (m_screenshot) {
        return m_screenshot;
    }
    ScreenshotController::Host host;
    host.settings = [this]() { return m_configManager.loadSettings().screenshot; };
    host.saveSettings = [this](const core::ScreenshotSettings &screenshot) {
        core::SettingsData settings = m_configManager.loadSettings();
        settings.screenshot = screenshot;
        m_configManager.saveSettings(settings);
    };
    host.pickDirectory = [this]() {
        return pickDirectory(isVisible() ? this : nullptr, utils::tr(QStringLiteral("settings.screenshot.save_dir.pick")),
                             QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
    };
    host.copyToClipboard = [](const QByteArray &png, const QString &path) {
        auto *mime = new QMimeData();
        if (!png.isEmpty()) {
            mime->setData(QStringLiteral("image/png"), png);
            mime->setImageData(QImage::fromData(png, "PNG"));
        }
        if (!path.isEmpty()) {
            mime->setText(path);
            mime->setUrls({QUrl::fromLocalFile(path)});
        }
        QGuiApplication::clipboard()->setMimeData(mime);
    };
    // Área de transferência normal: aparece no histórico do sistema.
    host.copyText = [](const QString &text) { QGuiApplication::clipboard()->setText(text); };
    host.pickSaveFile = [this](const QString &suggested) {
        return pickSaveFile(isVisible() ? this : nullptr, utils::tr(QStringLiteral("screenshot.title")), suggested,
                            QStringLiteral("PNG (*.png);;JPG (*.jpg)"));
    };
    host.setKaiHidden = [this](bool hidden) {
        if (hidden) {
            m_hiddenForCapture = isVisible();
            if (m_hiddenForCapture) hide();
        } else if (m_hiddenForCapture) {
            m_hiddenForCapture = false;
            show();
        }
    };
    host.configDir = m_configManager.configDirPath();
    m_screenshot = new ScreenshotController(host, this);
    return m_screenshot;
}

void MainWindow::handleScreenshotRequest(const QJsonObject &request,
                                         const std::function<void(const QJsonObject &)> &reply)
{
    const ScreenshotRequest parsed = ScreenshotRequest::fromJson(request);
    // Captura sem interface pedida de fora fica registrada.
    utils::Logger::info(QStringLiteral("Screenshot"), QStringLiteral("requested over IPC"));
    runScreenshot(parsed, reply);
}

void MainWindow::startScreenshot(const QString &kind, int delaySec)
{
    ScreenshotRequest request = ScreenshotRequest::fromJson(QJsonObject{{QStringLiteral("kind"), kind}});
    const core::ScreenshotSettings settings = m_configManager.loadSettings().screenshot;
    request.delaySec = delaySec >= 0 ? delaySec : settings.delaySec;
    if (kind == QLatin1String("gui")) {
        request.kind = ScreenshotRequest::Kind::Interactive;
    }
    if (kind == QLatin1String("gui_current") || kind == QLatin1String("gui_all")) {
        request.kind = ScreenshotRequest::Kind::Interactive;
        request.mode = kind.mid(4);
    }
    runScreenshot(request, {});
}

void MainWindow::runScreenshot(const ScreenshotRequest &request,
                               const std::function<void(const QJsonObject &)> &reply)
{
    ensureScreenshotController()->start(request, [this, reply](const ScreenshotOutcome &outcome) {
        recordScreenshot(outcome);
        if (reply) {
            reply(outcome.toJson());
            return;
        }
        // Pedido pela própria interface: avisa o resultado (só depende do toggle da página).
        const core::ScreenshotSettings settings = m_configManager.loadSettings().screenshot;
        if (!m_trayIcon || outcome.message.isEmpty()
            || (outcome.code == ScreenshotOutcome::Ok && !settings.notify && !outcome.alwaysNotify)
            || outcome.code == ScreenshotOutcome::Cancelled) {
            return;
        }
        m_lastScreenshotPath = outcome.path;
        m_trayIcon->showMessage(utils::tr(QStringLiteral("screenshot.title")), outcome.message,
                                outcome.code == ScreenshotOutcome::Ok ? QSystemTrayIcon::Information
                                                                      : QSystemTrayIcon::Warning,
                                5000);
    });
}

void MainWindow::recordScreenshot(const ScreenshotOutcome &outcome)
{
    if (outcome.path.isEmpty()) {
        return;
    }
    const core::ScreenshotSettings settings = m_configManager.loadSettings().screenshot;
    if (settings.copyPathAfterSave) {
        auto *mime = new QMimeData();
        mime->setText(outcome.path);
        mime->setUrls({QUrl::fromLocalFile(outcome.path)});
        QGuiApplication::clipboard()->setMimeData(mime);
    }
    core::ScreenshotRecord record;
    record.path = outcome.path;
    record.when = QDateTime::currentDateTimeUtc();
    record.size = outcome.size;
    record.mode = outcome.mode;
    const QString file = core::screenshotHistoryPath(m_configManager.configDirPath());
    const int limit = settings.historySize;
    QThread *worker = QThread::create([file, record, limit]() { core::addScreenshotRecord(file, record, limit); });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->setParent(this);
    worker->start();
}

void MainWindow::openScreenshotFolder()
{
    const core::ScreenshotSettings settings = m_configManager.loadSettings().screenshot;
    const QString dir = !settings.saveDir.isEmpty()
        ? settings.saveDir
        : QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

void MainWindow::applyGlobalHotkeys()
{
    const core::SettingsData settings = m_configManager.loadSettings();
    QMap<QString, QString> sequences{{QStringLiteral("app.toggle"), settings.globalHotkey},
                                     {QStringLiteral("app.palette"), settings.paletteHotkey},
                                     {QStringLiteral("app.ai_chat"), settings.aiChatHotkey}};
    if (settings.screenshot.enabled) {
        for (const QString &id : core::ScreenshotSettings::hotkeyIds()) {
            sequences.insert(QStringLiteral("screenshot.") + id, settings.screenshot.hotkeys.value(id));
        }
    }
    m_hotkeys->apply(sequences);
}

} // namespace kai::ui
