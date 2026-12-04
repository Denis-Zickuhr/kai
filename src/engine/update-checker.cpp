#include "engine/update-checker.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>

#include "engine/http-runner.h"
#include "utils/logger.h"

namespace kai::engine {

namespace {

constexpr qint64 kMaxBodyBytes = 4 * 1024 * 1024;

struct CachedResponse {
    QByteArray etag;
    QByteArray body;
};

CachedResponse readCache(const QString &path)
{
    CachedResponse cache;
    QFile file(path);
    if (path.isEmpty() || !file.open(QIODevice::ReadOnly)) return cache;
    const QJsonObject o = QJsonDocument::fromJson(file.read(2 * kMaxBodyBytes)).object();
    cache.etag = o.value(QStringLiteral("etag")).toString().toLatin1();
    cache.body = o.value(QStringLiteral("body")).toString().toUtf8();
    return cache;
}

void writeCache(const QString &path, const QByteArray &etag, const QByteArray &body)
{
    if (path.isEmpty() || etag.isEmpty()) return;
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return;
    const QJsonObject o{{QStringLiteral("etag"), QString::fromLatin1(etag)},
                        {QStringLiteral("body"), QString::fromUtf8(body)}};
    file.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
    file.commit();
}

} // namespace

UpdateChecker::Options UpdateChecker::defaultOptions(const QString &cacheFile, const QString &currentVersion)
{
    Options options;
    options.releasesUrl =
        QUrl(QStringLiteral("https://api.github.com/repos/Denis-Zickuhr/kai/releases?per_page=20"));
    options.cacheFile = cacheFile;
    options.userAgent = QStringLiteral("Kai/") + currentVersion;
    options.allowUrl = &core::isTrustedUpdateUrl;
#if defined(KAI_DEV_UPDATE_OVERRIDE)
    // Só em build de teste (-DKAI_DEV_UPDATE_OVERRIDE=ON): aponta a busca para um servidor local.
    const QUrl base(qEnvironmentVariable("KAI_UPDATE_API_BASE"));
    if (base.isValid() && !base.host().isEmpty()) {
        options.releasesUrl = base.resolved(QUrl(QStringLiteral("/repos/Denis-Zickuhr/kai/releases?per_page=20")));
        options.allowUrl = [base](const QUrl &url) {
            return core::isTrustedUpdateUrl(url) || (url.host() == base.host() && url.port() == base.port());
        };
    }
#endif
    return options;
}

UpdateChecker::UpdateChecker(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_nam(new QNetworkAccessManager(this))
{
}

bool UpdateChecker::isBusy() const
{
    return m_reply != nullptr;
}

void UpdateChecker::cancel()
{
    ++m_generation;
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void UpdateChecker::check(const UpdateCheckRequest &request)
{
    cancel();
    m_request = request;
    send(m_options.releasesUrl, 2);
}

void UpdateChecker::failLater(const QString &code)
{
    utils::Logger::warning(QStringLiteral("updates"), QStringLiteral("check failed: %1").arg(code));
    const quint64 generation = m_generation;
    QTimer::singleShot(0, this, [this, code, generation]() {
        if (generation == m_generation) emit failed(code);
    });
}

void UpdateChecker::send(const QUrl &url, int redirectsLeft)
{
    if (!m_options.allowUrl || !m_options.allowUrl(url)) {
        failLater(QStringLiteral("insecure"));
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, m_options.userAgent);
    request.setRawHeader("Accept", "application/vnd.github+json");
    // Sem isto o Qt manda o idioma do sistema; nada além da versão do Kai identifica a máquina.
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(m_options.timeoutMs);
    const CachedResponse cache = readCache(m_options.cacheFile);
    if (!cache.etag.isEmpty() && !cache.body.isEmpty()) {
        request.setRawHeader("If-None-Match", cache.etag);
    }
    m_nam->setProxy(resolveHttpProxy(QStringLiteral("system"), url));
    QNetworkReply *reply = m_nam->get(request);
    m_reply = reply;
    connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64) {
        if (received > kMaxBodyBytes) reply->abort();
    });
    connect(reply, &QNetworkReply::finished, this,
            [this, reply, url, redirectsLeft]() { handleReply(reply, url, redirectsLeft); });
}

void UpdateChecker::handleReply(QNetworkReply *reply, const QUrl &url, int redirectsLeft)
{
    reply->deleteLater();
    m_reply = nullptr;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (status == 304) {
        deliver(readCache(m_options.cacheFile).body);
        return;
    }
    if (status >= 300 && status < 400) {
        const QUrl location = reply->header(QNetworkRequest::LocationHeader).toUrl();
        if (redirectsLeft <= 0 || location.isEmpty()) {
            failLater(QStringLiteral("bad_response"));
            return;
        }
        send(url.resolved(location), redirectsLeft - 1);
        return;
    }
    // Sem token, o GitHub responde 403 (ou 429) quando o limite por IP estoura.
    if (status == 403 || status == 429) {
        failLater(QStringLiteral("rate_limit"));
        return;
    }
    if (reply->error() != QNetworkReply::NoError || status != 200) {
        failLater(QStringLiteral("network"));
        return;
    }
    const QByteArray body = reply->readAll();
    bool ok = false;
    core::parseReleases(body, &ok);
    if (!ok) {
        failLater(QStringLiteral("bad_response"));
        return;
    }
    writeCache(m_options.cacheFile, reply->rawHeader("ETag"), body);
    deliver(body);
}

void UpdateChecker::deliver(const QByteArray &body)
{
    bool ok = false;
    int skipped = 0;
    const QVector<core::ReleaseInfo> releases = core::parseReleases(body, &ok, &skipped);
    if (!ok) {
        failLater(QStringLiteral("bad_response"));
        return;
    }
    if (skipped > 0) {
        utils::Logger::warning(QStringLiteral("updates"), QStringLiteral("ignored %1 release(s)").arg(skipped));
    }
    UpdateCheckResult result;
    const auto update = core::pickUpdate(releases, m_request.currentVersion, m_request.includeBetas,
                                         m_request.skippedVersion);
    if (update) {
        result.available = true;
        result.release = *update;
    }
    emit finished(result);
}

} // namespace kai::engine
