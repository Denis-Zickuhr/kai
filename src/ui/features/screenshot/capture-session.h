#pragma once

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QStringList>

#include <optional>

class QPainter;

#include "core/capture-selection.h"
#include "core/screenshot-settings.h"
#include "core/virtual-desktop-layout.h"
#include "engine/screenshot/annotation-document.h"
#include "engine/screenshot/annotation-renderer.h"
#include "engine/screenshot/capture-backend.h"

namespace kai::ui {

// O que o usuário pediu para fazer com a seleção.
enum class CaptureAction { Primary, Copy, Save, SaveAs, Pin, Open };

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

    // Modo "tela atual" sem posição do ponteiro: o primeiro overlay que vê o mouse fica com a captura.
    void waitForScreen() { m_waitingScreen = true; }
    void pointerEntered(int screenIndex);
    int pickedScreen() const { return m_picked; }
    bool hasPickedScreen() const { return m_hasPicked; }

    // --- anotação ---
    engine::AnnotationDocument &document() { return m_document; }
    engine::AnnotationTool tool() const { return m_tool; }
    void setTool(engine::AnnotationTool tool);
    QColor color() const { return m_color; }
    void setColor(const QColor &color); // entra nas recentes
    int thickness() const { return m_thickness; }
    void setThickness(int thickness);
    double opacity() const { return m_opacity; }
    void setOpacity(double opacity);
    QStringList recentColors() const { return m_recent; }
    void setRecentColors(const QStringList &colors) { m_recent = colors.mid(0, 8); }
    QString stamp() const { return m_stamp; }
    void setStamp(const QString &name);
    // O item em construção (arrasto ou texto sendo digitado).
    std::optional<engine::Annotation> &draft() { return m_draft; }
    void commitDraft();
    // Pinta as anotações (e o rascunho) num painter em coordenadas do canvas.
    void paintAnnotations(QPainter &painter) const;

    void notifyChanged() { emit changed(); }
    void request(CaptureAction action) { emit actionRequested(action); }
    void cancel() { emit cancelled(); }

signals:
    void changed();
    void actionRequested(kai::ui::CaptureAction action);
    void screenPicked(int screenIndex);
    void cancelled();

private:
    engine::CaptureResult m_capture;
    core::VirtualDesktopLayout m_layout;
    core::ScreenshotSettings m_settings;
    core::CaptureSelection m_selection;
    QPoint m_cursor{-1, -1};
    bool m_waitingScreen = false;
    int m_picked = 0;
    bool m_hasPicked = false;
    engine::AnnotationDocument m_document;
    engine::AnnotationTool m_tool = engine::AnnotationTool::Select;
    QColor m_color;
    int m_thickness;
    double m_opacity = 1.0;
    QStringList m_recent;
    QString m_stamp = QStringLiteral("check");
    engine::StampPainter m_stampPainter;
    std::optional<engine::Annotation> m_draft;
};

} // namespace kai::ui
