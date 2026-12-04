#include "engine/screenshot/capture-backend.h"

#include "engine/screenshot/fake-capture-backend.h"
#include "engine/screenshot/qscreen-capture-backend.h"

namespace kai::engine {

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
        return unavailable("screenshot.error.portal_unavailable");
    case SessionKind::Offscreen:
        return unavailable("screenshot.error.no_display");
    }
    return nullptr;
}

} // namespace kai::engine
