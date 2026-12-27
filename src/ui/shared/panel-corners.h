#pragma once

class QWidget;

namespace kai::ui {

// Cantos arredondados do painel inteiro quando não há bordas: o que está dentro (lista, terminal, colunas de ações) é
// quadrado e pode aparecer de qualquer lado.
void installPanelCorners(QWidget *panel);

} // namespace kai::ui
