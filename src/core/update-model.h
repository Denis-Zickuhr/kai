#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QUrl>
#include <QVector>

#include <optional>

#include "core/install-kind.h"

namespace kai::core {

// "Buscar atualização": parse das releases do GitHub e escolha da versão e do arquivo. Puro, sem rede.

struct UpdateAsset {
    QString name;
    QUrl url;
    qint64 size = 0;
};

struct ReleaseInfo {
    QString tag;     // "v1.1.0-beta.2"
    QString version; // "1.1.0-beta.2"
    QString notes;   // Markdown
    QUrl pageUrl;
    bool prerelease = false;
    QVector<UpdateAsset> assets;
};

// `ok` fica false se o documento não é uma lista JSON. Releases em rascunho, sem arquivos ou com tag fora do padrão
// vX.Y.Z são ignoradas (specs/07): `skipped` conta as ignoradas que não são rascunho.
QVector<ReleaseInfo> parseReleases(const QByteArray &json, bool *ok, int *skipped = nullptr);

// A mais nova acima de `currentVersion` (e acima de `skippedVersion`, se houver). Pré-releases só com `includeBetas`.
std::optional<ReleaseInfo> pickUpdate(const QVector<ReleaseInfo> &releases, const QString &currentVersion,
                                      bool includeBetas, const QString &skippedVersion = QString());

// O arquivo da release para este tipo de instalação; vazio em build do código-fonte.
std::optional<UpdateAsset> pickAsset(const ReleaseInfo &release, InstallKind kind);

// Canal quando o usuário não escolheu: quem roda uma beta vê betas.
bool defaultIncludeBetas(const QString &currentVersion);

// O arquivo da release com este nome exato.
std::optional<UpdateAsset> findAsset(const ReleaseInfo &release, const QString &name);

// SHA256SUMS: "<hex>  <nome>" por linha (saída do sha256sum). Linhas fora do formato são ignoradas.
QHash<QString, QByteArray> parseSha256Sums(const QByteArray &text);

// HTTPS e um dos hosts do GitHub que servem a lista e os arquivos de uma release.
bool isTrustedUpdateUrl(const QUrl &url);

} // namespace kai::core
