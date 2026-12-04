#pragma once

#include <QObject>
#include <QPointer>
#include <QUrl>

#include <functional>

#include "core/update-model.h"

class QNetworkAccessManager;
class QNetworkReply;

namespace kai::engine {

struct UpdateCheckRequest {
    QString currentVersion;
    bool includeBetas = false;
    QString skippedVersion;
};

struct UpdateCheckResult {
    bool available = false;
    core::ReleaseInfo release; // só com `available`
};

// Pergunta à API do GitHub quais releases existem. Assíncrono; só vai à rede quando check() é chamado.
class UpdateChecker : public QObject {
    Q_OBJECT

public:
    struct Options {
        QUrl releasesUrl;
        QString cacheFile; // última resposta + ETag (um 304 não conta no limite da API)
        QString userAgent;
        std::function<bool(const QUrl &)> allowUrl;
        int timeoutMs = 15000;
    };
    // A API pública do GitHub, só por HTTPS.
    static Options defaultOptions(const QString &cacheFile, const QString &currentVersion);

    explicit UpdateChecker(const Options &options, QObject *parent = nullptr);

    void check(const UpdateCheckRequest &request); // cancela a busca anterior
    void cancel();
    bool isBusy() const;

signals:
    void finished(const kai::engine::UpdateCheckResult &result);
    void failed(const QString &code); // "insecure", "network", "rate_limit" ou "bad_response"

private:
    void send(const QUrl &url, int redirectsLeft);
    void handleReply(QNetworkReply *reply, const QUrl &url, int redirectsLeft);
    void deliver(const QByteArray &body);
    void failLater(const QString &code);

    Options m_options;
    UpdateCheckRequest m_request;
    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_reply;
    quint64 m_generation = 0;
};

} // namespace kai::engine
