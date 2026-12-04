#pragma once

#include <QPixmap>
#include <QTimer>
#include <QWidget>

#include "ui/features/screenshot/capture-session.h"

namespace kai::ui {

class CaptureToolbar;

// Cobre UMA tela com a imagem congelada. Toda a lógica vive na CaptureSession, em coordenadas do canvas.
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    CaptureOverlay(CaptureSession *session, int screenIndex);

    int screenIndex() const { return m_index; }
    // Mostra cobrindo a tela e pega o teclado.
    void present(bool takeKeyboard);
    // Solta/retoma o teclado enquanto um popup ou diálogo precisa digitar.
    void releaseForPopup(QWidget *popup);
    void openStampPicker();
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
    void wheelEvent(QWheelEvent *event) override;

private:
    QPoint canvasPoint(const QMouseEvent *event) const;
    QRectF toLocal(const QRect &canvas) const;
    int handleTolerance() const;
    void updateCursorShape(const QPoint &canvas);
    void paintChip(QPainter &painter, const QString &text, const QPointF &anchor) const;
    void paintMagnifier(QPainter &painter) const;
    bool editingText() const;
    bool handleTextKey(QKeyEvent *event);
    bool handleToolKey(QKeyEvent *event);
    void pressTool(const QPoint &point);
    void dragTool(const QPoint &point, bool constrain);
    void placeToolbar();

    CaptureSession *m_session;
    int m_index;
    QPixmap m_frozen;
    QString m_message;
    CaptureToolbar *m_toolbar = nullptr;
    bool m_drawing = false;
    QString m_thicknessText; // indicador temporário
    QTimer m_thicknessTimer;
};

} // namespace kai::ui
