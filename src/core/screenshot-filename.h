#pragma once

#include <QDateTime>
#include <QString>

#include <functional>

namespace kai::core {

struct ScreenshotFilenameContext {
    QString mode = QStringLiteral("current"); // "current" | "all"
    QString screen;                           // nome da tela; "all" no modo todas
    int width = 0;
    int height = 0;
};

// Padrão de nome (sem extensão): tokens de data estilo strftime (%Y %y %m %d %H %M %S %j %a %b %p %%, nomes em inglês)
// e do Kai ({mode} {screen} {w} {h}). "/" cria subpastas; "..", caminho absoluto e caracteres ilegais no Windows são
// removidos. Resultado vazio usa o padrão do Kai.
QString expandScreenshotFilename(const QString &pattern, const QDateTime &when, const ScreenshotFilenameContext &context);

// `nome.ext`, senão `nome_2.ext`, `_3`... (`exists` injetado para testar).
QString uniqueScreenshotPath(const QString &basePath, const QString &extension,
                             const std::function<bool(const QString &)> &exists);

} // namespace kai::core
