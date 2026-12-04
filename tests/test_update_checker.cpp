#include <QtTest>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "cli/cli-version-check.h"
#include "engine/update-checker.h"
#include "fake-update-server.h"

using namespace kai;

class TestUpdateChecker : public QObject {
    Q_OBJECT

    static QByteArray releases()
    {
        QFile file(QStringLiteral("tests/fixtures/updates/releases.json"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

    // Aceita só o servidor local do teste (a política real exige HTTPS do GitHub).
    static engine::UpdateChecker::Options options(const FakeUpdateServer &server, const QString &cache = QString())
    {
        engine::UpdateChecker::Options o;
        o.releasesUrl = server.url();
        o.cacheFile = cache;
        o.userAgent = QStringLiteral("Kai/1.0.0");
        const int port = server.serverPort();
        o.allowUrl = [port](const QUrl &url) { return url.host() == QLatin1String("127.0.0.1") && url.port() == port; };
        return o;
    }

    static engine::UpdateCheckRequest request(const QString &current = QStringLiteral("1.0.0"))
    {
        engine::UpdateCheckRequest r;
        r.currentVersion = current;
        return r;
    }

    // Roda uma busca e devolve o código de erro (vazio = finished, com o resultado em `result`).
    static QString run(engine::UpdateChecker &checker, const engine::UpdateCheckRequest &req,
                       engine::UpdateCheckResult *result = nullptr)
    {
        QString error = QStringLiteral("timeout");
        QEventLoop loop;
        const auto done = connect(&checker, &engine::UpdateChecker::finished, &loop,
                                  [&](const engine::UpdateCheckResult &r) {
                                      if (result) *result = r;
                                      error.clear();
                                      loop.quit();
                                  });
        const auto fail = connect(&checker, &engine::UpdateChecker::failed, &loop, [&](const QString &code) {
            error = code;
            loop.quit();
        });
        QTimer::singleShot(5000, &loop, &QEventLoop::quit);
        checker.check(req);
        loop.exec();
        disconnect(done);
        disconnect(fail);
        return error;
    }

private slots:
    void findsTheNewerReleaseAndSendsOnlyTheVersion()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases(), "ETag: \"abc\"\r\n");
        engine::UpdateChecker checker(options(server));
        engine::UpdateCheckResult result;
        QCOMPARE(run(checker, request(), &result), QString());
        QVERIFY(result.available);
        QCOMPARE(result.release.version, QStringLiteral("1.1.0"));
        const QByteArray sent = server.requests.value(0);
        QVERIFY(sent.contains("User-Agent: Kai/1.0.0\r\n"));
        QVERIFY(sent.contains("Accept-Language: en\r\n"));
        QVERIFY(!sent.contains("Cookie"));
        QVERIFY(!sent.contains("Authorization"));
    }

    void reusesTheCachedBodyOnNotModified()
    {
        QTemporaryDir dir;
        const QString cache = dir.filePath(QStringLiteral("cache.json"));
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases(), "ETag: \"abc\"\r\n");
        engine::UpdateChecker checker(options(server, cache));
        QCOMPARE(run(checker, request()), QString());
        server.response = FakeUpdateServer::reply("304 Not Modified", {});
        engine::UpdateCheckResult result;
        QCOMPARE(run(checker, request(), &result), QString());
        QVERIFY(server.requests.value(1).contains("If-None-Match: \"abc\""));
        QCOMPARE(result.release.version, QStringLiteral("1.1.0"));
    }

    void mapsFailuresToShortCodes_data()
    {
        QTest::addColumn<QByteArray>("response");
        QTest::addColumn<QString>("code");
        QTest::newRow("rate limit") << FakeUpdateServer::reply("403 Forbidden", "{}") << QStringLiteral("rate_limit");
        QTest::newRow("too many") << FakeUpdateServer::reply("429 Too Many", "{}") << QStringLiteral("rate_limit");
        QTest::newRow("server error") << FakeUpdateServer::reply("500 Oops", "x") << QStringLiteral("network");
        QTest::newRow("not a list") << FakeUpdateServer::reply("200 OK", "{}") << QStringLiteral("bad_response");
    }

    void mapsFailuresToShortCodes()
    {
        QFETCH(QByteArray, response);
        QFETCH(QString, code);
        FakeUpdateServer server;
        server.response = response;
        engine::UpdateChecker checker(options(server));
        QCOMPARE(run(checker, request()), code);
    }

    void refusesRedirectsOutsideTheAllowedHosts()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("302 Found", {}, "Location: http://evil.invalid/releases\r\n");
        engine::UpdateChecker checker(options(server));
        QCOMPARE(run(checker, request()), QStringLiteral("insecure"));
        QCOMPARE(server.requests.size(), 1);
    }

    void defaultPolicyRefusesPlainHttpWithoutConnecting()
    {
        FakeUpdateServer server;
        auto o = engine::UpdateChecker::defaultOptions(QString(), QStringLiteral("1.0.0"));
        o.releasesUrl = server.url();
        engine::UpdateChecker checker(o);
        QCOMPARE(run(checker, request()), QStringLiteral("insecure"));
        QVERIFY(server.requests.isEmpty());
    }

    void cliExitCodesAndJson()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases());
        QString out;
        QCOMPARE(cli::checkAndPrintVersion(options(server), request(), true, &out), cli::kVersionAvailable);
        const QJsonObject o = QJsonDocument::fromJson(out.toUtf8()).object();
        QCOMPARE(o.value(QStringLiteral("latest")).toString(), QStringLiteral("1.1.0"));
        QCOMPARE(o.value(QStringLiteral("update_available")).toBool(), true);
        QCOMPARE(cli::checkAndPrintVersion(options(server), request(QStringLiteral("2.0.0")), false, &out),
                 cli::kVersionUpToDate);
        server.response = FakeUpdateServer::reply("500 Oops", "x");
        QCOMPARE(cli::checkAndPrintVersion(options(server), request(), true, &out), cli::kVersionCheckError);
        QVERIFY(out.contains(QStringLiteral("\"error\"")));
    }
};

QTEST_GUILESS_MAIN(TestUpdateChecker)
#include "test_update_checker.moc"
