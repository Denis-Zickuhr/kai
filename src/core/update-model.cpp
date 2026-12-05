#include "core/update-model.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

#include "core/semver.h"

namespace kai::core {

namespace {

const QString kReleasePageBase = QStringLiteral("https://github.com/Denis-Zickuhr/kai/releases/tag/");

} // namespace

QVector<ReleaseInfo> parseReleases(const QByteArray &json, bool *ok, int *skipped)
{
    QVector<ReleaseInfo> out;
    int ignored = 0;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (ok) *ok = doc.isArray();
    const QJsonArray array = doc.array();
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        if (o.value(QStringLiteral("draft")).toBool()) {
            continue;
        }
        ReleaseInfo r;
        r.tag = o.value(QStringLiteral("tag_name")).toString();
        const auto semver = SemVer::parse(r.tag);
        if (!semver || !r.tag.startsWith(QLatin1Char('v'))) {
            ++ignored;
            continue;
        }
        r.version = r.tag.mid(1);
        r.notes = o.value(QStringLiteral("body")).toString();
        r.prerelease = o.value(QStringLiteral("prerelease")).toBool() || !semver->pre.isEmpty();
        // A página abre no navegador: só aceita um endereço https do GitHub.
        const QUrl page(o.value(QStringLiteral("html_url")).toString());
        r.pageUrl = isTrustedUpdateUrl(page) ? page : QUrl(kReleasePageBase + r.tag);
        const QJsonArray assets = o.value(QStringLiteral("assets")).toArray();
        for (const QJsonValue &assetValue : assets) {
            const QJsonObject a = assetValue.toObject();
            UpdateAsset asset;
            asset.name = a.value(QStringLiteral("name")).toString();
            asset.url = QUrl(a.value(QStringLiteral("browser_download_url")).toString());
            asset.size = a.value(QStringLiteral("size")).toInteger();
            if (!asset.name.isEmpty() && asset.url.isValid() && !asset.url.isEmpty()) {
                r.assets.append(asset);
            }
        }
        if (r.assets.isEmpty()) {
            ++ignored;
            continue;
        }
        out.append(r);
    }
    if (skipped) *skipped = ignored;
    return out;
}

std::optional<ReleaseInfo> pickUpdate(const QVector<ReleaseInfo> &releases, const QString &currentVersion,
                                      bool includeBetas, const QString &skippedVersion)
{
    std::optional<ReleaseInfo> best;
    for (const ReleaseInfo &r : releases) {
        if (r.prerelease && !includeBetas) continue;
        if (compareVersions(r.version, currentVersion) <= 0) continue;
        if (!skippedVersion.isEmpty() && compareVersions(r.version, skippedVersion) <= 0) continue;
        if (!best || compareVersions(r.version, best->version) > 0) best = r;
    }
    return best;
}

std::optional<UpdateAsset> pickAsset(const ReleaseInfo &release, InstallKind kind)
{
    QString name;
    switch (kind) {
    case InstallKind::WindowsInstaller: name = QStringLiteral("kai-%1-setup.exe"); break;
    case InstallKind::WindowsPortable: name = QStringLiteral("kai-%1-windows-x86_64.zip"); break;
    case InstallKind::AppImage: name = QStringLiteral("kai-%1-linux-x86_64.AppImage"); break;
    case InstallKind::Unmanaged: return std::nullopt;
    }
    return findAsset(release, name.arg(release.version));
}

std::optional<UpdateAsset> findAsset(const ReleaseInfo &release, const QString &name)
{
    for (const UpdateAsset &asset : release.assets) {
        if (asset.name == name) return asset;
    }
    return std::nullopt;
}

QHash<QString, QByteArray> parseSha256Sums(const QByteArray &text)
{
    static const QRegularExpression line(QStringLiteral(R"(^([0-9a-fA-F]{64}) [ *](.+)$)"));
    QHash<QString, QByteArray> sums;
    const QStringList lines = QString::fromUtf8(text).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &raw : lines) {
        const QRegularExpressionMatch m = line.match(raw.trimmed());
        if (m.hasMatch()) sums.insert(m.captured(2), m.captured(1).toLatin1().toLower());
    }
    return sums;
}

bool defaultIncludeBetas(const QString &currentVersion)
{
    const auto semver = SemVer::parse(currentVersion);
    return semver && !semver->pre.isEmpty();
}

bool isTrustedUpdateUrl(const QUrl &url)
{
    static const QStringList hosts = {
        QStringLiteral("api.github.com"),
        QStringLiteral("github.com"),
        QStringLiteral("release-assets.githubusercontent.com"),
        QStringLiteral("objects.githubusercontent.com"),
    };
    return url.scheme() == QLatin1String("https") && url.userInfo().isEmpty() && url.port(443) == 443
        && hosts.contains(url.host().toLower());
}

} // namespace kai::core
