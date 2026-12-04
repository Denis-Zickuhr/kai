#include <QtTest>

#include <QFile>
#include <QImage>
#include <QProcessEnvironment>
#include <QTemporaryDir>

#include "cli/cli-screenshot-verb.h"
#include "core/capture-selection.h"
#include "core/cli-reserved-verbs.h"
#include "core/config-manager.h"
#include "core/screenshot-filename.h"
#include "core/screenshot-history.h"
#include "core/screenshot-settings.h"
#include "core/virtual-desktop-layout.h"
#include "engine/screenshot/fake-capture-backend.h"
#include "engine/screenshot/image-export-job.h"
#include "engine/screenshot/session-detect.h"

using namespace kai;

namespace {

core::ScreenInfo screen(int x, int y, int w, int h, double dpr = 1.0)
{
    core::ScreenInfo s;
    s.logicalGeometry = QRect(x, y, w, h);
    s.devicePixelRatio = dpr;
    s.physicalSize = QSize(qRound(w * dpr), qRound(h * dpr));
    return s;
}

} // namespace

class TestScreenshotCore : public QObject {
    Q_OBJECT

private slots:
    void settingsClampAndRoundTrip()
    {
        QCOMPARE(core::ScreenshotSettings().hotkeys.size(), 0); // nenhum atalho vem ligado
        QCOMPARE(core::ScreenshotSettings().primaryAction, QStringLiteral("save"));
        core::ScreenshotSettings s;
        s.thickness = 500;
        s.jpgQuality = 0;
        s.format = QStringLiteral("bmp");
        s.color = QStringLiteral("red-ish");
        s.hotkeys.insert(QStringLiteral("full"), QStringLiteral("Ctrl+Print"));
        const core::ScreenshotSettings back = core::ScreenshotSettings::fromJson(s.toJson());
        QCOMPARE(back.thickness, 40);
        QCOMPARE(back.jpgQuality, 1);
        QCOMPARE(back.format, QStringLiteral("png"));
        QCOMPARE(back.color, core::ScreenshotSettings().color);
        QCOMPARE(back.hotkeys.value(QStringLiteral("full")), QStringLiteral("Ctrl+Print"));
        QCOMPARE(core::ScreenshotSettings::fromJson(QJsonObject{{"thickness", "x"}}), core::ScreenshotSettings());
    }

    void settingsPersistAndExportWithoutTheFolder()
    {
        QTemporaryDir config;
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        core::ConfigManager manager;
        core::SettingsData data = manager.loadSettings();
        data.screenshot.saveDir = QStringLiteral("/home/me/Pictures");
        data.screenshot.format = QStringLiteral("jpg");
        QVERIFY(manager.saveSettings(data));
        QCOMPARE(manager.loadSettings().screenshot, data.screenshot);
        const QString exported = manager.exportGlobal(data, core::CommandsData());
        QVERIFY(exported.contains(QStringLiteral("\"screenshot\"")));
        QVERIFY(!exported.contains(QStringLiteral("save_dir")));
    }

    void filenameTokens()
    {
        const QDateTime when(QDate(2026, 3, 7), QTime(14, 5, 9));
        core::ScreenshotFilenameContext c;
        c.mode = QStringLiteral("all");
        c.screen = QStringLiteral("\\\\.\\DISPLAY1");
        c.width = 800;
        c.height = 600;
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("%Y-%y-%m-%d_%H%M%S %j %a %b %p %%"), when, c),
                 QStringLiteral("2026-26-03-07_140509 066 Sat Mar PM %"));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("{mode}-{w}x{h}"), when, c), QStringLiteral("all-800x600"));
        QVERIFY(!core::expandScreenshotFilename(QStringLiteral("{screen}"), when, c).contains(QLatin1Char('\\')));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("%Y/%m/x"), when, c), QStringLiteral("2026/03/x"));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("../../etc/pass"), when, c), QStringLiteral("etc/pass"));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("/abs"), when, c), QStringLiteral("abs"));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("a<b>:c|d?*"), when, c), QStringLiteral("a_b__c_d__"));
        QCOMPARE(core::expandScreenshotFilename(QStringLiteral("CON"), when, c), QStringLiteral("_CON"));
        QVERIFY(core::expandScreenshotFilename(QStringLiteral(".."), when, c).startsWith(QStringLiteral("screenshot-2026")));
        const QStringList taken{QStringLiteral("/d/a.png"), QStringLiteral("/d/a_2.png")};
        QCOMPARE(core::uniqueScreenshotPath(QStringLiteral("/d/a"), QStringLiteral("png"),
                                            [&taken](const QString &p) { return taken.contains(p); }),
                 QStringLiteral("/d/a_3.png"));
    }

    void layoutHandlesNegativeOriginsHolesAndMixedScale()
    {
        // Monitor à esquerda e menor: canvas normalizado em (0,0), com um buraco.
        const core::VirtualDesktopLayout left({screen(0, 0, 1920, 1080), screen(-1280, 0, 1280, 720)});
        QCOMPARE(left.canvas(), QRect(0, 0, 3200, 1080));
        QCOMPARE(left.physicalRect(1), QRect(0, 0, 1280, 720));
        QCOMPARE(left.physicalRect(0), QRect(1280, 0, 1920, 1080));
        QCOMPARE(left.offset(), QPoint(-1280, 0));
        QCOMPARE(left.screenAt(QPoint(10, 900)), -1);
        QCOMPARE(left.screenAt(QPoint(1280, 0)), 0);

        // DPR misto, convenção "origem não escalada" (Qt 6 com fator por tela).
        const core::VirtualDesktopLayout unscaled({screen(0, 0, 1280, 720, 1.5), screen(1920, 0, 1920, 1080, 1.0)});
        QCOMPARE(unscaled.originConvention(), QStringLiteral("unscaled"));
        QCOMPARE(unscaled.physicalRect(0), QRect(0, 0, 1920, 1080));
        QCOMPARE(unscaled.physicalRect(1), QRect(1920, 0, 1920, 1080));
        // E a outra: origens lógicas que só fecham quando multiplicadas.
        const core::VirtualDesktopLayout scaled({screen(0, 0, 960, 540, 2.0), screen(960, 0, 960, 540, 2.0)});
        QCOMPARE(scaled.originConvention(), QStringLiteral("scaled"));
        QCOMPARE(scaled.physicalRect(1), QRect(1920, 0, 1920, 1080));

        // Origem nativa (Windows) manda.
        core::ScreenInfo a = screen(0, 0, 1280, 720, 1.5), b = screen(1280, 0, 1920, 1080);
        a.nativeOrigin = QPoint(0, 0);
        b.nativeOrigin = QPoint(1920, 100);
        const core::VirtualDesktopLayout native({a, b});
        QCOMPARE(native.originConvention(), QStringLiteral("native"));
        QCOMPARE(native.physicalRect(1), QRect(1920, 100, 1920, 1080));

        // Ida e volta sem erro.
        const QPointF point(17, 23);
        QCOMPARE(unscaled.canvasToLocal(0, unscaled.localToCanvas(0, point)), point);
        QCOMPARE(unscaled.localToCanvas(0, QPointF(100, 0)), QPointF(150, 0));
    }

    void selectionHandlesBoundsAndKeys()
    {
        using H = core::CaptureSelection::Handle;
        core::CaptureSelection s(QRect(0, 0, 100, 80));
        s.press(QPoint(10, 10), 3);
        s.release();
        QVERIFY(s.isEmpty()); // clique sem arrasto
        s.press(QPoint(10, 10), 3);
        s.drag(QPoint(50, 40));
        s.release();
        QCOMPARE(s.rect(), QRect(10, 10, 40, 30));
        QCOMPARE(s.hitTest(QPoint(10, 10), 3), H::TopLeft);
        QCOMPARE(s.hitTest(QPoint(50, 25), 3), H::Right);
        QCOMPARE(s.hitTest(QPoint(30, 25), 3), H::Inside);
        QCOMPARE(s.hitTest(QPoint(90, 70), 3), H::None);
        // Redimensionar passando do lado oposto inverte sem quebrar.
        s.press(QPoint(50, 25), 3);
        s.drag(QPoint(2, 25));
        s.release();
        QCOMPARE(s.rect(), QRect(2, 10, 8, 30));
        // Mover e crescer não saem do canvas.
        s.move(-100, 1000);
        QCOMPARE(s.rect(), QRect(0, 50, 8, 30));
        s.resize(1000, 1000);
        QCOMPARE(s.rect(), QRect(0, 50, 100, 30));
        s.clear();
        s.press(QPoint(10, 10), 3);
        s.drag(QPoint(40, 20), true); // Shift = quadrado
        QCOMPARE(s.rect(), QRect(10, 10, 30, 30));
    }

    void sessionDetection()
    {
        using engine::SessionKind;
        const auto detect = [](std::initializer_list<std::pair<const char *, const char *>> vars,
                               const QString &platform, bool wslg = false) {
            QProcessEnvironment env;
            for (const auto &v : vars) env.insert(QString::fromLatin1(v.first), QString::fromLatin1(v.second));
            return engine::detectSession(env, platform, wslg);
        };
        QCOMPARE(detect({{"DISPLAY", ":0"}}, QStringLiteral("xcb")), SessionKind::X11);
        // O Kai força xcb em Wayland: a SESSÃO é que decide.
        QCOMPARE(detect({{"WAYLAND_DISPLAY", "wayland-0"}, {"DISPLAY", ":0"}}, QStringLiteral("xcb")), SessionKind::Wayland);
        QCOMPARE(detect({{"XDG_SESSION_TYPE", "wayland"}}, QStringLiteral("xcb")), SessionKind::Wayland);
        QCOMPARE(detect({{"WSL_DISTRO_NAME", "Ubuntu"}, {"WAYLAND_DISPLAY", "wayland-0"}}, QStringLiteral("xcb"), true),
                 SessionKind::Wslg);
        QCOMPARE(detect({}, QStringLiteral("windows")), SessionKind::Windows);
        QCOMPARE(detect({}, QStringLiteral("offscreen")), SessionKind::Offscreen);
        QVERIFY(engine::captureHotkeysAvailable(SessionKind::X11));
        QVERIFY(!engine::captureHotkeysAvailable(SessionKind::Wayland));
        QVERIFY(!engine::captureHotkeysAvailable(SessionKind::Wslg));
    }

    void exportComposesCropsAndNumbersFiles()
    {
        const engine::CaptureResult screens = engine::FakeCaptureBackend::fromEnvironment(
            QString(), QStringLiteral("0,0,40x30@1;40,0,20x20@1"));
        QCOMPARE(screens.screens.size(), 2);
        QTemporaryDir dir;
        engine::ImageExportRequest job;
        job.capture = screens;
        job.directory = dir.path();
        job.baseName = QStringLiteral("sub/shot");
        const engine::ImageExportResult all = engine::exportImage(job);
        QVERIFY2(all.error.isEmpty(), qPrintable(all.error));
        QCOMPARE(all.image.size(), QSize(60, 30));
        QCOMPARE(qAlpha(all.image.pixel(50, 25)), 0); // buraco transparente no PNG
        QCOMPARE(all.path, dir.filePath(QStringLiteral("sub/shot.png")));
        QCOMPARE(engine::exportImage(job).path, dir.filePath(QStringLiteral("sub/shot_2.png")));

        job.format = QStringLiteral("jpg");
        job.selection = QRect(35, 0, 10, 30);
        const engine::ImageExportResult crop = engine::exportImage(job);
        QCOMPARE(crop.image.size(), QSize(10, 30));
        const QImage jpg = QImage::fromData(crop.encoded);
        QVERIFY(qGray(jpg.pixel(9, 29)) < 10); // buraco preto no JPG
        QVERIFY(crop.png.startsWith("\x89PNG"));

        // Pasta que não dá para criar vira erro, não crash.
        QFile blocker(dir.filePath(QStringLiteral("file")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        job.directory = dir.filePath(QStringLiteral("file"));
        QCOMPARE(engine::exportImage(job).error, QStringLiteral("screenshot.error.save_failed"));

        // Assíncrono: volta antes de gravar e entrega na thread de quem pediu.
        job.directory = dir.path();
        QObject context;
        QString path;
        QThread *thread = nullptr;
        engine::exportImageAsync(job, &context, [&](const engine::ImageExportResult &r) {
            path = r.path;
            thread = QThread::currentThread();
        });
        QVERIFY(path.isEmpty());
        QTRY_VERIFY(!path.isEmpty());
        QCOMPARE(thread, QThread::currentThread());
    }

    void historyKeepsTheNewestAndSurvivesCorruption()
    {
        QTemporaryDir dir;
        const QString file = core::screenshotHistoryPath(dir.path());
        for (int i = 0; i < 3; ++i) {
            core::ScreenshotRecord r;
            r.path = QString::number(i);
            QVERIFY(core::addScreenshotRecord(file, r, 2));
        }
        const auto records = core::loadScreenshotHistory(file);
        QCOMPARE(records.size(), 2);
        QCOMPARE(records.first().path, QStringLiteral("2"));
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{oops");
        f.close();
        QVERIFY(core::loadScreenshotHistory(file).isEmpty());
    }

    void cliArguments()
    {
        const auto parse = [](const char *line) {
            return cli::parseScreenshotArgs(QString::fromLatin1(line).split(QLatin1Char(' '), Qt::SkipEmptyParts));
        };
        QCOMPARE(parse("").kind, QStringLiteral("gui"));
        QCOMPARE(parse("gui --all").mode, QStringLiteral("all"));
        QVERIFY(!parse("gui --all --current").error.isEmpty());
        QCOMPARE(parse("screen --screen 2 --delay=3 -c").screen, QStringLiteral("2"));
        QCOMPARE(parse("screen --screen 2 --delay=3 -c").delaySec, 3);
        QCOMPARE(parse("full --path out.jpg --format jpg").format, QStringLiteral("jpg"));
        QVERIFY(parse("full --raw").error.isEmpty());
        QVERIFY(!parse("full --raw --format jpg").error.isEmpty());
        QVERIFY(!parse("full --delay x").error.isEmpty());
        QVERIFY(!parse("edit a.png").error.isEmpty()); // não existe: o Kai não é editor de imagem
        QVERIFY(parse("last --json").json);
        QVERIFY(core::reservedCliVerbs().contains(QStringLiteral("screenshot")));
        QVERIFY(!core::reservedCliVerbs().contains(QStringLiteral("shot")));
    }
};

QTEST_GUILESS_MAIN(TestScreenshotCore)
#include "test_screenshot_core.moc"
