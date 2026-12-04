#include <QtTest>

#include <QCryptographicHash>
#include <QDir>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "core/update-model.h"
#include "engine/update-downloader.h"
#include "fake-update-server.h"

using namespace kai;

class TestUpdateDownloader : public QObject {
    Q_OBJECT

    const QByteArray m_payload = QByteArray(200 * 1024, 'k');

    static engine::UpdateDownloader::Options options()
    {
        engine::UpdateDownloader::Options o;
        o.userAgent = QStringLiteral("Kai/test");
        o.allowUrl = [](const QUrl &url) { return url.host() == QLatin1String("127.0.0.1"); };
        return o;
    }

    // Dois servidores: um devolve o SHA256SUMS, o outro o arquivo.
    core::ReleaseInfo release(const FakeUpdateServer &sums, const FakeUpdateServer &file) const
    {
        core::ReleaseInfo r;
        r.version = QStringLiteral("9.0.0");
        r.assets = {{QStringLiteral("SHA256SUMS"), sums.url(), 0},
                    {QStringLiteral("app.bin"), file.url(), m_payload.size()}};
        return r;
    }

    QByteArray sumsFor(const QByteArray &data) const
    {
        return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex() + "  app.bin\n";
    }

private slots:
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
