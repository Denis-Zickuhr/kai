#pragma once

#include <QImage>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>

#include "core/virtual-desktop-layout.h"
#include "engine/screenshot/session-detect.h"

namespace kai::engine {

struct ScreenGrab {
    core::ScreenInfo info;
    QImage image; // pixels físicos
};

struct CaptureResult {
    QVector<ScreenGrab> screens;

    core::VirtualDesktopLayout layout() const;
    // Os pixels originais de uma região do canvas (buracos transparentes).
    QImage region(const core::VirtualDesktopLayout &layout, const QRect &canvasRect) const;
};

// Congela telas. Assíncrono por contrato: o resultado sempre chega por sinal, depois do retorno de capture().
class CaptureBackend : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;
    // false onde não se sabe sob qual tela está o ponteiro (portal).
    virtual bool pointerKnown() const { return true; }
    // Nomes de tela (QScreen::name); vazio = todas.
    virtual void capture(const QStringList &screenNames) = 0;

signals:
    void captured(const kai::engine::CaptureResult &result);
    void failed(const QString &reasonKey, const QString &detail); // chave i18n "screenshot.error.*"
};

// O backend desta sessão; nullptr onde não há captura (a chave do motivo vai em `unavailableKey`).
std::unique_ptr<CaptureBackend> createCaptureBackend(SessionKind session, QString *unavailableKey,
                                                     QObject *parent = nullptr);

} // namespace kai::engine

Q_DECLARE_METATYPE(kai::engine::CaptureResult)
