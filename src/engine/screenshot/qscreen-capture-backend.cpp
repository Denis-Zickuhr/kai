#include "engine/screenshot/qscreen-capture-backend.h"

#include <QGuiApplication>
#include <QHash>
#include <QPixmap>
#include <QScreen>
#include <QTimer>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace kai::engine {

namespace {

#if defined(Q_OS_WIN)
// Origem física de cada monitor pela API nativa, casada pelo nome que o Qt usa (\\.\DISPLAY1).
BOOL CALLBACK collectMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM data)
{
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (::GetMonitorInfoW(monitor, &info)) {
        reinterpret_cast<QHash<QString, QPoint> *>(data)->insert(QString::fromWCharArray(info.szDevice),
                                                                 QPoint(info.rcMonitor.left, info.rcMonitor.top));
    }
    return TRUE;
}
#endif

} // namespace

void QScreenCaptureBackend::capture(const QStringList &screenNames)
{
    CaptureResult result;
    QHash<QString, QPoint> origins;
#if defined(Q_OS_WIN)
    ::EnumDisplayMonitors(nullptr, nullptr, collectMonitor, reinterpret_cast<LPARAM>(&origins));
#endif
    const QList<QScreen *> screens = QGuiApplication::screens();
    for (QScreen *screen : screens) {
        if (!screenNames.isEmpty() && !screenNames.contains(screen->name())) continue;
        ScreenGrab grab;
        grab.info.name = screen->name();
        grab.info.logicalGeometry = screen->geometry();
        grab.info.devicePixelRatio = screen->devicePixelRatio();
        grab.image = screen->grabWindow(0).toImage();
        grab.image.setDevicePixelRatio(1.0);
        grab.info.physicalSize = grab.image.size();
        if (origins.contains(screen->name())) grab.info.nativeOrigin = origins.value(screen->name());
        if (!grab.image.isNull()) result.screens << grab;
    }
    QTimer::singleShot(0, this, [this, result]() {
        if (result.screens.isEmpty()) {
            emit failed(QStringLiteral("screenshot.error.grab_failed"), QStringLiteral("grabWindow returned nothing"));
        } else {
            emit captured(result);
        }
    });
}

} // namespace kai::engine
