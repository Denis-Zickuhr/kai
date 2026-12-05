#include "engine/screenshot/capture-backend.h"

#include <QPainter>

#include "engine/screenshot/fake-capture-backend.h"
#include "engine/screenshot/qscreen-capture-backend.h"
#ifdef KAI_HAVE_DBUS
#include "engine/screenshot/portal-capture-backend.h"
#endif

namespace kai::engine {

QImage CaptureResult::region(const core::VirtualDesktopLayout &layout, const QRect &canvasRect) const
{
    const QRect rect = canvasRect.intersected(layout.canvas());
    QImage out(canvasRect.size(), QImage::Format_ARGB32_Premultiplied);
    if (out.isNull()) return out;
    out.fill(Qt::transparent);
    QPainter painter(&out);
    painter.translate(-canvasRect.topLeft());
    painter.setClipRect(rect);
    for (int i = 0; i < layout.count() && i < screens.size(); ++i) {
        if (layout.physicalRect(i).intersects(rect)) painter.drawImage(layout.physicalRect(i), screens.at(i).image);
    }
    return out;
}

core::VirtualDesktopLayout CaptureResult::layout() const
{
    QVector<core::ScreenInfo> infos;
    for (const ScreenGrab &grab : screens) infos << grab.info;
    return core::VirtualDesktopLayout(infos);
}

std::unique_ptr<CaptureBackend> createCaptureBackend(SessionKind session, QString *unavailableKey, QObject *parent)
{
    qRegisterMetaType<kai::engine::CaptureResult>();
    const QString fake = qEnvironmentVariable("KAI_SCREENSHOT_FAKE_IMAGE");
    const QString fakeScreens = qEnvironmentVariable("KAI_SCREENSHOT_FAKE_SCREENS");
    if (!fake.isEmpty() || !fakeScreens.isEmpty()) {
        return std::make_unique<FakeCaptureBackend>(FakeCaptureBackend::fromEnvironment(fake, fakeScreens), parent);
    }
    const auto unavailable = [unavailableKey](const char *key) {
        if (unavailableKey) *unavailableKey = QLatin1String(key);
        return nullptr;
    };
    switch (session) {
    case SessionKind::X11:
    case SessionKind::Windows:
        return std::make_unique<QScreenCaptureBackend>(parent);
    case SessionKind::Wslg:
        return unavailable("screenshot.error.wslg");
    case SessionKind::Wayland:
#ifdef KAI_HAVE_DBUS
        return std::make_unique<PortalCaptureBackend>(parent);
#else
        return unavailable("screenshot.error.portal_unavailable");
#endif
    case SessionKind::Offscreen:
        return unavailable("screenshot.error.no_display");
    }
    return nullptr;
}

} // namespace kai::engine
