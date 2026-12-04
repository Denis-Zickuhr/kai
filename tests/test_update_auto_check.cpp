#include <QtTest>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>

#include "core/config-manager.h"
#include "fake-update-server.h"
#include "ui/features/updates/update-auto-check.h"
#include "ui/main-window.h"
#include "ui/shared/tray-menu.h"

using namespace kai;

class TestUpdateAutoCheck : public QObject {
    Q_OBJECT

    static engine::UpdateChecker::Options options(const FakeUpdateServer &server)
    {
        engine::UpdateChecker::Options o;
        o.releasesUrl = server.url();
        o.userAgent = QStringLiteral("Kai/test");
        o.allowUrl = [](const QUrl &url) { return url.host() == QLatin1String("127.0.0.1"); };
        return o;
    }

    static QByteArray releases()
    {
        QFile f(QStringLiteral("tests/fixtures/updates/releases.json"));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    // Regressão de privacidade: instalação nova, sem mexer em nada, não faz requisição nenhuma.
    void aFreshInstallNeverContactsTheServer()
    {
        QTemporaryDir config;
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases());
        ui::MainWindow window;
        auto *autoCheck = window.findChild<ui::UpdateAutoCheck *>();
        QVERIFY(autoCheck);
        autoCheck->setCheckerOptions(options(server));
        autoCheck->start(10, 10);
        QTest::qWait(300);
        QVERIFY(server.requests.isEmpty());

        // E o mesmo caminho com a preferência ligada chega ao servidor, uma vez só.
        core::ConfigManager manager;
        core::SettingsData settings = manager.loadSettings();
        settings.updates.autoCheck = true;
        QVERIFY(manager.saveSettings(settings));
        QTRY_COMPARE(server.requests.size(), 1);
        QTest::qWait(300);
        QCOMPARE(server.requests.size(), 1);
        QVERIFY(!window.isVisible());
    }

    void remembersWhatWasFoundAndRespectsSkipAndOff()
    {
        QTemporaryDir dir;
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases());
        core::UpdateSettings settings;
        settings.autoCheck = true;
        ui::UpdateAutoCheck::Context context;
        context.settings = [&settings]() { return settings; };
        context.checker = options(server);
        context.currentVersion = QStringLiteral("1.0.0");
        context.stateFile = core::updateStatePath(dir.path());
        ui::UpdateAutoCheck check(context);
        QSignalSpy changed(&check, &ui::UpdateAutoCheck::availableChanged);
        check.start(1, 10);
        QTRY_COMPARE(changed.size(), 1);
        QCOMPARE(changed.last().at(0).toString(), QStringLiteral("1.1.0"));

        core::UpdateState state = core::loadUpdateState(context.stateFile);
        state.skippedVersion = QStringLiteral("1.1.0");
        QVERIFY(core::saveUpdateState(context.stateFile, state));
        check.refresh();
        QVERIFY(changed.last().at(0).toString().isEmpty());

        state.skippedVersion.clear();
        QVERIFY(core::saveUpdateState(context.stateFile, state));
        settings.autoCheck = false;
        check.refresh();
        QVERIFY(changed.last().at(0).toString().isEmpty());
    }

    void theTrayMenuOffersTheUpdateOnlyWhenKnown()
    {
        ui::TrayMenu menu;
        ui::TrayMenu::State state;
        menu.rebuild(state);
        const auto action = [&menu]() -> QAction * {
            for (QAction *a : menu.actions()) {
                if (a->objectName() == QLatin1String("trayUpdateAction")) return a;
            }
            return nullptr;
        };
        QVERIFY(!action());
        state.updateVersion = QStringLiteral("1.1.0");
        menu.rebuild(state);
        QVERIFY(action());
        QSignalSpy requested(&menu, &ui::TrayMenu::updateRequested);
        action()->trigger();
        QCOMPARE(requested.size(), 1);
    }
};

QTEST_MAIN(TestUpdateAutoCheck)
#include "test_update_auto_check.moc"
