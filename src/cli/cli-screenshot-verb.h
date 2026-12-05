#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace kai::cli {

struct ScreenshotArgs {
    QString kind = QStringLiteral("gui"); // "gui" | "screen" | "full" | "last"
    QString mode;                         // gui: "current" | "all"
    QString screen;
    int delaySec = -1;
    QString path;
    bool clipboard = false;
    bool raw = false;
    bool json = false; // só em `last`
    QString format;
    QString error; // chave i18n quando o uso é inválido
};

// `args`: o que vem depois de "screenshot". Puro.
ScreenshotArgs parseScreenshotArgs(const QStringList &args);

// `kai screenshot ...`: fala com o app (subindo-o na bandeja se fechado). Saídas: 0 ok, 1 cancelado, 2 uso,
// 3 captura indisponível, 4 falha ao salvar.
int runScreenshotVerb(const QStringList &args);

} // namespace kai::cli
