#include "engine/screenshot/portal-capture-backend.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QRandomGenerator>
#include <QScreen>
#include <QStandardPaths>
#include <QThread>

#include <memory>

#include "engine/screenshot/portal-response.h"

namespace kai::engine {

namespace {

const QString kService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kObject = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kScreenshot = QStringLiteral("org.freedesktop.portal.Screenshot");
const QString kRequest = QStringLiteral("org.freedesktop.portal.Request");

// Só apaga o arquivo quando é claramente temporário: há portais que salvam direto na pasta de imagens.
bool isTemporary(const QString &path)
{
    const QStringList roots = {QDir::tempPath(),
                               QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation),
                               QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)};
    const QString clean = QDir::cleanPath(path);
    for (const QString &root : roots) {
        if (!root.isEmpty() && clean.startsWith(QDir::cleanPath(root) + QLatin1Char('/'))) return true;
    }
    return false;
}

} // namespace

PortalCaptureBackend::PortalCaptureBackend(QObject *parent) : CaptureBackend(parent)
{
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(30000);
    connect(&m_timeout, &QTimer::timeout, this, [this]() {
        fail(QStringLiteral("screenshot.error.portal_unavailable"), QStringLiteral("portal: no response"));
    });
}

PortalCaptureBackend::~PortalCaptureBackend()
{
    stopListening();
    if (m_loader) m_loader->wait();
}

void PortalCaptureBackend::capture(const QStringList &screenNames)
{
    m_names = screenNames;
    m_pending = true;
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) {
        QTimer::singleShot(0, this, [this]() {
            fail(QStringLiteral("screenshot.error.portal_unavailable"), QStringLiteral("no DBus session bus"));
        });
        return;
    }
    const QString token = QStringLiteral("kai%1").arg(QRandomGenerator::global()->generate());
    QString sender = bus.baseService().mid(1);
    sender.replace(QLatin1Char('.'), QLatin1Char('_'));
    // Assina antes de chamar (o caminho do Request é previsível), para não perder uma resposta rápida.
    listen(QStringLiteral("%1/request/%2/%3").arg(kObject, sender, token));

    QDBusMessage call = QDBusMessage::createMethodCall(kService, kObject, kScreenshot, QStringLiteral("Screenshot"));
    call << QString() << QVariantMap{{QStringLiteral("handle_token"), token},
                                     {QStringLiteral("interactive"), false},
                                     {QStringLiteral("modal"), false}};
    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher]() {
        const QDBusPendingReply<QDBusObjectPath> reply = *watcher;
        watcher->deleteLater();
        if (!m_pending) return;
        if (reply.isError()) {
            fail(QStringLiteral("screenshot.error.portal_unavailable"), reply.error().message());
        } else {
            listen(reply.value().path()); // portais antigos escolhem outro caminho
        }
    });
    m_timeout.start();
}

void PortalCaptureBackend::listen(const QString &requestPath)
{
    if (m_paths.contains(requestPath)) return;
    m_paths << requestPath;
    QDBusConnection::sessionBus().connect(kService, requestPath, kRequest, QStringLiteral("Response"), this,
                                          SLOT(handleResponse(uint, QVariantMap)));
}

void PortalCaptureBackend::stopListening()
{
    for (const QString &path : std::as_const(m_paths)) {
        QDBusConnection::sessionBus().disconnect(kService, path, kRequest, QStringLiteral("Response"), this,
                                                 SLOT(handleResponse(uint, QVariantMap)));
    }
    m_paths.clear();
    m_timeout.stop();
}

void PortalCaptureBackend::fail(const QString &reasonKey, const QString &detail)
{
    if (!m_pending) return;
    m_pending = false;
    stopListening();
    emit failed(reasonKey, detail);
}

void PortalCaptureBackend::handleResponse(uint response, const QVariantMap &results)
{
    if (!m_pending) return;
    const PortalReply reply = parsePortalResponse(response, results);
    if (!reply.reasonKey.isEmpty()) {
        fail(reply.reasonKey, reply.detail);
        return;
    }
    stopListening();
    load(reply.path);
}

void PortalCaptureBackend::load(const QString &path)
{
    QVector<core::ScreenInfo> screens;
    for (QScreen *screen : QGuiApplication::screens()) {
        core::ScreenInfo info;
        info.name = screen->name();
        info.logicalGeometry = screen->geometry();
        screens << info;
    }
    auto result = std::make_shared<CaptureResult>();
    const QStringList names = m_names;
    m_loader = QThread::create([path, screens, names, result]() {
        const QImage image(path);
        if (isTemporary(path)) QFile::remove(path);
        CaptureResult all = sliceDesktopImage(image, screens);
        for (const ScreenGrab &grab : std::as_const(all.screens)) {
            if (names.isEmpty() || names.contains(grab.info.name)) result->screens << grab;
        }
    });
    connect(m_loader, &QThread::finished, this, [this, result]() {
        m_loader->deleteLater();
        m_loader = nullptr;
        if (result->screens.isEmpty()) {
            fail(QStringLiteral("screenshot.error.grab_failed"), QStringLiteral("portal: unreadable image"));
        } else {
            m_pending = false;
            emit captured(*result);
        }
    });
    m_loader->start();
}

} // namespace kai::engine
