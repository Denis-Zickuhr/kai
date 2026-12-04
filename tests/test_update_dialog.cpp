#include <QtTest>

#include <QCryptographicHash>
#include <QFile>
#include <QSignalSpy>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>

#include "engine/store-signature.h"
#include "fake-update-server.h"
#include "ui/features/updates/update-dialog.h"
#include "utils/translation-manager.h"

using namespace kai;

class TestUpdateDialog : public QObject {
    Q_OBJECT

    QTemporaryDir m_dir;

    ui::UpdateDialog::Context context(const FakeUpdateServer &server, const QString &current) const
    {
        ui::UpdateDialog::Context c;
        c.checker.releasesUrl = server.url();
        c.checker.userAgent = QStringLiteral("Kai/test");
        c.checker.allowUrl = [](const QUrl &) { return true; };
        c.currentVersion = current;
        c.stateFile = m_dir.filePath(QStringLiteral("update-state.json"));
        return c;
    }

    static QByteArray releases()
    {
        QFile file(QStringLiteral("tests/fixtures/updates/releases.json"));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }

private slots:
    // "Instalar" baixa, confere e só então oferece fechar o Kai; nada é executado antes do segundo clique.
    void installerFlowNeedsTwoClicks()
    {
        const QByteArray payload(4096, 'x');
        FakeUpdateServer sums, file, server, signature;
        const QByteArray list =
            QCryptographicHash::hash(payload, QCryptographicHash::Sha256).toHex() + "  kai-2.0.0-setup.exe\n";
        const auto key = engine::store_signature::generateKeyPair();
        sums.response = FakeUpdateServer::reply("200 OK", list);
        signature.response = FakeUpdateServer::reply("200 OK", engine::store_signature::sign(list, key.secretKey));
        file.response = FakeUpdateServer::reply("200 OK", payload);
        server.response = FakeUpdateServer::reply("200 OK",
            "[{\"tag_name\":\"v2.0.0\",\"assets\":["
            "{\"name\":\"SHA256SUMS\",\"browser_download_url\":\"" + sums.url().toEncoded() + "\"},"
            "{\"name\":\"SHA256SUMS.sig\",\"browser_download_url\":\"" + signature.url().toEncoded() + "\"},"
            "{\"name\":\"kai-2.0.0-setup.exe\",\"size\":4096,\"browser_download_url\":\"" + file.url().toEncoded()
            + "\"}]}]");
        auto c = context(server, QStringLiteral("1.0.0"));
        c.installKind = core::InstallKind::WindowsInstaller;
        c.downloadRoot = m_dir.filePath(QStringLiteral("updates"));
        c.publicKey = key.publicKey;
        QString started;
        c.startInstaller = [&started](const QString &path) {
            started = path;
            return true;
        };
        ui::UpdateDialog dialog(c);
        QSignalSpy quit(&dialog, &ui::UpdateDialog::quitRequested);
        dialog.show();
        auto *install = dialog.findChild<QPushButton *>(QStringLiteral("updateInstallButton"));
        auto *proceed = dialog.findChild<QPushButton *>(QStringLiteral("updateContinueButton"));
        QTRY_VERIFY(install->isVisible());
        install->click();
        QTRY_VERIFY(proceed->isVisible());
        QVERIFY(started.isEmpty());
        proceed->click();
        QVERIFY(started.endsWith(QStringLiteral("2.0.0/kai-2.0.0-setup.exe")));
        QCOMPARE(quit.size(), 1);
    }

    // Falha de rede no meio do download deixa tentar de novo.
    void aFailedDownloadOffersToTryAgain()
    {
        const QByteArray payload(4096, 'x');
        FakeUpdateServer sums, file, server, signature;
        const QByteArray list = QByteArray(64, 'a') + "  kai-2.0.0-setup.exe\n";
        const auto key = engine::store_signature::generateKeyPair();
        sums.response = FakeUpdateServer::reply("200 OK", list);
        signature.response = FakeUpdateServer::reply("200 OK", engine::store_signature::sign(list, key.secretKey));
        file.response = FakeUpdateServer::reply("500 Oops", "x");
        server.response = FakeUpdateServer::reply("200 OK",
            "[{\"tag_name\":\"v2.0.0\",\"assets\":["
            "{\"name\":\"SHA256SUMS\",\"browser_download_url\":\"" + sums.url().toEncoded() + "\"},"
            "{\"name\":\"SHA256SUMS.sig\",\"browser_download_url\":\"" + signature.url().toEncoded() + "\"},"
            "{\"name\":\"kai-2.0.0-setup.exe\",\"size\":4096,\"browser_download_url\":\"" + file.url().toEncoded()
            + "\"}]}]");
        auto c = context(server, QStringLiteral("1.0.0"));
        c.installKind = core::InstallKind::WindowsInstaller;
        c.downloadRoot = m_dir.filePath(QStringLiteral("updates"));
        c.publicKey = key.publicKey;
        ui::UpdateDialog dialog(c);
        dialog.show();
        auto *install = dialog.findChild<QPushButton *>(QStringLiteral("updateInstallButton"));
        QTRY_VERIFY(install->isVisible());
        install->click();
        auto *detail = dialog.findChild<QLabel *>(QStringLiteral("updateDetail"));
        QTRY_COMPARE(detail->text(), utils::tr(QStringLiteral("updates.install.error.network")));
        QVERIFY(install->isVisible());
        QVERIFY(!dialog.findChild<QPushButton *>(QStringLiteral("updateContinueButton"))->isVisible());
    }

    void sourceBuildsOnlyGetTheReleasePage()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases());
        ui::UpdateDialog dialog(context(server, QStringLiteral("1.0.0")));
        dialog.show();
        QTRY_VERIFY(dialog.findChild<QPushButton *>(QStringLiteral("updatePageButton"))->isVisible());
        QTest::qWait(50);
        QVERIFY(!dialog.findChild<QPushButton *>(QStringLiteral("updateInstallButton"))->isVisible());
    }

    void initTestCase() { utils::TranslationManager::instance().loadLanguage(QStringLiteral("en")); }
    void init() { QFile::remove(m_dir.filePath(QStringLiteral("update-state.json"))); }

    void showsTheNewVersionAndSkipsIt()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("200 OK", releases());
        ui::UpdateDialog dialog(context(server, QStringLiteral("1.0.0")));
        dialog.show();
        auto *status = dialog.findChild<QLabel *>(QStringLiteral("updateStatus"));
        QTRY_COMPARE(status->text(), utils::tr(QStringLiteral("updates.available")).arg(QStringLiteral("1.1.0")));
        auto *notes = dialog.findChild<QTextBrowser *>(QStringLiteral("updateNotes"));
        QVERIFY(notes->toPlainText().contains(QStringLiteral("Stable notes")));
        auto *skip = dialog.findChild<QPushButton *>(QStringLiteral("updateSkipButton"));
        QVERIFY(skip->isVisible());
        skip->click();
        QCOMPARE(core::loadUpdateState(m_dir.filePath(QStringLiteral("update-state.json"))).skippedVersion,
                 QStringLiteral("1.1.0"));

        ui::UpdateDialog again(context(server, QStringLiteral("1.0.0")));
        auto *againStatus = again.findChild<QLabel *>(QStringLiteral("updateStatus"));
        QTRY_COMPARE(againStatus->text(),
                     utils::tr(QStringLiteral("updates.up_to_date")).arg(QStringLiteral("1.0.0")));
    }

    void offersRetryOnFailure()
    {
        FakeUpdateServer server;
        server.response = FakeUpdateServer::reply("500 Oops", "x");
        ui::UpdateDialog dialog(context(server, QStringLiteral("1.0.0")));
        dialog.show();
        auto *retry = dialog.findChild<QPushButton *>(QStringLiteral("updateRetryButton"));
        QTRY_VERIFY(retry->isVisible());
        QVERIFY(!dialog.findChild<QPushButton *>(QStringLiteral("updatePageButton"))->isVisible());
        QCOMPARE(core::loadUpdateState(m_dir.filePath(QStringLiteral("update-state.json"))).lastResult,
                 QStringLiteral("error:network"));
    }
};

QTEST_MAIN(TestUpdateDialog)
#include "test_update_dialog.moc"
