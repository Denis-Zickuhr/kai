#pragma once

#include <QProcessEnvironment>
#include <QString>

namespace kai::engine {

// Que sessão gráfica é esta. Decide o backend de captura e se há atalho global: o Kai força "xcb" até em Wayland
// (XWayland), então `platformName` sozinho engana.
enum class SessionKind { X11, Wayland, Windows, Wslg, Offscreen };

SessionKind detectSession(const QProcessEnvironment &env, const QString &platformName, bool hasWslgDirectory);
SessionKind detectCurrentSession();

// Atalhos globais de CAPTURA: só onde são confiáveis.
bool captureHotkeysAvailable(SessionKind session);

} // namespace kai::engine
