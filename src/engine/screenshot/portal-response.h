#pragma once

#include <QImage>
#include <QString>
#include <QVariantMap>
#include <QVector>

#include "engine/screenshot/capture-backend.h"

namespace kai::engine {

// A resposta de org.freedesktop.portal.Request.Response. `reasonKey` vazio = deu certo.
struct PortalReply {
    QString path;
    QString reasonKey; // "screenshot.error.*"
    QString detail;    // para o log
};

PortalReply parsePortalResponse(uint response, const QVariantMap &results);

// O portal devolve UMA imagem com todas as telas: fatia pela geometria lógica de cada uma.
CaptureResult sliceDesktopImage(const QImage &desktop, const QVector<core::ScreenInfo> &screens);

} // namespace kai::engine
