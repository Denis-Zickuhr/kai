#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "core/update-model.h"
#include "engine/store-signature.h"
#include "engine/update-downloader.h"
#include "engine/update-signing-key.h"
#include "fake-update-server.h"

using namespace kai;

class TestUpdateDownloader : public QObject {
    Q_OBJECT

    const QByteArray m_payload = QByteArray(200 * 1024, 'k');

    const engine::store_signature::KeyPair m_key = engine::store_signature::generateKeyPair();
    // Um servidor por arquivo: a lista de somas assinada com a chave do teste.
    FakeUpdateServer m_signature;

    engine::UpdateDownloader::Options options() const
    {
        engine::UpdateDownloader::Options o;
        o.userAgent = QStringLiteral("Kai/test");
        o.publicKey = m_key.publicKey;
        o.allowUrl = [](const QUrl &url) { return url.host() == QLatin1String("127.0.0.1"); };
        return o;
    }

    // Dois servidores: um devolve o SHA256SUMS, o outro o arquivo.
    core::ReleaseInfo release(const FakeUpdateServer &sums, const FakeUpdateServer &file)
    {
        const QByteArray list = sums.response.mid(sums.response.indexOf("\r\n\r\n") + 4);
        m_signature.response = FakeUpdateServer::reply("200 OK", engine::store_signature::sign(list, m_key.secretKey));
        core::ReleaseInfo r;
        r.version = QStringLiteral("9.0.0");
        r.assets = {{QStringLiteral("SHA256SUMS"), sums.url(), 0},
                    {QStringLiteral("app.bin"), file.url(), m_payload.size()},
                    {QStringLiteral("SHA256SUMS.sig"), m_signature.url(), 64}};
        return r;
    }

    QByteArray sumsFor(const QByteArray &data) const
    {
        return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() + "  app.bin\n";
    }

private slots:
    void refusesAnUnsignedOrBadlySignedList()
    {
        FakeUpdateServer sums, file;
        sums.response = FakeUpdateServer::reply("200 OK", sumsFor(m_payload));
        engine::UpdateDownloader downloader(options());
        QSignalSpy ready(&downloader, &engine::UpdateDownloader::ready);
        QSignalSpy failed(&downloader, &engine::UpdateDownloader::failed);
        auto r = release(sums, file);
        // Assinada por outra chave.
        const auto other = engine::store_signature::generateKeyPair();
        m_signature.response = FakeUpdateServer::reply(
            "200 OK", engine::store_signature::sign(sumsFor(m_payload), other.secretKey));
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("bad_signature"));
        r.assets.removeLast();
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(failed.size(), 2);
        QCOMPARE(failed.at(1).at(0).toString(), QStringLiteral("no_signature"));
        QCOMPARE(ready.size(), 0);
        QVERIFY(file.requests.isEmpty());
    }

    // O que o openssl dos workflows assina, o Kai verifica (fixture assinada com uma chave descartável).
    void acceptsAnOpensslSignature()
    {
        const auto read = [](const QString &name) {
            QFile f(QStringLiteral("tests/fixtures/updates/") + name);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        const QByteArray list = read(QStringLiteral("SHA256SUMS"));
        const QByteArray signature = read(QStringLiteral("SHA256SUMS.sig"));
        const QByteArray key = engine::store_signature::fromBase64(
            QString::fromLatin1(read(QStringLiteral("test-public-key.b64")).trimmed()));
        QCOMPARE(signature.size(), 64);
        QVERIFY(engine::store_signature::verify(list, signature, key));
        QVERIFY(!engine::store_signature::verify(list + "x", signature, key));
        QCOMPARE(engine::store_signature::fromBase64(QLatin1String(engine::kUpdateSigningPublicKey)).size(), 32);
    }

    void parsesSha256Sums()
    {
        const QByteArray hex(64, 'a');
        const auto sums = core::parseSha256Sums(hex + "  one\n" + QByteArray(64, 'B') + " *two\nshort  three\n");
        QCOMPARE(sums.size(), 2);
        QCOMPARE(sums.value(QStringLiteral("one")), hex);
        QCOMPARE(sums.value(QStringLiteral("two")), QByteArray(64, 'b'));
    }

    void downloadsAndVerifiesFollowingRedirects()
    {
        FakeUpdateServer sums, file, redirect;
        sums.response = FakeUpdateServer::reply("200 OK", sumsFor(m_payload));
        file.response = FakeUpdateServer::reply("200 OK", m_payload);
        redirect.response = FakeUpdateServer::reply("302 Found", {}, "Location: " + file.url().toEncoded() + "\r\n");
        QTemporaryDir dir;
        engine::UpdateDownloader downloader(options());
        QSignalSpy ready(&downloader, &engine::UpdateDownloader::ready);
        QSignalSpy finished(&downloader, &engine::UpdateDownloader::finished);
        const auto r = release(sums, redirect);
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(ready.size(), 1);
        downloader.download(dir.path());
        QTRY_COMPARE(finished.size(), 1);
        QFile saved(dir.filePath(QStringLiteral("app.bin")));
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QCOMPARE(saved.readAll(), m_payload);
    }

    void aWrongChecksumLeavesNothingBehind()
    {
        FakeUpdateServer sums, file;
        sums.response = FakeUpdateServer::reply("200 OK", sumsFor("something else"));
        file.response = FakeUpdateServer::reply("200 OK", m_payload);
        QTemporaryDir dir;
        engine::UpdateDownloader downloader(options());
        QSignalSpy ready(&downloader, &engine::UpdateDownloader::ready);
        QSignalSpy failed(&downloader, &engine::UpdateDownloader::failed);
        const auto r = release(sums, file);
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(ready.size(), 1);
        downloader.download(dir.path());
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("checksum_mismatch"));
        QVERIFY(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).isEmpty());
    }

    void cancellingLeavesNoPartialFile()
    {
        FakeUpdateServer sums, file;
        sums.response = FakeUpdateServer::reply("200 OK", sumsFor(m_payload));
        // Cabeçalho promete mais do que manda: o download fica em andamento.
        file.response = "HTTP/1.1 200 OK\r\nContent-Length: 204800\r\n\r\n" + m_payload.left(1000);
        QTemporaryDir dir;
        engine::UpdateDownloader downloader(options());
        QSignalSpy ready(&downloader, &engine::UpdateDownloader::ready);
        QSignalSpy progress(&downloader, &engine::UpdateDownloader::progress);
        const auto r = release(sums, file);
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(ready.size(), 1);
        downloader.download(dir.path());
        downloader.cancel();
        QTest::qWait(100);
        QVERIFY(QDir(dir.path()).entryList(QDir::Files | QDir::Hidden).isEmpty());
    }

    void refusesAReleaseWithoutChecksums()
    {
        FakeUpdateServer sums, file;
        sums.response = FakeUpdateServer::reply("200 OK", "nothing here\n");
        engine::UpdateDownloader downloader(options());
        QSignalSpy failed(&downloader, &engine::UpdateDownloader::failed);
        auto r = release(sums, file);
        downloader.prepare(r, r.assets.at(1));
        QTRY_COMPARE(failed.size(), 1);
        QCOMPARE(failed.at(0).at(0).toString(), QStringLiteral("no_checksums"));
        r.assets.removeFirst();
        downloader.prepare(r, r.assets.at(0));
        QTRY_COMPARE(failed.size(), 2);
    }
};

QTEST_GUILESS_MAIN(TestUpdateDownloader)
#include "test_update_downloader.moc"
