#include "engine/screenshot/session-detect.h"

#include <QDir>
#include <QGuiApplication>

namespace kai::engine {

SessionKind detectSession(const QProcessEnvironment &env, const QString &platformName, bool hasWslgDirectory)
{
    if (platformName == QLatin1String("offscreen") || platformName == QLatin1String("minimal")) {
        return SessionKind::Offscreen;
    }
    if (platformName == QLatin1String("windows")) return SessionKind::Windows;
    const bool wayland = !env.value(QStringLiteral("WAYLAND_DISPLAY")).isEmpty()
        || env.value(QStringLiteral("XDG_SESSION_TYPE")) == QLatin1String("wayland")
        || platformName.startsWith(QLatin1String("wayland"));
    if (!env.value(QStringLiteral("WSL_DISTRO_NAME")).isEmpty() && (wayland || hasWslgDirectory)) {
        return SessionKind::Wslg;
    }
    return wayland ? SessionKind::Wayland : SessionKind::X11;
}

SessionKind detectCurrentSession()
{
    return detectSession(QProcessEnvironment::systemEnvironment(), QGuiApplication::platformName(),
                         QDir(QStringLiteral("/mnt/wslg")).exists());
}

bool captureHotkeysAvailable(SessionKind session)
{
    return session == SessionKind::X11 || session == SessionKind::Windows;
}

} // namespace kai::engine
