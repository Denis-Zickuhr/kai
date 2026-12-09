#pragma once

#include <QtGlobal>

class QPainter;
class QWidget;

namespace kai::ui {

// Fio de luz na borda de cima de um cartão ("panelCard"): a luz do app vem de cima. Cor em tokens::lightEdge().
void installCardLight(QWidget *card);
// O mesmo fio, para quem já se pinta à mão (a faixa de abas é a borda de cima do painel).
void paintCardLight(QPainter &painter, int width, qreal leftRadius, qreal rightRadius);

} // namespace kai::ui
