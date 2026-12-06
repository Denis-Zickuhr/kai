#include <QTest>

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QTemporaryDir>

#include "core/yaml-bridge.h"
#include "engine/command-language.h"
#include "engine/kip-session.h"
#include "engine/store-client.h"
#include "engine/store-installer.h"

using namespace kai::core;
using namespace kai::engine;

// A store oficial (store/): o catálogo carrega, cada pacote passa pela verificação de hashes e os apps KIP rodam
// de verdade pela KipSession.

namespace {

constexpr int kWait = 20000;

QByteArray readAll(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct App {
    ProcessRunner runner;
    KipSession session{&runner};
    QTemporaryDir tmp;

    App(const QString &code, QMap<QString, QString> env)
    {
        // Como o Kai injeta o módulo `kip` num comando Python.
        QFile::copy(QStringLiteral("src/engine/kip-modules/kip.py"), tmp.filePath(QStringLiteral("kip.py")));
        QFile script(tmp.filePath(QStringLiteral("app.py")));
        script.open(QIODevice::WriteOnly);
        script.write(code.toUtf8());
        script.close();
        env.insert(QStringLiteral("PATH"), QStringLiteral("/usr/bin:/bin"));
        env.insert(QStringLiteral("KIP_VERSION"), QStringLiteral("1"));
        session.start(QStringLiteral("python3 '%1'").arg(script.fileName()), tmp.path(), env);
    }

    bool awaiting(const QString &id) const
    {
        const auto &o = session.screen().openScreen();
        return o && o->id == id && session.screen().awaitingInput() && !o->locked && !o->changePending;
    }
};

} // namespace

class TestOfficialStore : public QObject {
    Q_OBJECT

private slots:
    void theCatalogLoadsAndEveryPackageVerifies()
    {
        StoreProviderConfig provider;
        provider.id = QStringLiteral("official");
        provider.name = QStringLiteral("Kai");
        provider.kind = StoreProviderKind::File;
        provider.location = QStringLiteral("store/catalog.yml");
        StoreClient client(provider, {});
        StoreCatalogResult catalog;
        bool done = false;
        client.loadCatalog([&](const StoreCatalogResult &r) { catalog = r; done = true; });
        QTRY_VERIFY_WITH_TIMEOUT(done, kWait);
        QVERIFY2(catalog.ok, qPrintable(catalog.error));
        QCOMPARE(catalog.catalog.packages.size(), 2);
        QCOMPARE(catalog.catalog.header.categories.size(), 2);
        QCOMPARE(catalog.catalog.header.categories.first().id, QStringLiteral("tools"));

        QTemporaryDir staging;
        for (const StoreIndexEntry &entry : catalog.catalog.packages) {
            const auto version = latestCompatible(entry);
            QVERIFY2(version, qPrintable(entry.id));
            StoreManifestResult manifest;
            bool fetched = false;
            client.fetchManifest(*version, [&](const StoreManifestResult &r) { manifest = r; fetched = true; });
            QTRY_VERIFY_WITH_TIMEOUT(fetched, kWait);
            QVERIFY2(manifest.ok, qPrintable(manifest.error));
            StoreInstaller installer(&client);
            StoreStagedPackage staged;
            bool ready = false;
            installer.stage(manifest.manifest, version->manifest, staging.path(),
                            [&](const StoreStagedPackage &r) { staged = r; ready = true; });
            QTRY_VERIFY_WITH_TIMEOUT(ready, kWait);
            QVERIFY2(staged.ok, qPrintable(entry.id + QLatin1Char(' ') + staged.error + staged.errorDetail));
            QCOMPARE(staged.preview.commands.size(), 1);
            StoreInstaller::discard(staged);
        }
    }

    void theJwtDecoderRejectsGarbageThenDecodes()
    {
        bool ok = false;
        QString error;
        const QString json = yamlTextToJsonText(
            QString::fromUtf8(readAll(QStringLiteral("store/packages/kai/jwt-decoder/1.0.0/kai.yml"))), &ok, &error);
        QVERIFY2(ok, qPrintable(error));
        const QString code = QJsonDocument::fromJson(json.toUtf8()).object().value(QStringLiteral("commands")).toArray().first().toObject()
                                 .value(QStringLiteral("command")).toString();
        QVERIFY(code.contains(QStringLiteral("import kip")));

        App app(code, {});
        QTRY_VERIFY_WITH_TIMEOUT(app.awaiting(QStringLiteral("jwt")), kWait);
        app.session.setFieldValue(QStringLiteral("token"), QStringLiteral("a.b.c"));
        QVERIFY(app.session.submit());
        QTRY_VERIFY_WITH_TIMEOUT(app.awaiting(QStringLiteral("jwt"))
                                     && !app.session.screen().openScreen()->errors.isEmpty(), kWait);
        // {"alg":"HS256"} . {"sub":"kai"}
        app.session.setFieldValue(QStringLiteral("token"),
                                  QStringLiteral("Bearer eyJhbGciOiJIUzI1NiJ9.eyJzdWIiOiJrYWkifQ.sig"));
        QVERIFY(app.session.submit());
        QTRY_VERIFY_WITH_TIMEOUT(app.session.outcome().finished, kWait);
        QVERIFY(app.session.screen().done());
        const auto actions = app.session.screen().done()->actions;
        QCOMPARE(actions.size(), 1);
        QVERIFY(actions.first().value.contains(QStringLiteral("\"sub\": \"kai\"")));
    }

    void theRabbitClientBrowsesARealBroker()
    {
        const QString url = qEnvironmentVariable("KAI_TEST_RABBITMQ_URL");
        if (url.isEmpty()) QSKIP("set KAI_TEST_RABBITMQ_URL to run against a broker");
        const QString code = QString::fromUtf8(
            readAll(QStringLiteral("store/packages/kai/rabbitmq/1.0.0/rabbitmq.kai/commands/manager.py")));
        App app(code, {{QStringLiteral("RABBITMQ_URL"), url}});
        QTRY_VERIFY_WITH_TIMEOUT(app.awaiting(QStringLiteral("connect")), kWait);
        const auto rows = [&]() {
            for (const KipField &f : app.session.screen().openScreen()->fields) {
                if (f.name == QStringLiteral("item")) return int(f.rows.size());
            }
            return -1;
        };
        app.session.setFieldValue(QStringLiteral("password"), QStringLiteral("guest"));
        QVERIFY(app.session.submit());
        QTRY_VERIFY_WITH_TIMEOUT(app.awaiting(QStringLiteral("main")), kWait);
        QVERIFY(rows() > 5);

        for (const char *section : {"Connections", "Channels", "Exchanges", "Queues", "Users", "Vhosts", "Policies"}) {
            app.session.setFieldValue(QStringLiteral("section"), QString::fromLatin1(section));
            app.session.sendChange(QStringLiteral("section"));
            QTRY_VERIFY_WITH_TIMEOUT(app.awaiting(QStringLiteral("main")), kWait);
            QVERIFY2(rows() >= 0, section);
        }
        QVERIFY2(!app.session.logText().contains(QStringLiteral("Traceback")), qPrintable(app.session.logText()));
        app.session.cancel();
        QTRY_VERIFY_WITH_TIMEOUT(app.session.outcome().finished, kWait);
    }
};

QTEST_MAIN(TestOfficialStore)
#include "test_official_store.moc"
