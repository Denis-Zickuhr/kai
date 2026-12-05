#include "engine/screenshot/portal-response.h"

#include <QUrl>

namespace kai::engine {

PortalReply parsePortalResponse(uint response, const QVariantMap &results)
{
    PortalReply reply;
    if (response == 1) {
        reply.reasonKey = QStringLiteral("screenshot.error.cancelled");
        reply.detail = QStringLiteral("portal: cancelled by the user");
        return reply;
    }
    const QUrl url(results.value(QStringLiteral("uri")).toString());
    if (response != 0 || !url.isLocalFile()) {
        reply.reasonKey = QStringLiteral("screenshot.error.grab_failed");
        reply.detail = QStringLiteral("portal: response %1, uri '%2'").arg(response).arg(url.toString());
        return reply;
    }
    reply.path = url.toLocalFile();
    return reply;
}

CaptureResult sliceDesktopImage(const QImage &desktop, const QVector<core::ScreenInfo> &screens)
{
    CaptureResult result;
    if (desktop.isNull() || screens.isEmpty()) return result;
    QRect bounds;
    for (const core::ScreenInfo &s : screens) bounds = bounds.united(s.logicalGeometry);
    if (bounds.isEmpty()) return result;
    const double sx = double(desktop.width()) / bounds.width();
    const double sy = double(desktop.height()) / bounds.height();
    for (const core::ScreenInfo &s : screens) {
        const QRect logical = s.logicalGeometry.translated(-bounds.topLeft());
        const QRect slice(qRound(logical.x() * sx), qRound(logical.y() * sy), qRound(logical.width() * sx),
                          qRound(logical.height() * sy));
        ScreenGrab grab;
        grab.info = s;
        grab.info.devicePixelRatio = sx;
        grab.info.nativeOrigin = slice.topLeft(); // a posição na própria imagem
        grab.image = desktop.copy(slice);
        grab.image.setDevicePixelRatio(1.0);
        grab.info.physicalSize = grab.image.size();
        result.screens << grab;
    }
    return result;
}

} // namespace kai::engine
