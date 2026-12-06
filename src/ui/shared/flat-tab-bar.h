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

protected:
    QSize tabSizeHint(int index) const override;
    void paintEvent(QPaintEvent *event) override;
};

// QTabWidget que usa a FlatTabBar (setTabBar é protegido).
class FlatTabWidget : public QTabWidget {
    Q_OBJECT

public:
    explicit FlatTabWidget(QWidget *parent = nullptr);
};

} // namespace kai::ui
