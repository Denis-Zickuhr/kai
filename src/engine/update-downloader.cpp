#include "engine/update-downloader.h"

#include <QDir>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimer>

#include "engine/http-runner.h"
#include "engine/store-signature.h"
#include "engine/update-signing-key.h"
#include "utils/logger.h"

namespace kai::engine {

namespace {

constexpr qint64 kMaxChecksumBytes = 64 * 1024;
constexpr qint64 kMaxAssetBytes = 512LL * 1024 * 1024;

} // namespace

UpdateDownloader::UpdateDownloader(const Options &options, QObject *parent)
    : QObject(parent), m_options(options), m_nam(new QNetworkAccessManager(this))
{
    if (m_options.publicKey.isEmpty()) {
        m_options.publicKey = store_signature::fromBase64(QLatin1String(kUpdateSigningPublicKey));
    }
}

UpdateDownloader::~UpdateDownloader()
{
    cancel();
}

void UpdateDownloader::abortReply()
{
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void UpdateDownloader::cancel()
{
    ++m_generation;
    abortReply();
    if (m_file) {
        m_file->cancelWriting();
        m_file.reset(); // o QSaveFile apaga o temporário
    }
}

// Emite fora da pilha atual: quem chama pode estar no meio do próprio prepare()/download().
void UpdateDownloader::fail(const QString &code)
{
    utils::Logger::warning(QStringLiteral("updates"), QStringLiteral("download failed: %1").arg(code));
    cancel();
    const quint64 generation = m_generation;
    QTimer::singleShot(0, this, [this, code, generation]() {
        if (generation == m_generation) emit failed(code);
    });
}

void UpdateDownloader::get(const QUrl &url, int redirectsLeft, const ReplyHandler &started, const ReplyHandler &done)
{
    if (!m_options.allowUrl || !m_options.allowUrl(url)) {
        fail(QStringLiteral("insecure"));
        return;
    }
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, m_options.userAgent);
    request.setRawHeader("Accept-Language", "en");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(m_options.timeoutMs);
    m_nam->setProxy(resolveHttpProxy(QStringLiteral("system"), url));
    QNetworkReply *reply = m_nam->get(request);
    m_reply = reply;
    started(reply);
    connect(reply, &QNetworkReply::finished, this, [this, reply, url, redirectsLeft, started, done]() {
        reply->deleteLater();
        m_reply = nullptr;
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 300 && status < 400) {
            const QUrl location = reply->header(QNetworkRequest::LocationHeader).toUrl();
            if (redirectsLeft <= 0 || location.isEmpty()) {
                fail(QStringLiteral("network"));
                return;
            }
            get(url.resolved(location), redirectsLeft - 1, started, done);
            return;
        }
        if (reply->error() != QNetworkReply::NoError || status != 200) {
            fail(QStringLiteral("network"));
            return;
        }
        done(reply);
    });
}

void UpdateDownloader::prepare(const core::ReleaseInfo &release, const core::UpdateAsset &asset)
{
    cancel();
    m_asset = asset;
    m_expected.clear();
    const auto sums = core::findAsset(release, QStringLiteral("SHA256SUMS"));
    if (!sums) {
        fail(QStringLiteral("no_checksums"));
        return;
    }
    const auto signature = core::findAsset(release, QStringLiteral("SHA256SUMS.sig"));
    if (!signature) {
        fail(QStringLiteral("no_signature"));
        return;
    }
    const QUrl signatureUrl = signature->url;
    getSmall(sums->url, [this, signatureUrl](const QByteArray &list) {
        getSmall(signatureUrl, [this, list](const QByteArray &sig) {
            if (!store_signature::verify(list, sig, m_options.publicKey)) {
                fail(QStringLiteral("bad_signature"));
                return;
            }
            m_expected = core::parseSha256Sums(list).value(m_asset.name);
            if (m_expected.isEmpty()) {
                fail(QStringLiteral("no_checksums"));
                return;
            }
            emit ready();
        });
    });
}

void UpdateDownloader::getSmall(const QUrl &url, const std::function<void(const QByteArray &)> &done)
{
    const auto limit = [this](QNetworkReply *reply) {
        connect(reply, &QNetworkReply::downloadProgress, this, [reply](qint64 received, qint64) {
            if (received > kMaxChecksumBytes) reply->abort();
        });
    };
    get(url, 5, limit, [done](QNetworkReply *reply) { done(reply->readAll()); });
}

void UpdateDownloader::download(const QString &directory)
{
    // O nome vem da release: nunca pode sair da pasta.
    if (m_expected.isEmpty() || m_asset.name.contains(QLatin1Char('/')) || m_asset.name.contains(QLatin1Char('\\'))) {
        fail(QStringLiteral("no_checksums"));
        return;
    }
    cancel();
    QDir().mkpath(directory);
    const QString path = QDir(directory).filePath(m_asset.name);
    m_file = std::make_unique<QSaveFile>(path);
    if (!m_file->open(QIODevice::WriteOnly)) {
        fail(QStringLiteral("disk"));
        return;
    }

    const auto stream = [this](QNetworkReply *reply) {
        m_hash.reset();
        m_received = 0;
        connect(reply, &QNetworkReply::readyRead, this, [this, reply]() {
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (status != 200 || !m_file) return;
            const QByteArray chunk = reply->readAll();
            m_received += chunk.size();
            const qint64 limit = m_asset.size > 0 ? m_asset.size : kMaxAssetBytes;
            if (m_received > limit) {
                fail(QStringLiteral("too_large"));
                return;
            }
            m_hash.addData(chunk);
            if (m_file->write(chunk) != chunk.size()) {
                fail(QStringLiteral("disk"));
                return;
            }
            emit progress(m_received, m_asset.size);
        });
    };
    get(m_asset.url, 5, stream, [this, path](QNetworkReply *reply) {
        const QByteArray rest = reply->readAll();
        if (!m_file) return;
        m_hash.addData(rest);
        if (m_file->write(rest) != rest.size()) {
            fail(QStringLiteral("disk"));
            return;
        }
        if (m_hash.result().toHex() != m_expected) {
            fail(QStringLiteral("checksum_mismatch"));
            return;
        }
        if (!m_file->commit()) {
            fail(QStringLiteral("disk"));
            return;
        }
        m_file.reset();
        emit finished(path);
    });
}

} // namespace kai::engine
