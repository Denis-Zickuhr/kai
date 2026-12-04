#include <QtTest>

#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QTemporaryDir>

#include <optional>

#include "engine/screenshot/portal-capture-backend.h"
#include "engine/screenshot/portal-response.h"

using namespace kai;

// Um xdg-desktop-portal de mentira: devolve o handle e emite Response com a imagem preparada.
class FakePortal : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.portal.Screenshot")

public:
    QDBusConnection bus{QDBusConnection::connectToBus(QDBusConnection::SessionBus, QStringLiteral("fakeportal"))};
    uint response = 0;
    QString uri;

public slots:
    QDBusObjectPath Screenshot(const QString &, const QVariantMap &options)
    {
        QString sender = message().service().mid(1);
        sender.replace(QLatin1Char('.'), QLatin1Char('_'));
        const QString path = QStringLiteral("/org/freedesktop/portal/desktop/request/%1/%2")
                                 .arg(sender, options.value(QStringLiteral("handle_token")).toString());
        QTimer::singleShot(20, this, [this, path]() {
            QDBusMessage signal = QDBusMessage::createSignal(path, QStringLiteral("org.freedesktop.portal.Request"),
                                                             QStringLiteral("Response"));
            signal << response << QVariantMap{{QStringLiteral("uri"), uri}};
            bus.send(signal);
        });
        return QDBusObjectPath(path);
    }
};

class TestPortalCapture : public QObject {
    Q_OBJECT

private slots:
    void responsesAreParsed()
    {
        const QVariantMap ok{{QStringLiteral("uri"), QStringLiteral("file:///tmp/a%20b.png")}};
        QCOMPARE(engine::parsePortalResponse(0, ok).path, QStringLiteral("/tmp/a b.png"));
        QVERIFY(engine::parsePortalResponse(0, ok).reasonKey.isEmpty());
        QCOMPARE(engine::parsePortalResponse(1, ok).reasonKey, QStringLiteral("screenshot.error.cancelled"));
        QCOMPARE(engine::parsePortalResponse(2, ok).reasonKey, QStringLiteral("screenshot.error.grab_failed"));
        QVERIFY(!engine::parsePortalResponse(0, {}).reasonKey.isEmpty());
        QVERIFY(!engine::parsePortalResponse(0, {{QStringLiteral("uri"), QStringLiteral("http://x/y")}}).reasonKey.isEmpty());
    }

    void theDesktopImageIsSlicedPerScreen()
    {
        QImage desktop(600, 300, QImage::Format_RGB32);
        desktop.fill(Qt::red);
        core::ScreenInfo left, right;
        left.logicalGeometry = QRect(0, 0, 200, 150);
        right.logicalGeometry = QRect(200, 0, 100, 150);
        const engine::CaptureResult result = engine::sliceDesktopImage(desktop, {left, right});
        QCOMPARE(result.screens.size(), 2);
        QCOMPARE(result.screens.at(0).image.size(), QSize(400, 300));
        QCOMPARE(result.screens.at(1).image.size(), QSize(200, 300));
        QCOMPARE(result.layout().canvas(), QRect(0, 0, 600, 300));
        QCOMPARE(result.layout().physicalRect(1), QRect(400, 0, 200, 300));
    }

    void theBackendTalksToThePortalAndDeletesTheTemporaryFile()
    {
        FakePortal portal;
        QVERIFY2(portal.bus.isConnected(), "run under dbus-run-session");
        QVERIFY(portal.bus.registerService(QStringLiteral("org.freedesktop.portal.Desktop")));
        QVERIFY(portal.bus.registerObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal,
                                          QDBusConnection::ExportAllSlots));
        QTemporaryDir dir;
        const QString shot = dir.filePath(QStringLiteral("shot.png"));
        QImage image(64, 48, QImage::Format_RGB32);
        image.fill(Qt::green);
        QVERIFY(image.save(shot));
        portal.uri = QUrl::fromLocalFile(shot).toString();

        engine::PortalCaptureBackend backend;
        std::optional<engine::CaptureResult> result;
        QString reason;
        connect(&backend, &engine::CaptureBackend::captured, this,
                [&](const engine::CaptureResult &r) { result = r; });
        connect(&backend, &engine::CaptureBackend::failed, this, [&](const QString &key) { reason = key; });
        backend.capture({});
        QTRY_VERIFY(result.has_value() || !reason.isEmpty());
        QVERIFY2(result.has_value(), qPrintable(reason));
        QVERIFY(!result->screens.isEmpty());
        QVERIFY(!QFile::exists(shot));

        portal.response = 1;
        reason.clear();
        backend.capture({});
        QTRY_COMPARE(reason, QStringLiteral("screenshot.error.cancelled"));

        portal.bus.unregisterService(QStringLiteral("org.freedesktop.portal.Desktop"));
        reason.clear();
        backend.setTimeoutMs(3000);
        backend.capture({});
        QTRY_COMPARE(reason, QStringLiteral("screenshot.error.portal_unavailable"));
    }
};

QTEST_MAIN(TestPortalCapture)
#include "test_portal_capture.moc"
