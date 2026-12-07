#pragma once

#include <QPixmap>
#include <QTimer>
#include <QWidget>

#include "ui/features/screenshot/capture-session.h"

namespace kai::ui {

class CaptureTextEditor;
class CaptureToolbar;

// Cobre UMA tela com a imagem congelada. Toda a lógica vive na CaptureSession, em coordenadas do canvas.
class CaptureOverlay : public QWidget {
    Q_OBJECT

public:
    CaptureOverlay(CaptureSession *session, int screenIndex);

    int screenIndex() const { return m_index; }
    // A lupa só aparece enquanto se escolhe a região (ou a cor).
    bool magnifierVisible() const;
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
    bool eventFilter(QObject *watched, QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    QPoint canvasPoint(const QMouseEvent *event) const;
    QRectF toLocal(const QRect &canvas) const;
    int handleTolerance() const;
    void updateCursorShape(const QPoint &canvas);
    void paintChip(QPainter &painter, const QString &text, const QPointF &anchor) const;
    void paintMagnifier(QPainter &painter) const;
    void syncTextEditor();
    QCursor toolCursor() const;
    bool handleToolKey(QKeyEvent *event);
    void pressTool(const QPoint &point);
    void dragTool(const QPoint &point, bool constrain);
    void placeToolbar();

    CaptureSession *m_session;
    int m_index;
    QPixmap m_frozen;
    QString m_message;
    CaptureToolbar *m_toolbar = nullptr;
    CaptureTextEditor *m_editor = nullptr;
    bool m_movingText = false;
    bool m_textMoved = false;
    bool m_resizingImage = false;
    QPointF m_resizeFixed; // o canto oposto ao arrastado
    QPointF m_textGrab; // do canto do texto até o ponteiro
    bool m_drawing = false;
    QString m_thicknessText; // indicador temporário
    QTimer m_thicknessTimer;
};

} // namespace kai::ui
