#include <QtTest>

#include <QFile>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextBrowser>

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
