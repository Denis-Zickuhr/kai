#pragma once

#include <QImage>
#include <QWidget>

namespace kai::ui {

// A captura fixada na tela: arrastar move, roda = zoom, Ctrl+roda = opacidade, Esc ou duplo clique fecha.
// Não é lembrada entre sessões.
class PinWindow : public QWidget {
    Q_OBJECT

public:
    // `scale`: pixels físicos por unidade lógica da imagem.
    PinWindow(const QImage &image, double scale, const QPoint &position);

    double zoom() const { return m_zoom; }

signals:
    void copyRequested(const QImage &image);
    void saveRequested(const QImage &image);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    void applySize();

    QImage m_image;
    QSizeF m_baseSize;
    double m_zoom = 1.0;
    QPoint m_grab;
};

} // namespace kai::ui
