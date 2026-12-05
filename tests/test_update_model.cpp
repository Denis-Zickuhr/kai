#include <QtTest>

#include <QFile>
#include <QTemporaryDir>
#include <optional>

#include "core/config-manager.h"
#include "core/update-model.h"
#include "core/update-state.h"

using namespace kai::core;

class TestUpdateModel : public QObject {
    Q_OBJECT

    static QVector<ReleaseInfo> fixture()
    {
        QFile file(QStringLiteral("tests/fixtures/updates/releases.json"));
        if (!file.open(QIODevice::ReadOnly)) return {};
        bool ok = false;
        return parseReleases(file.readAll(), &ok);
    }

private slots:
    void ignoresDraftsBadTagsAndEmptyReleases()
    {
        const auto releases = fixture();
        QCOMPARE(releases.size(), 2);
        QCOMPARE(releases[0].version, QStringLiteral("1.2.0-beta.1"));
        QVERIFY(releases[0].prerelease);
        QCOMPARE(releases[1].version, QStringLiteral("1.1.0"));
        // Página fora do GitHub não é aberta: usa a da tag.
        QCOMPARE(releases[1].pageUrl.toString(),
                 QStringLiteral("https://github.com/Denis-Zickuhr/kai/releases/tag/v1.1.0"));
    }

    void brokenDocumentsDoNotCrash()
    {
        bool ok = true;
        QVERIFY(parseReleases("{not json", &ok).isEmpty());
        QVERIFY(!ok);
        QVERIFY(parseReleases("{\"message\":\"Not Found\"}", &ok).isEmpty());
        QVERIFY(!ok);
        QVERIFY(parseReleases("[]", &ok).isEmpty());
        QVERIFY(ok);
    }

    void picksByChannelAndSkip()
    {
        const auto releases = fixture();
        const QString current = QStringLiteral("1.0.0");
        QCOMPARE(pickUpdate(releases, current, false)->version, QStringLiteral("1.1.0"));
        QCOMPARE(pickUpdate(releases, current, true)->version, QStringLiteral("1.2.0-beta.1"));
        QCOMPARE(pickUpdate(releases, QStringLiteral("1.1.0-beta.1"), false)->version, QStringLiteral("1.1.0"));
        QVERIFY(!pickUpdate(releases, QStringLiteral("1.1.0"), false));
        // Pulada some; uma mais nova que a pulada aparece.
        QVERIFY(!pickUpdate(releases, current, false, QStringLiteral("1.1.0")));
        QCOMPARE(pickUpdate(releases, current, true, QStringLiteral("1.1.0"))->version, QStringLiteral("1.2.0-beta.1"));
    }

    void picksTheAssetOfTheInstallKind()
    {
        const ReleaseInfo release = fixture().at(1);
        QCOMPARE(pickAsset(release, InstallKind::WindowsInstaller)->name, QStringLiteral("kai-1.1.0-setup.exe"));
        QCOMPARE(pickAsset(release, InstallKind::WindowsPortable)->name,
                 QStringLiteral("kai-1.1.0-windows-x86_64.zip"));
        QCOMPARE(pickAsset(release, InstallKind::AppImage)->name,
                 QStringLiteral("kai-1.1.0-linux-x86_64.AppImage"));
        QVERIFY(!pickAsset(release, InstallKind::Unmanaged));
    }

    void trustsOnlyHttpsGithubHosts()
    {
        QVERIFY(isTrustedUpdateUrl(QUrl(QStringLiteral("https://api.github.com/x"))));
        QVERIFY(isTrustedUpdateUrl(QUrl(QStringLiteral("https://release-assets.githubusercontent.com/x"))));
        QVERIFY(!isTrustedUpdateUrl(QUrl(QStringLiteral("http://github.com/x"))));
        QVERIFY(!isTrustedUpdateUrl(QUrl(QStringLiteral("https://github.com.evil.example/x"))));
        QVERIFY(!isTrustedUpdateUrl(QUrl(QStringLiteral("https://user@github.com/x"))));
        QVERIFY(!isTrustedUpdateUrl(QUrl(QStringLiteral("https://github.com:8443/x"))));
    }

    void defaultChannelFollowsTheRunningVersion()
    {
        QVERIFY(defaultIncludeBetas(QStringLiteral("1.1.0-beta.1")));
        QVERIFY(!defaultIncludeBetas(QStringLiteral("1.1.0")));
        QVERIFY(!defaultIncludeBetas(QStringLiteral("dev")));
    }

    void stateRoundTripsAndSurvivesCorruption()
    {
        QTemporaryDir dir;
        const QString path = updateStatePath(dir.path());
        UpdateState state;
        state.skippedVersion = QStringLiteral("1.1.0");
        state.lastCheck = QDateTime(QDate(2026, 12, 3), QTime(10, 0), Qt::UTC);
        state.lastResult = QStringLiteral("up_to_date");
        QVERIFY(saveUpdateState(path, state));
        const UpdateState loaded = loadUpdateState(path);
        QCOMPARE(loaded.skippedVersion, state.skippedVersion);
        QCOMPARE(loaded.lastCheck, state.lastCheck);
        QCOMPARE(loaded.lastResult, state.lastResult);
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("garbage");
        file.close();
        QVERIFY(loadUpdateState(path).skippedVersion.isEmpty());
    }

    // Importar: o canal vem; a busca automática nunca é ligada, e um pacote sem "updates" não mexe em nada.
    void importingNeverTurnsTheCheckOnOrOffByAccident()
    {
        QTemporaryDir config;
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        ConfigManager manager;
        SettingsData mine = manager.loadSettings();
        mine.updates.autoCheck = true;
        QVERIFY(manager.saveSettings(mine));
        const auto import = [&manager](const QByteArray &updates) {
            const QByteArray package = "{\"kai_export\":{\"scope\":\"global\",\"version\":1},"
                                       "\"settings\":{\"active_theme\":\"kai-dark\"" + updates + "}}";
            const auto result = ConfigManager::importFromJson(QString::fromUtf8(package));
            return result.ok && manager.mergeImportResult(result);
        };
        QVERIFY(import(""));
        QCOMPARE(manager.loadSettings().updates.autoCheck, true);
        QVERIFY(import(",\"updates\":{\"auto_check\":true,\"include_betas\":true}"));
        QCOMPARE(manager.loadSettings().updates.includeBetas, std::optional<bool>(true));
        QVERIFY(import(",\"updates\":{\"auto_check\":false}"));
        QCOMPARE(manager.loadSettings().updates.autoCheck, false);
        QVERIFY(import(",\"updates\":{\"auto_check\":true}"));
        QCOMPARE(manager.loadSettings().updates.autoCheck, false);
    }

    // O export leva a preferência de canal, nunca o estado local.
    void exportCarriesOnlyThePreference()
    {
        ConfigManager manager;
        SettingsData settings;
        QVERIFY(!manager.exportGlobal(settings, CommandsData()).contains(QStringLiteral("include_betas")));
        QVERIFY(manager.exportGlobal(settings, CommandsData()).contains(QStringLiteral("auto_check")));
        settings.updates.includeBetas = true;
        const QString exported = manager.exportGlobal(settings, CommandsData());
        QVERIFY(exported.contains(QStringLiteral("include_betas")));
        QVERIFY(!exported.contains(QStringLiteral("skipped_version")));
    }
};

QTEST_GUILESS_MAIN(TestUpdateModel)
#include "test_update_model.moc"
