#pragma once

#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QPointer>
#include <QString>

#include <functional>
#include <memory>
#include <vector>

#include "core/screenshot-settings.h"
#include "engine/screenshot/capture-backend.h"
#include "engine/screenshot/text-recognizer.h"

class QWidget;

namespace kai::ui {

class PinWindow;
class CaptureOverlay;
class CaptureSession;
enum class CaptureAction;

// Um pedido de captura, venha da bandeja, de um atalho, da paleta ou do `kai screenshot`.
struct ScreenshotRequest {
    enum class Kind { Interactive, Screen, Full };
    Kind kind = Kind::Screen;
    QString mode;   // interativo: "current" | "all" | "" (o das configurações)
    QString screen; // tela por nome ou índice; vazio = a do cursor
    int delaySec = -1; // -1 = o das configurações (só interativo/atalho)
    QString path;      // arquivo ou pasta; vazio = a pasta padrão
    bool clipboard = false;
    bool raw = false; // devolve o PNG num arquivo temporário do usuário
    QString format;   // "" = o das configurações
    bool ocr = false; // interativo que só lê o texto da seleção

    static ScreenshotRequest fromJson(const QJsonObject &obj);
    QJsonObject toJson() const;
};

struct ScreenshotOutcome {
    // Códigos de saída do CLI.
    enum Code { Ok = 0, Cancelled = 1, Usage = 2, Unavailable = 3, SaveFailed = 4 };
    Code code = Ok;
    QString path;    // arquivo salvo
    QString rawPath; // com `raw`: temporário que o CLI lê e apaga
    QString message; // já traduzida, para o terminal ou a notificação
    QSize size{};    // do que foi salvo (histórico)
    QString mode{};  // "current" | "all"
    bool alwaysNotify = false; // avisa mesmo com as notificações desligadas (o texto copiado não fica escondido)

    QJsonObject toJson() const;
};

// Única entrada da captura: criada na primeira vez que se pede uma. Não conhece a MainWindow.
class ScreenshotController : public QObject {
    Q_OBJECT

public:
    struct Host {
        std::function<core::ScreenshotSettings()> settings;
        std::function<void(const core::ScreenshotSettings &)> saveSettings;
        // Pergunta a pasta na primeira vez; vazio = cancelado.
        std::function<QString()> pickDirectory;
        std::function<void(const QByteArray &png, const QString &path)> copyToClipboard;
        // Esconde / devolve as janelas do Kai (opção "esconder antes de capturar").
        std::function<void(bool hidden)> setKaiHidden;
        // "Salvar como": caminho escolhido a partir do sugerido; vazio = cancelado.
        std::function<QString(const QString &suggested)> pickSaveFile;
        std::function<void(const QString &text)> copyText;
        // OCR; vazio = engine::recognizeTextAsync (os testes trocam).
        std::function<void(const QImage &, QObject *, const std::function<void(const engine::TextRecognition &)> &)>
            recognizeText;
        QString configDir;
    };
    using Done = std::function<void(const ScreenshotOutcome &)>;

    explicit ScreenshotController(const Host &host, QObject *parent = nullptr);
    ~ScreenshotController() override; // espera os workers de estado

    // Uma captura por vez: um segundo pedido durante outra termina na hora (cancelado).
    void start(const ScreenshotRequest &request, const Done &done);
    bool isBusy() const { return m_busy; }
    // Os overlays abertos (captura interativa), para os testes.
    QList<CaptureOverlay *> overlays() const;
    // As capturas fixadas na tela (vivem até serem fechadas ou o Kai sair).
    QList<PinWindow *> pins() const;
    CaptureSession *session() const;
    // Os testes injetam telas falsas.
    void setBackendFactory(const std::function<std::unique_ptr<engine::CaptureBackend>(QString *)> &factory);

private:
    void capture();
    void handleCaptured(const engine::CaptureResult &result);
    void recognize(const QImage &image);
    void exportAndFinish(const engine::CaptureResult &result, const QString &screenLabel);
    void openOverlays(const engine::CaptureResult &result);
    void closeOverlays();
    void hideOverlays();
    void showOverlays(const QString &message);
    void runAction(CaptureAction action);
    QString baseName(const QRect &selection) const;
    bool ensureSaveDir(core::ScreenshotSettings &settings);
    void loadState();
    void saveState();
    void pin(const QImage &image, double scale, const QPoint &position);
    QString captureMode() const;
    QString targetScreenName() const;
    void finish(const ScreenshotOutcome &outcome);
    void fail(ScreenshotOutcome::Code code, const QString &messageKey);

    Host m_host;
    ScreenshotRequest m_request;
    Done m_done;
    bool m_busy = false;
    std::function<std::unique_ptr<engine::CaptureBackend>(QString *)> m_factory;
    std::unique_ptr<engine::CaptureBackend> m_backend;
    std::unique_ptr<CaptureSession> m_session;
    // QPointer: com um diálogo modal aberto eles são filhos dele, que pode apagá-los primeiro.
    std::vector<QPointer<CaptureOverlay>> m_overlays;
    bool m_exporting = false;
    QList<QPointer<PinWindow>> m_pins;
};

} // namespace kai::ui
