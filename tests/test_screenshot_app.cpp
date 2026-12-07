#include <QPlainTextEdit>
#include <QDialog>
#include <QtTest>

#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QGuiApplication>
#include <QJsonObject>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QSignalSpy>
#include <QSpinBox>
#include <QTemporaryDir>

#include "core/config-manager.h"
#include "engine/screenshot/annotation-renderer.h"
#include "engine/screenshot/fake-capture-backend.h"
#include "engine/screenshot/text-recognizer.h"
#include "ui/features/screenshot/capture-toolbar.h"
#include "ui/features/screenshot/capture-overlay.h"
#include "ui/features/screenshot/capture-session.h"
#include "ui/features/screenshot/pin-window.h"
#include "ui/features/screenshot/stamps.h"
#include "ui/shared/shortcut-capture-field.h"
#include "ui/features/screenshot/screenshot-controller.h"
#include "ui/features/settings/tabs/screenshot-tab.h"
#include "ui/main-window.h"
#include "ui/shared/global-hotkey-registry.h"
#include "ui/shared/tray-menu.h"

using namespace kai;
using ui::GlobalHotkeyRegistry;

namespace {

// Registrar falso: guarda o que está ativo; "Ctrl+Alt+U" está ocupada pelo sistema.
struct Keys {
    QStringList active;

    struct Handle : GlobalHotkeyRegistry::Handle {
        Keys *keys;
        QString sequence;
        ~Handle() override { keys->active.removeOne(sequence); }
    };

    GlobalHotkeyRegistry::Registrar registrar()
    {
        return [this](const QKeySequence &sequence, QObject *, const std::function<void()> &)
                   -> std::unique_ptr<GlobalHotkeyRegistry::Handle> {
            if (sequence.toString() == QLatin1String("Ctrl+Alt+U")) return nullptr;
            auto handle = std::make_unique<Handle>();
            handle->keys = this;
            handle->sequence = sequence.toString();
            active << handle->sequence;
            return handle;
        };
    }
};

} // namespace

class TestScreenshotApp : public QObject {
    Q_OBJECT

private slots:
    void registryReRegistersOnlyWhatChanged()
    {
        Keys keys;
        GlobalHotkeyRegistry registry;
        registry.setRegistrar(keys.registrar());
        registry.setSupported([](const QString &id) { return id != QLatin1String("screenshot.screen"); });
        using S = GlobalHotkeyRegistry::Status;
        registry.apply({{QStringLiteral("app.toggle"), QStringLiteral("Ctrl+Shift+B")},
                        {QStringLiteral("screenshot.full"), QStringLiteral("Ctrl+Alt+U")},
                        {QStringLiteral("screenshot.screen"), QStringLiteral("Print")},
                        {QStringLiteral("screenshot.gui"), QString()},
                        {QStringLiteral("screenshot.gui_all"), QStringLiteral("Ctrl+K")},
                        {QStringLiteral("screenshot.gui_current"), QStringLiteral("Ctrl+K")}});
        QCOMPARE(registry.status(QStringLiteral("app.toggle")), S::Registered);
        QCOMPARE(registry.status(QStringLiteral("screenshot.full")), S::InUse);
        QCOMPARE(registry.status(QStringLiteral("screenshot.screen")), S::Unsupported);
        QCOMPARE(registry.status(QStringLiteral("screenshot.gui")), S::Unbound);
        QCOMPARE(registry.status(QStringLiteral("screenshot.gui_all")), S::DuplicateInKai);
        QCOMPARE(registry.status(QStringLiteral("screenshot.gui_current")), S::DuplicateInKai);
        QCOMPARE(keys.active, QStringList{QStringLiteral("Ctrl+Shift+B")});

        registry.apply({{QStringLiteral("app.toggle"), QStringLiteral("Ctrl+Alt+K")}});
        QCOMPARE(keys.active, QStringList{QStringLiteral("Ctrl+Alt+K")});
    }

    // Salvar as configurações re-registra os atalhos (de mostrar/ocultar e de captura) sem reiniciar.
    void changingTheToggleShortcutAppliesWithoutRestart()
    {
        QTemporaryDir config;
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        Keys keys; // antes da janela: os registros dela apontam para cá até ela morrer
        ui::MainWindow window;
        window.hotkeys()->setSupported({});
        window.hotkeys()->setRegistrar(keys.registrar());
        window.applyGlobalHotkeys();
        QCOMPARE(keys.active, QStringList{QStringLiteral("Ctrl+Shift+B")});
        core::SettingsData settings = core::ConfigManager().loadSettings();
        settings.globalHotkey = QStringLiteral("Ctrl+Alt+K");
        QString error;
        QVERIFY2(window.applySettingsFromAgent(settings, error), qPrintable(error));
        QCOMPARE(keys.active, QStringList{QStringLiteral("Ctrl+Alt+K")});
        QVERIFY(window.globalHotkeyRegistered());
    }

    void controllerCapturesAsksTheFolderOnceAndSaves()
    {
        QTemporaryDir pictures;
        core::ScreenshotSettings settings;
        int asked = 0;
        QByteArray copied;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        host.saveSettings = [&settings](const core::ScreenshotSettings &s) { settings = s; };
        host.pickDirectory = [&]() {
            ++asked;
            return pictures.path();
        };
        host.copyToClipboard = [&copied](const QByteArray &png, const QString &) { copied = png; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(engine::FakeCaptureBackend::fromEnvironment(
                QString(), QStringLiteral("0,0,64x48@1;64,0,32x32@1")));
        });
        const auto run = [&controller](const QJsonObject &request) {
            std::optional<ui::ScreenshotOutcome> out;
            controller.start(ui::ScreenshotRequest::fromJson(request),
                             [&out](const ui::ScreenshotOutcome &o) { out = o; });
            for (int i = 0; i < 300 && !out; ++i) QTest::qWait(10);
            return out.value_or(ui::ScreenshotOutcome{ui::ScreenshotOutcome::Usage, {}, {}, {}});
        };
        const auto first = run({{"kind", "full"}});
        QCOMPARE(first.code, ui::ScreenshotOutcome::Ok);
        QCOMPARE(QImage(first.path).size(), QSize(96, 48));
        QCOMPARE(run({{"kind", "full"}}).code, ui::ScreenshotOutcome::Ok);
        QCOMPARE(asked, 1);
        QCOMPARE(settings.saveDir, pictures.path());

        const auto raw = run({{"kind", "full"}, {"raw", true}});
        QVERIFY(raw.path.isEmpty());
        QVERIFY(QFile::exists(raw.rawPath));
#ifndef Q_OS_WIN
        QVERIFY(!(QFile::permissions(raw.rawPath) & (QFile::ReadOther | QFile::ReadGroup)));
#endif
        QFile::remove(raw.rawPath);
        const auto clip = run({{"kind", "screen"}, {"clipboard", true}});
        QVERIFY(clip.path.isEmpty());
        QVERIFY(copied.startsWith("\x89PNG"));

        settings.saveDir.clear();
        host.pickDirectory = []() { return QString(); };
        ui::ScreenshotController cancelling(host);
        cancelling.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QString()));
        });
        std::optional<ui::ScreenshotOutcome> cancelled;
        cancelling.start(ui::ScreenshotRequest::fromJson({{"kind", "full"}}),
                         [&cancelled](const ui::ScreenshotOutcome &o) { cancelled = o; });
        QTRY_VERIFY(cancelled.has_value());
        QCOMPARE(cancelled->code, ui::ScreenshotOutcome::Cancelled);

        settings.enabled = false;
        QCOMPARE(run({{"kind", "full"}}).code, ui::ScreenshotOutcome::Unavailable);
    }

    // Região: arrastar cria a seleção em pixels físicos; Enter salva o recorte; Esc cancela.
    void theOverlaySelectsAndSaves()
    {
        QTemporaryDir pictures;
        core::ScreenshotSettings settings;
        settings.saveDir = pictures.path();
        QByteArray copied;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        host.saveSettings = [&settings](const core::ScreenshotSettings &s) { settings = s; };
        host.copyToClipboard = [&copied](const QByteArray &png, const QString &) { copied = png; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(engine::FakeCaptureBackend::fromEnvironment(
                QString(), QStringLiteral("0,0,400x300@1;400,0,200x150@2")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        const auto done = [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; };

        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}, {"mode", "all"}}), done);
        QTRY_COMPARE(controller.overlays().size(), 2);
        ui::CaptureOverlay *first = controller.overlays().first();
        QCOMPARE(first->objectName(), QStringLiteral("captureOverlay"));
        QTest::mousePress(first, Qt::LeftButton, Qt::NoModifier, QPoint(10, 20));
        QTest::mouseMove(first, QPoint(110, 70));
        QTest::mouseRelease(first, Qt::LeftButton, Qt::NoModifier, QPoint(110, 70));
        QCOMPARE(controller.session()->selection().rect(), QRect(10, 20, 100, 50));
        QTest::keyClick(first, Qt::Key_Right);
        QTest::keyClick(first, Qt::Key_Down, Qt::ShiftModifier);
        QCOMPARE(controller.session()->selection().rect(), QRect(11, 20, 100, 51));
        QVERIFY(!first->grab().isNull());
        // A segunda tela (DPR 2) mapeia lógico -> físico do canvas.
        ui::CaptureOverlay *second = controller.overlays().at(1);
        QTest::mousePress(second, Qt::LeftButton, Qt::NoModifier, QPoint(50, 60));
        QTest::mouseMove(second, QPoint(100, 100));
        QTest::mouseRelease(second, Qt::LeftButton, Qt::NoModifier, QPoint(100, 100));
        QCOMPARE(controller.session()->selection().rect(), QRect(500, 120, 100, 80));
        QTest::keyClick(second, Qt::Key_Return);
        QTRY_VERIFY(outcome.has_value());
        QCOMPARE(outcome->code, ui::ScreenshotOutcome::Ok);
        QCOMPARE(QImage(outcome->path).size(), QSize(100, 80));
        QVERIFY(controller.overlays().isEmpty());
        QVERIFY(copied.isEmpty()); // a ação principal padrão é salvar

        outcome.reset();
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}), done);
        QTRY_COMPARE(controller.overlays().size(), 1);
        QTest::keyClick(controller.overlays().first(), Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
        QCOMPARE(outcome->code, ui::ScreenshotOutcome::Cancelled);

        outcome.reset();
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}), done);
        QTRY_COMPARE(controller.overlays().size(), 1);
        QTest::keyClick(controller.overlays().first(), Qt::Key_C, Qt::ControlModifier);
        QTRY_VERIFY(outcome.has_value());
        QVERIFY(outcome->path.isEmpty());
        QCOMPARE(QImage::fromData(copied, "PNG").size(), QSize(400, 300)); // sem seleção: a tela inteira
    }

    // Falha ao salvar não perde a imagem: o overlay volta com a mensagem.
    void aFailedSaveKeepsTheOverlayOpen()
    {
        QTemporaryDir dir;
        QFile blocker(dir.filePath(QStringLiteral("file")));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        core::ScreenshotSettings settings;
        settings.saveDir = blocker.fileName();
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QString()));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 1);
        QTest::keyClick(controller.overlays().first(), Qt::Key_S, Qt::ControlModifier);
        QTest::qWait(500);
        QVERIFY(!outcome.has_value());
        QVERIFY(controller.overlays().first()->isVisible());
        QTest::keyClick(controller.overlays().first(), Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
    }

    // Anotação: a ferramenta desenha, desfazer/refazer funciona e o arquivo sai com o desenho.
    void annotationsAreDrawnUndoneAndExported()
    {
        QTemporaryDir pictures;
        core::ScreenshotSettings settings;
        settings.saveDir = pictures.path();
        settings.useThemeColor = false;
        settings.color = QStringLiteral("#ff0000");
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        host.configDir = pictures.filePath(QStringLiteral("config"));
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            QImage white(400, 300, QImage::Format_ARGB32_Premultiplied);
            white.fill(Qt::white);
            engine::CaptureResult capture = engine::FakeCaptureBackend::fromEnvironment(QString(), QString());
            capture.screens.first().image = white.scaled(capture.screens.first().image.size());
            return std::make_unique<engine::FakeCaptureBackend>(capture);
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 1);
        ui::CaptureOverlay *overlay = controller.overlays().first();
        ui::CaptureSession *session = controller.session();
        const auto drag = [overlay](QPoint from, QPoint to) {
            QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseMove(overlay, to);
            QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, to);
        };
        drag({10, 10}, {210, 160}); // seleção
        QTest::keyClick(overlay, Qt::Key_F);
        QCOMPARE(session->tool(), engine::AnnotationTool::FilledRect);
        drag({50, 50}, {90, 80});
        QCOMPARE(session->document().items().size(), 1);
        QCOMPARE(session->selection().rect(), QRect(10, 10, 200, 150)); // desenhar não mexe na seleção
        QTest::keyClick(overlay, Qt::Key_Z, Qt::ControlModifier);
        QVERIFY(session->document().items().isEmpty());
        QTest::keyClick(overlay, Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(session->document().items().size(), 1);
        // Texto: as letras vão para o item, não para os atalhos; Esc só descarta o texto.
        QTest::keyClick(overlay, Qt::Key_T);
        drag({120, 100}, {120, 100});
        auto *editor = overlay->findChild<QPlainTextEdit *>(QStringLiteral("captureTextEditor"));
        QVERIFY(editor);
        QTest::keyClicks(editor, QStringLiteral("pare"));
        QVERIFY(session->draft().has_value());
        QCOMPARE(session->draft()->text, QStringLiteral("pare"));
        QTest::keyClick(editor, Qt::Key_Escape);
        QVERIFY(!session->draft().has_value());
        QVERIFY(!outcome.has_value());
        QTest::keyClick(overlay, Qt::Key_N);
        drag({150, 120}, {150, 120});
        QCOMPARE(session->document().items().size(), 2);
        QTest::keyClick(overlay, Qt::Key_S, Qt::ControlModifier);
        QTRY_VERIFY(outcome.has_value());
        const QImage saved(outcome->path);
        QCOMPARE(saved.size(), QSize(200, 150));
        QCOMPARE(saved.pixelColor(60, 55), QColor(Qt::red)); // canvas (70,65) dentro do retângulo
        QCOMPARE(saved.pixelColor(10, 140), QColor(Qt::white));
    }

    // Imagem colada: entra no centro da seleção, a moldura define a proporção e o recorte, e arrasta/apaga.
    void pastedImageGetsFrameAndMoves()
    {
        QImage wide(200, 100, QImage::Format_ARGB32_Premultiplied);
        wide.fill(Qt::blue);
        // Moldura quadrada: a caixa vira 1:1 e a imagem cobre-a recortada (nada transparente dentro).
        const QRectF box = engine::framedBox(QRectF(0, 0, 100, 50), QStringLiteral("square"), wide.size());
        QCOMPARE(box, QRectF(0, -25, 100, 100));
        QCOMPARE(engine::frameAspect(QStringLiteral("original"), wide.size()), 2.0);

        engine::Annotation item;
        item.tool = engine::AnnotationTool::Image;
        item.image = wide;
        item.frame = QStringLiteral("circle");
        item.points = {QPointF(10, 10), QPointF(50, 50)};
        QImage out(60, 60, QImage::Format_ARGB32_Premultiplied);
        out.fill(Qt::white);
        QPainter painter(&out);
        engine::renderAnnotations(painter, {item}, {});
        painter.end();
        QCOMPARE(out.pixelColor(30, 30), QColor(Qt::blue));
        QCOMPARE(out.pixelColor(11, 11), QColor(Qt::white)); // quina fora do círculo

        core::ScreenshotSettings settings;
        ui::CaptureSession session(engine::FakeCaptureBackend::fromEnvironment(QString(), QString()), settings);
        QGuiApplication::clipboard()->setImage(wide);
        QVERIFY(session.pasteImage());
        QCOMPARE(session.document().items().size(), 1);
        QVERIFY(session.imageSelected());
        session.setImageFrame(QStringLiteral("9:16"));
        const QRectF framed = session.document().items().first().bounds();
        QVERIFY(qAbs(framed.width() / framed.height() - 9.0 / 16.0) < 0.01);
        const QPointF before = framed.center();
        session.moveSelectedTo(framed.topLeft() + QPointF(20, 5));
        session.commitDraft();
        QCOMPARE(session.document().items().first().bounds().center(), before + QPointF(20, 5));
        session.undo(); // mover
        session.undo(); // moldura
        session.undo(); // colar
        QVERIFY(session.document().items().isEmpty());
    }

    // Os efeitos usam os pixels originais da região.
    void effectsSampleTheCapturedPixels()
    {
        QImage base(40, 40, QImage::Format_ARGB32_Premultiplied);
        base.fill(Qt::black);
        QImage out = base;
        engine::Annotation invert;
        invert.tool = engine::AnnotationTool::Invert;
        invert.points = {QPointF(0, 0), QPointF(20, 20)};
        invert.color = Qt::red;
        QPainter painter(&out);
        engine::renderAnnotations(painter, {invert}, [&base](const QRect &r) { return base.copy(r); });
        painter.end();
        QCOMPARE(out.pixelColor(5, 5), QColor(Qt::white));
        QCOMPARE(out.pixelColor(30, 30), QColor(Qt::black));
    }

    // Sem posição do ponteiro (portal), modo "atual": o primeiro overlay que vê o mouse fica com a captura.
    void withoutAPointerTheScreenIsPickedByTheMouse()
    {
        struct Blind : engine::FakeCaptureBackend {
            using engine::FakeCaptureBackend::FakeCaptureBackend;
            bool pointerKnown() const override { return false; }
        };
        QTemporaryDir pictures;
        core::ScreenshotSettings settings;
        settings.saveDir = pictures.path();
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<Blind>(engine::FakeCaptureBackend::fromEnvironment(
                QString(), QStringLiteral("0,0,400x300@1;400,0,200x150@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}, {"mode", "current"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 2);
        ui::CaptureOverlay *second = controller.overlays().at(1);
        QTest::mouseMove(second, QPoint(20, 20));
        QTRY_VERIFY(!controller.overlays().first()->isVisible());
        QVERIFY(second->isVisible());
        QTest::keyClick(second, Qt::Key_Return);
        QTRY_VERIFY(outcome.has_value());
        QCOMPARE(QImage(outcome->path).size(), QSize(200, 150)); // a tela escolhida, não a primeira
    }

    // Carimbo por clique, fixar na tela e última seleção lembrada.
    void stampsPinsAndTheRememberedSelection()
    {
        QTemporaryDir dir;
        core::ScreenshotSettings settings;
        settings.saveDir = dir.path();
        settings.rememberSelection = true;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        host.configDir = dir.filePath(QStringLiteral("config"));
        auto controller = std::make_unique<ui::ScreenshotController>(host);
        controller->setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,400x300@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        const auto done = [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; };
        controller->start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}), done);
        QTRY_COMPARE(controller->overlays().size(), 1);
        ui::CaptureOverlay *overlay = controller->overlays().first();
        const auto drag = [overlay](QPoint from, QPoint to) {
            QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, from);
            QTest::mouseMove(overlay, to);
            QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, to);
        };
        drag({10, 10}, {210, 160});
        controller->session()->setTool(engine::AnnotationTool::Stamp);
        drag({100, 80}, {100, 80});
        QCOMPARE(controller->session()->document().items().size(), 1);
        const engine::Annotation stamp = controller->session()->document().items().first();
        QCOMPARE(stamp.text, QStringLiteral("check"));
        QVERIFY(stamp.bounds().width() >= 32);
        QCOMPARE(stamp.bounds().center(), QPointF(100, 80));
        QTest::keyClick(overlay, Qt::Key_P, Qt::ControlModifier);
        QTRY_VERIFY(outcome.has_value());
        QCOMPARE(controller->pins().size(), 1);
        QCOMPARE(controller->pins().first()->size(), QSize(200, 150));
        QVERIFY(outcome->path.isEmpty()); // fixar não salva
        QTest::keyClick(controller->pins().first(), Qt::Key_Escape);
        QTRY_VERIFY(controller->pins().isEmpty());

        outcome.reset();
        controller = std::make_unique<ui::ScreenshotController>(host); // espera o estado ser gravado
        controller->setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,400x300@1")));
        });
        controller->start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}), done);
        QTRY_COMPARE(controller->overlays().size(), 1);
        QCOMPARE(controller->session()->selection().rect(), QRect(10, 10, 200, 150));
        QTest::keyClick(controller->overlays().first(), Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
    }

    void theStampIsPaintedInTheChosenColor()
    {
        QImage image(64, 64, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        const engine::StampPainter paint = ui::makeStampPainter();
        paint(painter, QStringLiteral("check"), Qt::green, QRectF(0, 0, 64, 64));
        painter.end();
        int painted = 0;
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) painted += image.pixelColor(x, y) == QColor(Qt::green);
        }
        QVERIFY(painted > 20);
        QVERIFY(ui::stampNames().size() > 30);
    }

    // O Windows não manda KeyPress para o PrintScreen, só o KeyRelease: o campo tem de gravar assim.
    void theShortcutFieldRecordsPrintScreenFromTheRelease()
    {
        ui::ShortcutCaptureField field{QString()};
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Print, Qt::NoModifier);
        QApplication::sendEvent(&field, &release);
        QCOMPARE(field.keySequenceString(), QStringLiteral("Print"));
        QKeyEvent withCtrl(QEvent::KeyRelease, Qt::Key_Print, Qt::ControlModifier);
        QApplication::sendEvent(&field, &withCtrl);
        QCOMPARE(field.keySequenceString(), QStringLiteral("Ctrl+Print"));
        // Alt+PrintScreen chega como SysReq.
        QKeyEvent sysReq(QEvent::KeyRelease, Qt::Key_SysReq, Qt::AltModifier);
        QApplication::sendEvent(&field, &sysReq);
        QCOMPARE(field.keySequenceString(), QStringLiteral("Alt+Print"));
    }

    // Com um diálogo modal aberto, o overlay continua recebendo a entrada; um segundo pedido o traz à frente.
    void captureWorksOverAModalDialog()
    {
        QDialog dialog;
        dialog.setModal(true);
        dialog.show();
        QTRY_COMPARE(QApplication::activeModalWidget(), &dialog);
        core::ScreenshotSettings settings;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,400x300@1;400,0,200x150@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}, {"mode", "all"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 2);
        // Filhos do diálogo modal não são bloqueados por ele.
        for (ui::CaptureOverlay *overlay : controller.overlays()) QCOMPARE(overlay->parentWidget(), &dialog);
        controller.overlays().first()->hide();
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}), [](const ui::ScreenshotOutcome &) {});
        QVERIFY(controller.overlays().first()->isVisible());
        QTest::keyClick(controller.overlays().first(), Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
    }

    // No Windows só chega o "soltar" do PrintScreen, que o Qt descarta: o campo lê a mensagem nativa.
    void theShortcutFieldReadsPrintScreenFromTheNativeMessage()
    {
        ui::ShortcutCaptureField field{QString()};
        QVERIFY(!field.handleNativeKey(0x0100, 0x2C, Qt::NoModifier)); // WM_KEYDOWN não grava
        QVERIFY(!field.handleNativeKey(0x0101, 0x41, Qt::NoModifier)); // outra tecla segue para o Qt
        QCOMPARE(field.keySequenceString(), QString());
        QVERIFY(field.handleNativeKey(0x0101, 0x2C, Qt::NoModifier));
        QCOMPARE(field.keySequenceString(), QStringLiteral("Print"));
        QVERIFY(field.handleNativeKey(0x0105, 0x2C, Qt::AltModifier));
        QCOMPARE(field.keySequenceString(), QStringLiteral("Alt+Print"));
    }

    // O diálogo que hospeda os overlays é destruído com a captura aberta: termina cancelada, sem apagar duas vezes.
    void destroyingTheModalDialogCancelsTheCapture()
    {
        auto *dialog = new QDialog();
        dialog->setModal(true);
        dialog->show();
        QTRY_COMPARE(QApplication::activeModalWidget(), dialog);
        core::ScreenshotSettings settings;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,400x300@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 1);
        delete dialog;
        QVERIFY(controller.overlays().isEmpty());
        QTRY_VERIFY(outcome.has_value());
        QCOMPARE(outcome->code, ui::ScreenshotOutcome::Cancelled);
        QVERIFY(!controller.isBusy());
    }

    // "Capturar texto": soltar a seleção lê o texto, copia e avisa, sem salvar nada.
    void textCaptureCopiesWhatItReadsAsSoonAsTheSelectionIsReleased()
    {
        core::ScreenshotSettings settings;
        settings.notify = false;
        ui::ScreenshotController::Host host;
        QString copied;
        QSize read;
        engine::TextRecognition answer{QStringLiteral("olá mundo"), QString()};
        host.settings = [&settings]() { return settings; };
        host.copyText = [&copied](const QString &text) { copied = text; };
        host.recognizeText = [&](const QImage &image, QObject *,
                                 const std::function<void(const engine::TextRecognition &)> &done) {
            read = image.size();
            done(answer);
        };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,800x600@1")));
        });
        const auto run = [&]() {
            std::optional<ui::ScreenshotOutcome> outcome;
            controller.start(ui::ScreenshotRequest::fromJson({{"kind", "ocr"}}),
                             [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
            if (!QTest::qWaitFor([&]() { return controller.overlays().size() == 1; })) return outcome;
            ui::CaptureOverlay *overlay = controller.overlays().first();
            QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, {100, 100});
            QTest::mouseMove(overlay, {300, 160});
            QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, {300, 160});
            (void)QTest::qWaitFor([&outcome]() { return outcome.has_value(); });
            return outcome;
        };
        auto outcome = run();
        QVERIFY(outcome.has_value());
        QCOMPARE(outcome->code, ui::ScreenshotOutcome::Ok);
        QCOMPARE(copied, QStringLiteral("olá mundo"));
        QVERIFY(outcome->message.contains(QStringLiteral("olá mundo")));
        QVERIFY(outcome->alwaysNotify);
        QVERIFY(outcome->path.isEmpty());
        QVERIFY(read.width() >= 200 && read.width() <= 202);

        // Sem texto: avisa e não mexe na área de transferência.
        copied.clear();
        answer = {};
        outcome = run();
        QVERIFY(outcome.has_value());
        QCOMPARE(outcome->code, ui::ScreenshotOutcome::Unavailable);
        QVERIFY(outcome->alwaysNotify);
        QVERIFY(copied.isEmpty());
    }

#ifdef Q_OS_LINUX
    // O motor de verdade chama o tesseract do PATH, com a imagem pela entrada padrão.
    void textIsReadByTheInstalledEngine()
    {
        QTemporaryDir bin;
        const QByteArray path = qgetenv("PATH");
        const auto recognize = [](QObject *context) {
            std::optional<engine::TextRecognition> result;
            QImage image(40, 20, QImage::Format_RGB32);
            image.fill(Qt::white);
            engine::recognizeTextAsync(image, context,
                                       [&result](const engine::TextRecognition &r) { result = r; });
            (void)QTest::qWaitFor([&result]() { return result.has_value(); });
            return result.value_or(engine::TextRecognition{QString(), QStringLiteral("timeout")});
        };
        QObject context;
        qputenv("PATH", bin.path().toUtf8());
        QCOMPARE(recognize(&context).errorKey, QStringLiteral("screenshot.ocr.error.no_engine"));

        QFile script(bin.filePath(QStringLiteral("tesseract")));
        QVERIFY(script.open(QIODevice::WriteOnly));
        script.write("#!/bin/sh\n"
                     "if [ \"$1\" = --list-langs ]; then printf 'List:\\neng\\nosd\\npor\\n'; exit 0; fi\n"
                     "printf '%s %s ' \"$3\" \"$4\"; /usr/bin/head -c 4 | /usr/bin/tail -c 3; printf '\\n\\n'\n");
        script.close();
        script.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        const engine::TextRecognition read = recognize(&context);
        qputenv("PATH", path);
        QCOMPARE(read.errorKey, QString());
        QCOMPARE(read.text, QStringLiteral("-l por+eng PNG"));
    }
#endif

    // Texto é um objeto vivo: caixa visível, fonte e tamanho, mover, editar e apagar depois de posto.
    void placedTextCanBeMovedEditedAndRestyled()
    {
        core::ScreenshotSettings settings;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,800x600@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 1);
        ui::CaptureOverlay *overlay = controller.overlays().first();
        ui::CaptureSession *session = controller.session();
        const auto click = [overlay](QPoint at) { QTest::mouseClick(overlay, Qt::LeftButton, Qt::NoModifier, at); };
        const auto editor = [overlay]() {
            return overlay->findChild<QPlainTextEdit *>(QStringLiteral("captureTextEditor"));
        };
        QTest::keyClick(overlay, Qt::Key_T);
        session->setTextSize(40);
        click({100, 100});
        QVERIFY(editor());
        QTest::keyClicks(editor(), QStringLiteral("oi"));
        click({500, 500}); // fora: só confirma
        QCOMPARE(session->document().items().size(), 1);
        QVERIFY(!editor());
        QCOMPARE(session->document().items().first().fontSize, 40);

        // Arrastar move o texto.
        QTest::mousePress(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(110, 120));
        QTest::mouseMove(overlay, QPoint(210, 220));
        QTest::mouseRelease(overlay, Qt::LeftButton, Qt::NoModifier, QPoint(210, 220));
        QCOMPARE(session->document().items().first().points.first(), QPointF(200, 200));
        QCOMPARE(session->selectedItem(), 0);
        // Com ele selecionado, tamanho, fonte e cor se aplicam a ele.
        session->setTextSize(60);
        session->setColor(Qt::blue);
        QCOMPARE(session->document().items().first().fontSize, 60);
        QCOMPARE(session->document().items().first().color, QColor(Qt::blue));
        auto *bar = overlay->findChild<QWidget *>(QStringLiteral("captureTextBar"));
        QVERIFY(bar && !bar->isHidden());
        QCOMPARE(bar->findChild<QSpinBox *>(QStringLiteral("captureFontSize"))->value(), 60);

        // Um clique com a ferramenta de texto reabre para editar.
        click({220, 230});
        QVERIFY(editor());
        QCOMPARE(editor()->toPlainText(), QStringLiteral("oi"));
        QTest::keyClicks(editor(), QStringLiteral("!"));
        QTest::keyClick(editor(), Qt::Key_Return, Qt::ControlModifier);
        QCOMPARE(session->document().items().size(), 1);
        QCOMPARE(session->document().items().first().text, QStringLiteral("oi!"));
        QTest::keyClick(overlay, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(session->document().items().first().text, QStringLiteral("oi"));

        session->selectItem(0);
        QTest::keyClick(overlay, Qt::Key_Delete);
        QVERIFY(session->document().items().isEmpty());
        QTest::keyClick(overlay, Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(session->document().items().size(), 1);
        QTest::keyClick(overlay, Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
    }

    // A lupa some com uma ferramenta escolhida; o cursor e o botão mostram qual é.
    void aChosenToolHidesTheMagnifierAndShowsItself()
    {
        core::ScreenshotSettings settings;
        ui::ScreenshotController::Host host;
        host.settings = [&settings]() { return settings; };
        ui::ScreenshotController controller(host);
        controller.setBackendFactory([](QString *) {
            return std::make_unique<engine::FakeCaptureBackend>(
                engine::FakeCaptureBackend::fromEnvironment(QString(), QStringLiteral("0,0,400x300@1")));
        });
        std::optional<ui::ScreenshotOutcome> outcome;
        controller.start(ui::ScreenshotRequest::fromJson({{"kind", "gui"}}),
                         [&outcome](const ui::ScreenshotOutcome &o) { outcome = o; });
        QTRY_COMPARE(controller.overlays().size(), 1);
        ui::CaptureOverlay *overlay = controller.overlays().first();
        QVERIFY(overlay->magnifierVisible());
        QCOMPARE(overlay->cursor().shape(), Qt::CrossCursor);
        QTest::keyClick(overlay, Qt::Key_A);
        QVERIFY(!overlay->magnifierVisible());
        QCOMPARE(overlay->cursor().shape(), Qt::BitmapCursor);
        QTest::keyClick(overlay, Qt::Key_K); // o conta-gotas precisa da lupa
        QVERIFY(overlay->magnifierVisible());
        QTest::keyClick(overlay, Qt::Key_K);
        QVERIFY(overlay->magnifierVisible());
        QTest::keyClick(overlay, Qt::Key_Escape);
        QTRY_VERIFY(outcome.has_value());
    }

    void theTabReflectsItsDependencies()
    {
        core::ScreenshotSettings settings;
        ui::ScreenshotTab tab(settings);
        tab.show();
        auto *quality = tab.findChild<QSpinBox *>(QStringLiteral("screenshotQuality"));
        auto *format = tab.findChild<QComboBox *>(QStringLiteral("screenshotFormat"));
        QVERIFY(!quality->isVisible());
        format->setCurrentIndex(1);
        QVERIFY(quality->isVisible());
        auto *preview = tab.findChild<QLabel *>(QStringLiteral("screenshotPreview"));
        QVERIFY(preview->text().endsWith(QStringLiteral(".jpg")));
        tab.findChild<QLineEdit *>(QStringLiteral("screenshotPattern"))->setText(QStringLiteral("x-%Y"));
        QVERIFY(preview->text().startsWith(QStringLiteral("x-2")));
        auto *enabled = tab.findChild<QCheckBox *>(QStringLiteral("screenshotEnabled"));
        enabled->setChecked(false);
        QVERIFY(!quality->isEnabled());
        QVERIFY(!tab.settings().enabled);
        QCOMPARE(tab.settings().format, QStringLiteral("jpg"));
    }

    void theSidePanelCanBeDragged()
    {
        ui::CaptureSession session(engine::FakeCaptureBackend::fromEnvironment(QString(), QString()), {});
        QWidget host;
        host.resize(400, 300);
        ui::CaptureToolbar toolbar(&session, &host);
        auto *panel = host.findChild<QWidget *>(QStringLiteral("captureSidePanel"));
        if (!panel) {
            toolbar.toggleSidePanel();
            panel = host.findChild<QWidget *>(QStringLiteral("captureSidePanel"));
        }
        QVERIFY(panel);
        host.show();
        const auto drag = [panel](QPoint by) {
            const QPointF at(3, 3);
            const QPointF start = panel->mapToGlobal(at);
            QMouseEvent press(QEvent::MouseButtonPress, at, start, Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(panel, &press);
            QMouseEvent move(QEvent::MouseMove, at + by, start + by, Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(panel, &move);
        };
        const QPoint before = panel->pos();
        drag({60, 40});
        QCOMPARE(panel->pos(), before + QPoint(60, 40));
        // Não sai da tela.
        drag({5000, 5000});
        QCOMPARE(panel->pos(), QPoint(host.width() - panel->width(), host.height() - panel->height()));
    }

    // Popup translúcido para ter canto arredondado: o fundo continua pintado.
    void theImageMenuHasABackground()
    {
        ui::CaptureSession session(engine::FakeCaptureBackend::fromEnvironment(QString(), QString()), {});
        QWidget host;
        ui::CaptureToolbar toolbar(&session, &host);
        host.show();
        toolbar.showImageMenu();
        auto *menu = toolbar.findChild<QWidget *>(QStringLiteral("captureImageMenu"));
        QVERIFY(menu);
        QVERIFY(menu->testAttribute(Qt::WA_TranslucentBackground));
        const QImage image = menu->grab().toImage();
        QCOMPARE(qAlpha(image.pixel(3, image.height() / 2)), 255);
        menu->close();
    }

    void theTraySubmenuFollowsTheSwitch()
    {
        ui::TrayMenu menu;
        ui::TrayMenu::State state;
        menu.rebuild(state);
        const auto submenu = [&menu]() { return menu.findChild<QMenu *>(QStringLiteral("trayScreenshotMenu")); };
        QVERIFY(!submenu() || !submenu()->menuAction()->isVisible() || menu.actions().indexOf(submenu()->menuAction()) < 0);
        state.screenshotEnabled = true;
        menu.rebuild(state);
        QSignalSpy requested(&menu, &ui::TrayMenu::screenshotRequested);
        bool found = false;
        for (QAction *top : menu.actions()) {
            if (!top->menu() || top->menu()->objectName() != QLatin1String("trayScreenshotMenu")) continue;
            found = true;
            for (QAction *action : top->menu()->actions()) {
                if (action->data().toString() == QLatin1String("full")) action->trigger();
            }
        }
        QVERIFY(found);
        QCOMPARE(requested.size(), 1);
        QCOMPARE(requested.at(0).at(0).toString(), QStringLiteral("full"));
    }
};

QTEST_MAIN(TestScreenshotApp)
#include "test_screenshot_app.moc"
