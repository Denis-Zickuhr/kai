#pragma once

#include <QTabBar>
#include <QTabWidget>

namespace kai::ui {

// Barra de abas que, nas laterais (West/East), desenha ícone e texto na horizontal, lado a lado, como as linhas da
// Saída. O Qt gira o texto nessas posições e o QSS ainda impõe a largura da guia: aqui a guia é desenhada à mão.
// Em cima/embaixo é um QTabBar comum (o estilo vem do QSS de flatTabBarQss).
class FlatTabBar : public QTabBar {
    Q_OBJECT

public:
    explicit FlatTabBar(QWidget *parent = nullptr);

    bool isSide() const;

    // Largura das guias laterais: automática (a do maior texto) ou fixa e redimensionável arrastando a borda
    // voltada para o conteúdo. Só vale em West/East.
    void setSideWidth(bool autoWidth, int width);
    bool sideAutoWidth() const { return m_autoWidth; }
    int sideWidth() const { return m_width; }

signals:
    void sideWidthChanged(int width);

protected:
    QSize tabSizeHint(int index) const override;
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    bool canResize() const;
    bool onResizeEdge(const QPoint &pos) const;
    void relayout();

    bool m_autoWidth = true;
    int m_width = 140;
    bool m_resizing = false;
};

// QTabWidget que usa a FlatTabBar (setTabBar é protegido).
class FlatTabWidget : public QTabWidget {
    Q_OBJECT

public:
    explicit FlatTabWidget(QWidget *parent = nullptr);
};

} // namespace kai::ui
