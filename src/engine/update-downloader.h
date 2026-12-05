#pragma once

#include <QCryptographicHash>
#include <QObject>
#include <QPointer>
#include <QSaveFile>
#include <QUrl>

#include <functional>
#include <memory>

#include "core/update-model.h"

class QNetworkAccessManager;
class QNetworkReply;

namespace kai::engine {

// Baixa o arquivo de uma release e só o entrega se o SHA256SUMS dela estiver ASSINADO com a chave do dono
// (SHA256SUMS.sig, ed25519) e o arquivo conferir com a soma. Assíncrono: prepare() traz e verifica a lista, download()
// grava o arquivo em pedaços (nada inteiro na memória).
class UpdateDownloader : public QObject {
    Q_OBJECT

public:
    struct Options {
        std::function<bool(const QUrl &)> allowUrl;
        QString userAgent;
        QByteArray publicKey; // 32 bytes; vazio = a chave embutida no Kai
        int timeoutMs = 30000; // sem receber nada por este tempo
    };

    explicit UpdateDownloader(const Options &options, QObject *parent = nullptr);
    ~UpdateDownloader() override;

    void prepare(const core::ReleaseInfo &release, const core::UpdateAsset &asset);
    // Só depois de ready(). Grava em `directory/<nome do arquivo>`.
    void download(const QString &directory);
    // Interrompe sem deixar arquivo pela metade.
    void cancel();

signals:
    void ready();
    void progress(qint64 received, qint64 total);
    void finished(const QString &path);
    // "insecure", "network", "no_checksums", "no_signature", "bad_signature", "checksum_mismatch", "too_large" ou "disk"
    void failed(const QString &code);

private:
    using ReplyHandler = std::function<void(QNetworkReply *)>;
    // GET seguindo redirects só para endereços permitidos; `started` recebe cada resposta (inclusive a final).
    void get(const QUrl &url, int redirectsLeft, const ReplyHandler &started, const ReplyHandler &done);
    void fail(const QString &code);
    void abortReply();
    // GET de um arquivo pequeno (limitado), entregue inteiro.
    void getSmall(const QUrl &url, const std::function<void(const QByteArray &)> &done);

    Options m_options;
    QNetworkAccessManager *m_nam = nullptr;
    QPointer<QNetworkReply> m_reply;
    core::UpdateAsset m_asset;
    QByteArray m_expected;
    std::unique_ptr<QSaveFile> m_file;
    QCryptographicHash m_hash{QCryptographicHash::Sha256};
    qint64 m_received = 0;
    quint64 m_generation = 0;
};

} // namespace kai::engine
