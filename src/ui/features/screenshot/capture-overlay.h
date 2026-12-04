#pragma once

#include <QPixmap>
#include <QWidget>

#include "ui/features/screenshot/capture-session.h"

namespace kai::ui {

// Cobre UMA tela com a imagem congelada. Toda a lógica vive na CaptureSession, em coordenadas do canvas.
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    CaptureOverlay(CaptureSession *session, int screenIndex);

    int screenIndex() const { return m_index; }
    // Mostra cobrindo a tela e pega o teclado.
    void present(bool takeKeyboard);
    // Mensagem curta no rodapé (ex.: erro ao salvar).
    void setMessage(const QString &message);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    QPoint canvasPoint(const QMouseEvent *event) const;
    QRectF toLocal(const QRect &canvas) const;
    int handleTolerance() const;
    void updateCursorShape(const QPoint &canvas);
    void paintChip(QPainter &painter, const QString &text, const QPointF &anchor) const;
    void paintMagnifier(QPainter &painter) const;

    CaptureSession *m_session;
    int m_index;
    QPixmap m_frozen;
    QString m_message;
};

} // namespace kai::ui
