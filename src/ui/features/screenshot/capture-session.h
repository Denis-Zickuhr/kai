#pragma once

#include <QObject>
#include <QPointF>

#include "core/capture-selection.h"
#include "core/screenshot-settings.h"
#include "core/virtual-desktop-layout.h"
#include "engine/screenshot/capture-backend.h"

namespace kai::ui {

// O que o usuário pediu para fazer com a seleção.
enum class CaptureAction { Primary, Copy, Save, SaveAs };

// Estado compartilhado pelos overlays de uma captura (um por tela): imagem congelada e seleção, no canvas.
class CaptureSession : public QObject {
    Q_OBJECT

public:
    CaptureSession(const engine::CaptureResult &capture, const core::ScreenshotSettings &settings,
                   QObject *parent = nullptr);

    const engine::CaptureResult &capture() const { return m_capture; }
    const core::VirtualDesktopLayout &layout() const { return m_layout; }
    const core::ScreenshotSettings &settings() const { return m_settings; }
    core::CaptureSelection &selection() { return m_selection; }
    QPoint cursor() const { return m_cursor; } // no canvas
    void setCursor(const QPoint &canvasPoint);
    // Ponto global (lógico) -> canvas, pela tela que o contém (ou a mais próxima).
    QPointF canvasFromGlobal(const QPointF &global) const;

    void notifyChanged() { emit changed(); }
    void request(CaptureAction action) { emit actionRequested(action); }
    void cancel() { emit cancelled(); }

signals:
    void changed();
    void actionRequested(kai::ui::CaptureAction action);
    void cancelled();

private:
    engine::CaptureResult m_capture;
    core::VirtualDesktopLayout m_layout;
    core::ScreenshotSettings m_settings;
    core::CaptureSelection m_selection;
    QPoint m_cursor{-1, -1};
};

} // namespace kai::ui
