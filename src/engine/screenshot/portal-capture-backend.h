#pragma once

#include <QDBusObjectPath>
#include <QTimer>
#include <QVariantMap>

#include "engine/screenshot/capture-backend.h"

class QThread;

namespace kai::engine {

// Wayland: pede a imagem ao xdg-desktop-portal (org.freedesktop.portal.Screenshot). Tudo assíncrono.
class PortalCaptureBackend : public CaptureBackend {
    Q_OBJECT

public:
    explicit PortalCaptureBackend(QObject *parent = nullptr);
    ~PortalCaptureBackend() override;

    // Sem posição global do ponteiro no Wayland: a tela do modo "atual" é escolhida no overlay.
    bool pointerKnown() const override { return false; }
    void capture(const QStringList &screenNames) override;
    void setTimeoutMs(int ms) { m_timeout.setInterval(ms); }

private slots:
    void handleResponse(uint response, const QVariantMap &results);

private:
    void listen(const QString &requestPath);
    void stopListening();
    void fail(const QString &reasonKey, const QString &detail);
    void load(const QString &path);

    QStringList m_names;
    QStringList m_paths; // objetos Request assinados
    QTimer m_timeout;
    QThread *m_loader = nullptr;
    bool m_pending = false;
};

} // namespace kai::engine
