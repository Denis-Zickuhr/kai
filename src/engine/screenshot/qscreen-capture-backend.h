#pragma once

#include "engine/screenshot/capture-backend.h"

namespace kai::engine {

// X11 e Windows: QScreen::grabWindow por tela (a única etapa que precisa da thread da UI).
class QScreenCaptureBackend : public CaptureBackend {
    Q_OBJECT

public:
    using CaptureBackend::CaptureBackend;
    void capture(const QStringList &screenNames) override;
};

} // namespace kai::engine
