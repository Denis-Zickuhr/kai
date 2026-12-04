#pragma once

#include "engine/screenshot/capture-backend.h"

namespace kai::engine {

// Testes e desenvolvimento sem tela real (WSLg): devolve as telas que recebeu, ou monta-as a partir de
// KAI_SCREENSHOT_FAKE_IMAGE e KAI_SCREENSHOT_FAKE_SCREENS ("x,y,LxA@escala;...").
class FakeCaptureBackend : public CaptureBackend {
    Q_OBJECT

public:
    explicit FakeCaptureBackend(const CaptureResult &screens, QObject *parent = nullptr);
    static CaptureResult fromEnvironment(const QString &imagePath, const QString &screensSpec);
    void capture(const QStringList &screenNames) override;

private:
    CaptureResult m_screens;
};

} // namespace kai::engine
