#include "ui/features/screenshot/screenshot-controller.h"

#include <QApplication>
#include <QUrl>
#include <QDesktopServices>
#include <QBuffer>
#include <QThread>
#include <QSaveFile>
#include <QPainter>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QScreen>
#include <QTemporaryFile>
#include <QTimer>

#include "core/screenshot-filename.h"
#include "engine/screenshot/annotation-renderer.h"
#include "engine/screenshot/image-export-job.h"
#include "ui/features/screenshot/capture-overlay.h"
#include "ui/features/screenshot/capture-session.h"
#include "ui/features/screenshot/pin-window.h"
#include "ui/features/screenshot/stamps.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace {

// Temporário só do usuário (0600): o CLI copia para o stdout e apaga.
QString writeRaw(const QByteArray &png)
{
    QTemporaryFile file(QDir::tempPath() + QStringLiteral("/kai-shot-XXXXXX.png"));
    file.setAutoRemove(false);
    if (!file.open() || file.write(png) != png.size()) return {};
    return file.fileName();
}

} // namespace

ScreenshotRequest ScreenshotRequest::fromJson(const QJsonObject &obj)
{
    ScreenshotRequest r;
    const QString kind = obj.value(QStringLiteral("kind")).toString();
    r.ocr = kind == QLatin1String("ocr");
    r.kind = r.ocr || kind == QLatin1String("gui") ? Kind::Interactive
        : kind == QLatin1String("full") ? Kind::Full : Kind::Screen;
    r.mode = obj.value(QStringLiteral("mode")).toString();
    r.screen = obj.value(QStringLiteral("screen")).toString();
    r.delaySec = obj.value(QStringLiteral("delay")).toInt(-1);
    r.path = obj.value(QStringLiteral("path")).toString();
    r.clipboard = obj.value(QStringLiteral("clipboard")).toBool();
    r.raw = obj.value(QStringLiteral("raw")).toBool();
    r.format = obj.value(QStringLiteral("format")).toString();
    return r;
}

QJsonObject ScreenshotRequest::toJson() const
{
    return QJsonObject{
        {QStringLiteral("kind"), ocr ? QStringLiteral("ocr")
             : kind == Kind::Interactive ? QStringLiteral("gui")
             : kind == Kind::Full ? QStringLiteral("full") : QStringLiteral("screen")},
        {QStringLiteral("mode"), mode}, {QStringLiteral("screen"), screen}, {QStringLiteral("delay"), delaySec},
        {QStringLiteral("path"), path}, {QStringLiteral("clipboard"), clipboard}, {QStringLiteral("raw"), raw},
        {QStringLiteral("format"), format}};
}

QJsonObject ScreenshotOutcome::toJson() const
{
    return QJsonObject{{QStringLiteral("ok"), code == Ok}, {QStringLiteral("code"), static_cast<int>(code)},
                       {QStringLiteral("path"), path}, {QStringLiteral("raw_path"), rawPath},
                       {QStringLiteral("message"), message}};
}

ScreenshotController::ScreenshotController(const Host &host, QObject *parent) : QObject(parent), m_host(host)
{
    m_factory = [](QString *key) { return engine::createCaptureBackend(engine::detectCurrentSession(), key); };
}

QList<PinWindow *> ScreenshotController::pins() const
{
    QList<PinWindow *> out;
    for (const auto &window : m_pins) {
        if (window) out << window.data();
    }
    return out;
}

QString ScreenshotController::captureMode() const
{
    const bool all = m_request.kind == ScreenshotRequest::Kind::Full || m_request.mode == QLatin1String("all");
    return all ? QStringLiteral("all") : QStringLiteral("current");
}

void ScreenshotController::pin(const QImage &image, double scale, const QPoint &position)
{
    auto *window = new PinWindow(image, scale, position);
    connect(window, &PinWindow::copyRequested, this, [this](const QImage &shown) {
        QByteArray png;
        QBuffer buffer(&png);
        if (buffer.open(QIODevice::WriteOnly) && shown.save(&buffer, "PNG") && m_host.copyToClipboard) {
            m_host.copyToClipboard(png, QString());
        }
    });
    connect(window, &PinWindow::saveRequested, this, [this](const QImage &shown) {
        const core::ScreenshotSettings settings = m_host.settings();
        const QString suggested = (settings.saveDir.isEmpty() ? QDir::homePath() : settings.saveDir)
            + QStringLiteral("/kai-pin.png");
        const QString chosen = m_host.pickSaveFile ? m_host.pickSaveFile(suggested) : QString();
        if (chosen.isEmpty()) return;
        QThread *worker = QThread::create([shown, chosen]() { shown.save(chosen); });
        connect(worker, &QThread::finished, worker, &QObject::deleteLater);
        worker->setParent(this);
        worker->start();
    });
    m_pins.removeAll(nullptr);
    m_pins << window;
    window->show();
}

ScreenshotController::~ScreenshotController()
{
    for (const auto &window : std::as_const(m_pins)) delete window.data();
    for (const auto &overlay : m_overlays) delete overlay.data();
    for (QThread *worker : findChildren<QThread *>(QString(), Qt::FindDirectChildrenOnly)) worker->wait();
}

QList<CaptureOverlay *> ScreenshotController::overlays() const
{
    QList<CaptureOverlay *> out;
    for (const auto &overlay : m_overlays) {
        if (overlay) out << overlay.data();
    }
    return out;
}

CaptureSession *ScreenshotController::session() const
{
    return m_session.get();
}

void ScreenshotController::setBackendFactory(
    const std::function<std::unique_ptr<engine::CaptureBackend>(QString *)> &factory)
{
    m_factory = factory;
}

void ScreenshotController::finish(const ScreenshotOutcome &outcome)
{
    closeOverlays();
    m_busy = false;
    if (m_backend) m_backend.release()->deleteLater();
    if (m_host.setKaiHidden && m_host.settings().hideKaiWindows) m_host.setKaiHidden(false);
    const Done done = std::move(m_done);
    m_done = nullptr;
    if (done) done(outcome);
}

void ScreenshotController::fail(ScreenshotOutcome::Code code, const QString &messageKey)
{
    ScreenshotOutcome outcome;
    outcome.code = code;
    outcome.message = utils::tr(messageKey);
    utils::Logger::warning(QStringLiteral("Screenshot"), outcome.message);
    finish(outcome);
}

void ScreenshotController::start(const ScreenshotRequest &request, const Done &done)
{
    if (m_busy) {
        // Pedir de novo com a captura aberta traz o overlay de volta ao teclado.
        if (m_session && !m_exporting) showOverlays(QString());
        ScreenshotOutcome busy;
        busy.code = ScreenshotOutcome::Cancelled;
        busy.message = utils::tr(QStringLiteral("screenshot.error.busy"));
        done(busy);
        return;
    }
    m_busy = true;
    utils::Logger::info(QStringLiteral("Screenshot"),
                        QStringLiteral("capture requested (kind %1)").arg(static_cast<int>(request.kind)));
    m_request = request;
    m_done = done;
    const core::ScreenshotSettings settings = m_host.settings();
    if (!settings.enabled) {
        fail(ScreenshotOutcome::Unavailable, QStringLiteral("screenshot.error.disabled"));
        return;
    }
    if (settings.hideKaiWindows && m_host.setKaiHidden) m_host.setKaiHidden(true);
    // Um instante para o menu que disparou a captura sumir da tela.
    const int delay = qMax(0, request.delaySec) * 1000 + 200;
    QTimer::singleShot(delay, this, &ScreenshotController::capture);
}

QString ScreenshotController::targetScreenName() const
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (!m_request.screen.isEmpty()) {
        bool isIndex = false;
        const int index = m_request.screen.toInt(&isIndex);
        if (isIndex && index >= 1 && index <= screens.size()) return screens.at(index - 1)->name();
        return m_request.screen;
    }
    QScreen *screen = QGuiApplication::screenAt(QCursor::pos());
    if (!screen) screen = QGuiApplication::primaryScreen();
    return screen ? screen->name() : QString();
}

void ScreenshotController::capture()
{
    QString unavailable;
    m_backend = m_factory(&unavailable);
    if (!m_backend) {
        fail(ScreenshotOutcome::Unavailable, unavailable);
        return;
    }
    connect(m_backend.get(), &engine::CaptureBackend::captured, this, &ScreenshotController::handleCaptured);
    connect(m_backend.get(), &engine::CaptureBackend::failed, this, [this](const QString &key, const QString &detail) {
        utils::Logger::warning(QStringLiteral("Screenshot"), detail);
        fail(ScreenshotOutcome::Unavailable, key);
    });
    bool allScreens = m_request.kind == ScreenshotRequest::Kind::Full;
    if (m_request.kind == ScreenshotRequest::Kind::Interactive) {
        const QString mode = m_request.mode.isEmpty() ? m_host.settings().defaultMode : m_request.mode;
        m_request.mode = mode;
        // Sem posição do ponteiro (portal), captura tudo e a tela é escolhida no overlay.
        allScreens = mode == QLatin1String("all") || !m_backend->pointerKnown();
    }
    m_backend->capture(allScreens ? QStringList() : QStringList{targetScreenName()});
}

void ScreenshotController::handleCaptured(const engine::CaptureResult &result)
{
    if (m_request.kind == ScreenshotRequest::Kind::Interactive) {
        openOverlays(result);
        return;
    }
    exportAndFinish(result, m_request.kind == ScreenshotRequest::Kind::Full ? QStringLiteral("all")
                                                                            : result.screens.first().info.name);
}

void ScreenshotController::openOverlays(const engine::CaptureResult &result)
{
    m_session = std::make_unique<CaptureSession>(result, m_host.settings());
    connect(m_session.get(), &CaptureSession::cancelled, this, [this]() {
        if (m_exporting) return;
        ScreenshotOutcome outcome;
        outcome.code = ScreenshotOutcome::Cancelled;
        outcome.message = utils::tr(QStringLiteral("screenshot.error.cancelled"));
        finish(outcome);
    }, Qt::QueuedConnection);
    connect(m_session.get(), &CaptureSession::actionRequested, this, &ScreenshotController::runAction,
            Qt::QueuedConnection);
    m_session->setTextCapture(m_request.ocr);
    if (!m_backend->pointerKnown() && m_request.mode == QLatin1String("current") && result.screens.size() > 1) {
        m_session->waitForScreen();
        connect(m_session.get(), &CaptureSession::screenPicked, this, [this](int picked) {
            for (size_t i = 0; i < m_overlays.size(); ++i) {
                if (!m_overlays[i]) continue;
                if (static_cast<int>(i) == picked) {
                    m_overlays[i]->present(true);
                } else {
                    m_overlays[i]->releaseKeyboard();
                    m_overlays[i]->hide();
                }
            }
        });
    }
    for (int i = 0; i < m_session->layout().count(); ++i) {
        m_overlays.emplace_back(new CaptureOverlay(m_session.get(), i));
    }
    // Um diálogo modal aberto bloquearia os overlays (sem clique nem Esc); filhos dele não são bloqueados.
    if (QWidget *modal = QApplication::activeModalWidget()) {
        for (const auto &overlay : m_overlays) {
            overlay->setParent(modal, overlay->windowFlags() | Qt::Window);
            overlay->setGeometry(m_session->layout().screen(overlay->screenIndex()).logicalGeometry);
        }
        // Destruído, o diálogo leva os overlays junto: a captura termina.
        connect(modal, &QObject::destroyed, m_session.get(), &CaptureSession::cancel);
    }
    utils::Logger::info(QStringLiteral("Screenshot"),
                        QStringLiteral("overlay opened on %1 screen(s)").arg(m_overlays.size()));
    loadState();
    // Um monitor desligado no meio da captura: cancela.
    connect(qApp, &QGuiApplication::screenRemoved, m_session.get(), &CaptureSession::cancel);
    showOverlays(QString());
}

void ScreenshotController::showOverlays(const QString &message)
{
    QScreen *under = QGuiApplication::screenAt(QCursor::pos());
    int keyboard = 0;
    for (size_t i = 0; i < m_overlays.size(); ++i) {
        if (under && m_session->layout().screen(static_cast<int>(i)).name == under->name()) keyboard = static_cast<int>(i);
    }
    const bool single = m_session->hasPickedScreen(); // escolhida no overlay: só ela volta
    for (size_t i = 0; i < m_overlays.size(); ++i) {
        if (!m_overlays[i] || (single && static_cast<int>(i) != m_session->pickedScreen())) continue;
        m_overlays[i]->setMessage(message);
        m_overlays[i]->present(single || static_cast<int>(i) == keyboard);
    }
}

void ScreenshotController::hideOverlays()
{
    for (CaptureOverlay *overlay : overlays()) {
        overlay->releaseKeyboard();
        overlay->hide();
    }
}

// Estado lembrado entre capturas (<config>/screenshot-state.json): cores recentes, ferramenta, painel.
void ScreenshotController::loadState()
{
    QFile file(m_host.configDir + QStringLiteral("/screenshot-state.json"));
    if (m_host.configDir.isEmpty() || !file.open(QIODevice::ReadOnly)) return;
    const QJsonObject state = QJsonDocument::fromJson(file.read(64 * 1024)).object();
    QStringList recent;
    for (const QJsonValue &v : state.value(QStringLiteral("recent_colors")).toArray()) recent << v.toString();
    m_session->setRecentColors(recent);
    m_session->setStamp(state.value(QStringLiteral("stamp")).toString());
    m_session->setTextFontFamily(state.value(QStringLiteral("font")).toString());
    m_session->setTextSize(state.value(QStringLiteral("font_size")).toInt(24));
    const QJsonArray last = state.value(QStringLiteral("selection")).toArray();
    if (m_session->settings().rememberSelection && last.size() == 4) {
        const QRect rect(last.at(0).toInt(), last.at(1).toInt(), last.at(2).toInt(), last.at(3).toInt());
        // Só se ainda couber (monitores mudam).
        if (!rect.isEmpty() && m_session->layout().canvas().contains(rect)) m_session->selection().setRect(rect);
    }
}

void ScreenshotController::saveState()
{
    if (m_host.configDir.isEmpty() || !m_session) return;
    const QString path = m_host.configDir + QStringLiteral("/screenshot-state.json");
    const QRect rect = m_session->selection().rect();
    QJsonObject state{{QStringLiteral("recent_colors"), QJsonArray::fromStringList(m_session->recentColors())},
                      {QStringLiteral("stamp"), m_session->stamp()},
                      {QStringLiteral("font"), m_session->textFontFamily()},
                      {QStringLiteral("font_size"), m_session->textSize()}};
    if (m_session->settings().rememberSelection && !rect.isEmpty()) {
        state.insert(QStringLiteral("selection"), QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()});
    }
    const QByteArray data = QJsonDocument(state).toJson();
    QThread *worker = QThread::create([path, data]() {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QSaveFile file(path);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(data);
            file.commit();
        }
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->setParent(this);
    worker->start();
}

void ScreenshotController::closeOverlays()
{
    hideOverlays();
    // Libera as imagens: nada da captura fica na memória depois. deleteLater: pode estar dentro de um evento deles.
    for (CaptureOverlay *overlay : overlays()) {
        overlay->setParent(nullptr, overlay->windowFlags());
        overlay->deleteLater();
    }
    m_overlays.clear();
    if (m_session) m_session.release()->deleteLater();
    m_exporting = false;
}

QString ScreenshotController::baseName(const QRect &selection) const
{
    core::ScreenshotFilenameContext context;
    const bool all = m_request.kind == ScreenshotRequest::Kind::Full || m_request.mode == QLatin1String("all");
    context.mode = all ? QStringLiteral("all") : QStringLiteral("current");
    context.screen = all || !m_session ? QStringLiteral("all") : m_session->capture().screens.at(m_session->pickedScreen()).info.name;
    context.width = selection.width();
    context.height = selection.height();
    return core::expandScreenshotFilename(m_host.settings().filenamePattern, QDateTime::currentDateTime(), context);
}

bool ScreenshotController::ensureSaveDir(core::ScreenshotSettings &settings)
{
    if (settings.saveDir.isEmpty() && m_host.pickDirectory) {
        // Pasta padrão: perguntada uma vez e lembrada.
        const QString chosen = m_host.pickDirectory();
        if (!chosen.isEmpty()) {
            settings.saveDir = chosen;
            m_host.saveSettings(settings);
        }
    }
    return !settings.saveDir.isEmpty();
}

void ScreenshotController::runAction(CaptureAction action)
{
    if (!m_session || m_exporting) return;
    m_session->commitDraft();
    // No modo de texto, Enter e duplo clique leem em vez de salvar.
    if (m_request.ocr && action == CaptureAction::Primary) action = CaptureAction::Ocr;
    core::ScreenshotSettings settings = m_host.settings();
    QString primary = settings.primaryAction;
    bool copy = m_request.clipboard;
    bool save = false;
    bool saveAs = false;
    switch (action) {
    case CaptureAction::Primary:
        copy = copy || primary == QLatin1String("copy") || primary == QLatin1String("copy_and_save");
        save = primary == QLatin1String("save") || primary == QLatin1String("copy_and_save") || !m_request.path.isEmpty();
        saveAs = primary == QLatin1String("ask") && m_request.path.isEmpty();
        break;
    case CaptureAction::Copy: copy = true; break;
    case CaptureAction::Save: save = true; break;
    case CaptureAction::SaveAs: saveAs = true; break;
    case CaptureAction::Pin: copy = m_request.clipboard; break;
    case CaptureAction::Open: break;
    case CaptureAction::Ocr: break;
    }

    engine::ImageExportRequest job;
    job.capture = m_session->capture();
    const auto &layout = m_session->layout();
    // Sem seleção: a tela inteira (a que tem o ponteiro), ou tudo no modo "todas".
    job.selection = m_session->selection().rect();
    if (job.selection.isEmpty() && m_request.mode != QLatin1String("all")) {
        job.selection = layout.physicalRect(m_session->pickedScreen());
    }
    job.format = m_request.format.isEmpty() ? settings.format : m_request.format;
    job.jpgQuality = settings.jpgQuality;
    const QString name = baseName(job.selection.isEmpty() ? layout.canvas() : job.selection);

    // "Abrir no app": precisa de um arquivo, na pasta padrão ou num temporário.
    if (action == CaptureAction::Open) {
        job.directory = settings.saveDir.isEmpty() ? QDir::tempPath() : settings.saveDir;
        job.baseName = name;
    }

    // Os seletores ficariam atrás dos overlays: some com eles e volta se o usuário desistir.
    if (saveAs) {
        hideOverlays();
        const QString suggested = (settings.saveDir.isEmpty() ? QDir::homePath() : settings.saveDir)
            + QLatin1Char('/') + name + QLatin1Char('.') + job.format;
        const QString chosen = m_host.pickSaveFile ? m_host.pickSaveFile(suggested) : QString();
        if (chosen.isEmpty()) {
            showOverlays(QString());
            return;
        }
        job.exactPath = chosen;
        if (chosen.endsWith(QStringLiteral(".jpg"), Qt::CaseInsensitive)) job.format = QStringLiteral("jpg");
    } else if (save) {
        if (!m_request.path.isEmpty()) {
            if (QFileInfo(m_request.path).isDir()) {
                job.directory = m_request.path;
                job.baseName = name;
            } else {
                job.exactPath = m_request.path;
            }
        } else {
            if (settings.saveDir.isEmpty()) hideOverlays();
            if (!ensureSaveDir(settings)) {
                showOverlays(utils::tr(QStringLiteral("screenshot.error.no_folder")));
                return;
            }
            job.directory = settings.saveDir;
            job.baseName = name;
        }
    }

    // As anotações vão por cima, no worker (cópia dos dados: o painter só os lê).
    const QVector<engine::Annotation> items = m_session->document().items();
    if (!items.isEmpty()) {
        const engine::CaptureResult capture = m_session->capture();
        job.annotate = [items, capture](QPainter &painter, const QImage &) {
            const core::VirtualDesktopLayout layout = capture.layout();
            engine::renderAnnotations(painter, items,
                                      [&](const QRect &r) { return capture.region(layout, r); }, makeStampPainter());
        };
    }
    saveState();

    hideOverlays();
    m_exporting = true;
    const bool raw = m_request.raw;
    // Onde a imagem fixada aparece: sobre a própria seleção.
    const QRect area = job.selection.isEmpty() ? layout.canvas() : job.selection;
    const int screen = qMax(0, layout.screenAt(area.topLeft()));
    const double scale = layout.scale(screen);
    const QPoint position = layout.screen(screen).logicalGeometry.topLeft()
        + layout.canvasToLocal(screen, area.topLeft()).toPoint();
    engine::exportImageAsync(job, this, [this, copy, raw, action, scale, position](const engine::ImageExportResult &exported) {
        m_exporting = false;
        if (!exported.error.isEmpty()) {
            // A imagem não se perde: o overlay volta com "salvar como".
            showOverlays(utils::tr(exported.error) + QStringLiteral(" — Ctrl+Shift+S"));
            return;
        }
        // O texto é lido da imagem já anotada: o que foi borrado ou coberto não vaza.
        if (action == CaptureAction::Ocr) {
            m_exporting = true;
            recognize(exported.image);
            return;
        }
        ScreenshotOutcome outcome;
        outcome.path = exported.path;
        outcome.size = exported.image.size();
        outcome.mode = captureMode();
        if (copy && m_host.copyToClipboard) m_host.copyToClipboard(exported.png, QString());
        if (action == CaptureAction::Pin) {
            pin(exported.image, scale, position);
            finish(outcome);
            return;
        }
        if (action == CaptureAction::Open) QDesktopServices::openUrl(QUrl::fromLocalFile(exported.path));
        if (raw) outcome.rawPath = writeRaw(exported.png);
        outcome.message = !exported.path.isEmpty()
            ? utils::tr(QStringLiteral("screenshot.done.saved")).arg(QDir::toNativeSeparators(exported.path))
            : utils::tr(QStringLiteral("screenshot.done.copied"));
        finish(outcome);
    });
}

void ScreenshotController::recognize(const QImage &image)
{
    const auto done = [this](const engine::TextRecognition &result) {
        constexpr int kPreview = 200;
        ScreenshotOutcome outcome;
        outcome.alwaysNotify = true;
        if (!result.errorKey.isEmpty()) {
            outcome.code = ScreenshotOutcome::Unavailable;
            outcome.message = utils::tr(result.errorKey);
        } else if (result.text.isEmpty()) {
            outcome.code = ScreenshotOutcome::Unavailable;
            outcome.message = utils::tr(QStringLiteral("screenshot.ocr.empty"));
        } else {
            if (m_host.copyText) m_host.copyText(result.text);
            const QString preview = result.text.size() > kPreview ? result.text.left(kPreview) + QChar(0x2026)
                                                                  : result.text;
            outcome.message = utils::tr(QStringLiteral("screenshot.ocr.copied")) + QLatin1Char('\n') + preview;
        }
        finish(outcome);
    };
    if (m_host.recognizeText) m_host.recognizeText(image, this, done);
    else engine::recognizeTextAsync(image, this, done);
}

void ScreenshotController::exportAndFinish(const engine::CaptureResult &result, const QString &screenLabel)
{
    core::ScreenshotSettings settings = m_host.settings();
    engine::ImageExportRequest job;
    job.capture = result;
    job.format = m_request.format.isEmpty() ? settings.format : m_request.format;
    job.jpgQuality = settings.jpgQuality;

    const core::VirtualDesktopLayout layout = result.layout();
    core::ScreenshotFilenameContext context;
    context.mode = m_request.kind == ScreenshotRequest::Kind::Full ? QStringLiteral("all") : QStringLiteral("current");
    context.screen = screenLabel;
    context.width = layout.canvas().width();
    context.height = layout.canvas().height();
    const QString baseName =
        core::expandScreenshotFilename(settings.filenamePattern, QDateTime::currentDateTime(), context);

    // Só copiar (--clipboard/--raw sem --path) não grava nada.
    const bool save = !m_request.path.isEmpty() || (!m_request.clipboard && !m_request.raw);
    if (save) {
        if (!m_request.path.isEmpty()) {
            const QFileInfo target(m_request.path);
            if (target.isDir()) {
                job.directory = target.absoluteFilePath();
                job.baseName = baseName;
            } else {
                job.exactPath = target.absoluteFilePath();
                if (m_request.format.isEmpty() && target.suffix().compare(QLatin1String("jpg"), Qt::CaseInsensitive) == 0) {
                    job.format = QStringLiteral("jpg");
                }
            }
        } else {
            if (settings.saveDir.isEmpty() && m_host.pickDirectory) {
                // Pasta padrão: perguntada uma vez e lembrada.
                const QString chosen = m_host.pickDirectory();
                if (chosen.isEmpty()) {
                    fail(ScreenshotOutcome::Cancelled, QStringLiteral("screenshot.error.no_folder"));
                    return;
                }
                settings.saveDir = chosen;
                m_host.saveSettings(settings);
            }
            if (settings.saveDir.isEmpty()) {
                fail(ScreenshotOutcome::SaveFailed, QStringLiteral("screenshot.error.no_folder"));
                return;
            }
            job.directory = settings.saveDir;
            job.baseName = baseName;
        }
    }

    engine::exportImageAsync(job, this, [this](const engine::ImageExportResult &exported) {
        if (!exported.error.isEmpty()) {
            fail(ScreenshotOutcome::SaveFailed, exported.error);
            return;
        }
        ScreenshotOutcome outcome;
        outcome.path = exported.path;
        outcome.size = exported.image.size();
        outcome.mode = captureMode();
        if (m_request.raw) {
            outcome.rawPath = writeRaw(exported.png);
            if (outcome.rawPath.isEmpty()) {
                fail(ScreenshotOutcome::SaveFailed, QStringLiteral("screenshot.error.save_failed"));
                return;
            }
        }
        if (m_request.clipboard && m_host.copyToClipboard) {
            m_host.copyToClipboard(exported.png, QString());
        }
        outcome.message = !exported.path.isEmpty()
            ? utils::tr(QStringLiteral("screenshot.done.saved")).arg(QDir::toNativeSeparators(exported.path))
            : utils::tr(QStringLiteral("screenshot.done.copied"));
        finish(outcome);
    });
}

} // namespace kai::ui
