#include "ui/features/screenshot/screenshot-controller.h"

#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QTemporaryFile>
#include <QTimer>

#include "core/screenshot-filename.h"
#include "engine/screenshot/image-export-job.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"

namespace kai::ui {

ScreenshotRequest ScreenshotRequest::fromJson(const QJsonObject &obj)
{
    ScreenshotRequest r;
    const QString kind = obj.value(QStringLiteral("kind")).toString();
    r.kind = kind == QLatin1String("gui") ? Kind::Interactive : kind == QLatin1String("full") ? Kind::Full : Kind::Screen;
    r.mode = obj.value(QStringLiteral("mode")).toString();
    r.screen = obj.value(QStringLiteral("screen")).toString();
    r.delaySec = obj.value(QStringLiteral("delay")).toInt(-1);
    r.path = obj.value(QStringLiteral("path")).toString();
    r.clipboard = obj.value(QStringLiteral("clipboard")).toBool();
    r.raw = obj.value(QStringLiteral("raw")).toBool();
    r.format = obj.value(QStringLiteral("format")).toString();
    return r;
}

QJsonObject ScreenshotRequest::toJson() const
{
    return QJsonObject{
        {QStringLiteral("kind"), kind == Kind::Interactive ? QStringLiteral("gui")
             : kind == Kind::Full ? QStringLiteral("full") : QStringLiteral("screen")},
        {QStringLiteral("mode"), mode}, {QStringLiteral("screen"), screen}, {QStringLiteral("delay"), delaySec},
        {QStringLiteral("path"), path}, {QStringLiteral("clipboard"), clipboard}, {QStringLiteral("raw"), raw},
        {QStringLiteral("format"), format}};
}

QJsonObject ScreenshotOutcome::toJson() const
{
    return QJsonObject{{QStringLiteral("ok"), code == Ok}, {QStringLiteral("code"), static_cast<int>(code)},
                       {QStringLiteral("path"), path}, {QStringLiteral("raw_path"), rawPath},
                       {QStringLiteral("message"), message}};
}

ScreenshotController::ScreenshotController(const Host &host, QObject *parent) : QObject(parent), m_host(host)
{
    m_factory = [](QString *key) { return engine::createCaptureBackend(engine::detectCurrentSession(), key); };
}

ScreenshotController::~ScreenshotController() = default;

void ScreenshotController::setBackendFactory(
    const std::function<std::unique_ptr<engine::CaptureBackend>(QString *)> &factory)
{
    m_factory = factory;
}

void ScreenshotController::finish(const ScreenshotOutcome &outcome)
{
    m_busy = false;
    if (m_backend) m_backend.release()->deleteLater();
    if (m_host.setKaiHidden && m_host.settings().hideKaiWindows) m_host.setKaiHidden(false);
    const Done done = std::move(m_done);
    m_done = nullptr;
    if (done) done(outcome);
}

void ScreenshotController::fail(ScreenshotOutcome::Code code, const QString &messageKey)
{
    ScreenshotOutcome outcome;
    outcome.code = code;
    outcome.message = utils::tr(messageKey);
    utils::Logger::warning(QStringLiteral("Screenshot"), outcome.message);
    finish(outcome);
}

void ScreenshotController::start(const ScreenshotRequest &request, const Done &done)
{
    if (m_busy) {
        ScreenshotOutcome busy;
        busy.code = ScreenshotOutcome::Cancelled;
        busy.message = utils::tr(QStringLiteral("screenshot.error.busy"));
        done(busy);
        return;
    }
    m_busy = true;
    m_request = request;
    m_done = done;
    const core::ScreenshotSettings settings = m_host.settings();
    if (!settings.enabled) {
        fail(ScreenshotOutcome::Unavailable, QStringLiteral("screenshot.error.disabled"));
        return;
    }
    if (request.kind == ScreenshotRequest::Kind::Interactive) {
        fail(ScreenshotOutcome::Unavailable, QStringLiteral("screenshot.error.interactive_unavailable"));
        return;
    }
    if (settings.hideKaiWindows && m_host.setKaiHidden) m_host.setKaiHidden(true);
    // Um instante para o menu que disparou a captura sumir da tela.
    const int delay = qMax(0, request.delaySec) * 1000 + 200;
    QTimer::singleShot(delay, this, &ScreenshotController::capture);
}

QString ScreenshotController::targetScreenName() const
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (!m_request.screen.isEmpty()) {
        bool isIndex = false;
        const int index = m_request.screen.toInt(&isIndex);
        if (isIndex && index >= 1 && index <= screens.size()) return screens.at(index - 1)->name();
        return m_request.screen;
    }
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    return screen ? screen->name() : QString();
}

void ScreenshotController::capture()
{
    QString unavailable;
    m_backend = m_factory(&unavailable);
    if (!m_backend) {
        fail(ScreenshotOutcome::Unavailable, unavailable);
        return;
    }
    connect(m_backend.get(), &engine::CaptureBackend::captured, this, &ScreenshotController::handleCaptured);
    connect(m_backend.get(), &engine::CaptureBackend::failed, this, [this](const QString &key, const QString &detail) {
        utils::Logger::warning(QStringLiteral("Screenshot"), detail);
        fail(ScreenshotOutcome::Unavailable, key);
    });
    m_backend->capture(m_request.kind == ScreenshotRequest::Kind::Full ? QStringList() : QStringList{targetScreenName()});
}

void ScreenshotController::handleCaptured(const engine::CaptureResult &result)
{
    exportAndFinish(result, m_request.kind == ScreenshotRequest::Kind::Full ? QStringLiteral("all")
                                                                            : result.screens.first().info.name);
}

void ScreenshotController::exportAndFinish(const engine::CaptureResult &result, const QString &screenLabel)
{
    core::ScreenshotSettings settings = m_host.settings();
    engine::ImageExportRequest job;
    job.capture = result;
    job.format = m_request.format.isEmpty() ? settings.format : m_request.format;
    job.jpgQuality = settings.jpgQuality;

    const core::VirtualDesktopLayout layout = result.layout();
    core::ScreenshotFilenameContext context;
    context.mode = m_request.kind == ScreenshotRequest::Kind::Full ? QStringLiteral("all") : QStringLiteral("current");
    context.screen = screenLabel;
    context.width = layout.canvas().width();
    context.height = layout.canvas().height();
    const QString baseName =
        core::expandScreenshotFilename(settings.filenamePattern, QDateTime::currentDateTime(), context);

    // Só copiar (--clipboard/--raw sem --path) não grava nada.
    const bool save = !m_request.path.isEmpty() || (!m_request.clipboard && !m_request.raw);
    if (save) {
        if (!m_request.path.isEmpty()) {
            const QFileInfo target(m_request.path);
            if (target.isDir()) {
                job.directory = target.absoluteFilePath();
                job.baseName = baseName;
            } else {
                job.exactPath = target.absoluteFilePath();
                if (m_request.format.isEmpty() && target.suffix().compare(QLatin1String("jpg"), Qt::CaseInsensitive) == 0) {
                    job.format = QStringLiteral("jpg");
                }
            }
        } else {
            if (settings.saveDir.isEmpty() && m_host.pickDirectory) {
                // Pasta padrão: perguntada uma vez e lembrada.
                const QString chosen = m_host.pickDirectory();
                if (chosen.isEmpty()) {
                    fail(ScreenshotOutcome::Cancelled, QStringLiteral("screenshot.error.no_folder"));
                    return;
                }
                settings.saveDir = chosen;
                m_host.saveSettings(settings);
            }
            if (settings.saveDir.isEmpty()) {
                fail(ScreenshotOutcome::SaveFailed, QStringLiteral("screenshot.error.no_folder"));
                return;
            }
            job.directory = settings.saveDir;
            job.baseName = baseName;
        }
    }

    engine::exportImageAsync(job, this, [this](const engine::ImageExportResult &exported) {
        if (!exported.error.isEmpty()) {
            fail(ScreenshotOutcome::SaveFailed, exported.error);
            return;
        }
        ScreenshotOutcome outcome;
        outcome.path = exported.path;
        if (m_request.raw) {
            // Temporário só do usuário (0600): o CLI copia para o stdout e apaga.
            QTemporaryFile file(QDir::tempPath() + QStringLiteral("/kai-shot-XXXXXX.png"));
            file.setAutoRemove(false);
            if (!file.open() || file.write(exported.png) != exported.png.size()) {
                fail(ScreenshotOutcome::SaveFailed, QStringLiteral("screenshot.error.save_failed"));
                return;
            }
            outcome.rawPath = file.fileName();
        }
        if (m_request.clipboard && m_host.copyToClipboard) {
            m_host.copyToClipboard(exported.png, QString());
        }
        outcome.message = !exported.path.isEmpty()
            ? utils::tr(QStringLiteral("screenshot.done.saved")).arg(QDir::toNativeSeparators(exported.path))
            : utils::tr(QStringLiteral("screenshot.done.copied"));
        finish(outcome);
    });
}

} // namespace kai::ui
