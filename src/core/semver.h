#pragma once

#include <QString>
#include <QStringList>

#include <optional>

namespace kai::core {

struct SemVer {
    int major = 0;
    int minor = 0;
    int patch = 0;
    QStringList pre; // identificadores de pré-release ("beta", "3"); vazio = estável

    static std::optional<SemVer> parse(const QString &text);
};

// <0, 0, >0. Texto inválido vale como "menor que tudo" (nunca lança).
int compareVersions(const QString &a, const QString &b);

} // namespace kai::core
