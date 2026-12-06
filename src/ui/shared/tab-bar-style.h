#pragma once

#include "utils/design-tokens.h"

#include <QString>
#include <QTabWidget>

namespace kai::ui {

// Altura padrão de uma barra de abas/ações: a mesma do cabeçalho da Saída e das barras de ação (o MainWindow
// pode passar a altura medida, ver MainWindow::syncPanelBarHeights).
inline int standardTabBarHeight()
{
    namespace tk = kai::utils::tokens;
    return tk::controlHeight() + tk::space(2);
}

// Estilo único das abas planas (tool window da JetBrains): só texto, sublinhado no accent na aba selecionada,
// mesma altura/recuo/fonte em qualquer barra. A altura do ::tab é a da barra menos o sublinhado, para ele
// encostar na base. Raio 0 de propósito: aba com sublinhado não tem canto arredondado.
inline QString flatTabBarQss(int barHeight, QTabWidget::TabPosition position = QTabWidget::North)
{
    namespace tk = kai::utils::tokens;
    constexpr int kUnderline = 2;
    // O sublinhado fica na borda voltada para o conteúdo; nas laterais a "altura" da aba vira a largura.
    QString side;
    QString size;
    QString padding;
    switch (position) {
    case QTabWidget::South:
        side = QStringLiteral("top");
        size = QStringLiteral("height: %1px;").arg(barHeight - kUnderline);
        padding = QStringLiteral("0px %1px");
        break;
    case QTabWidget::West:
        side = QStringLiteral("right");
        padding = QStringLiteral("0px %1px");
        break;
    case QTabWidget::East:
        side = QStringLiteral("left");
        padding = QStringLiteral("0px %1px");
        break;
    case QTabWidget::North:
    default:
        side = QStringLiteral("bottom");
        size = QStringLiteral("height: %1px;").arg(barHeight - kUnderline);
        padding = QStringLiteral("0px %1px");
        break;
    }
    return QStringLiteral(
        "QTabBar { background: transparent; border: none; margin: 0px; padding: 0px; }"
        "QTabBar::tab {"
        "   background: transparent;"
        "   color: %1;"
        "   border: none;"
        "   border-%7: %2px solid transparent;"
        "   border-radius: 0px;"
        "   padding: %3;"
        "   margin: 0px;"
        "   %8"
        "   font-size: %6pt;"
        "   font-weight: 500;"
        "}"
        "QTabBar::tab:hover:!selected { color: %4; }"
        "QTabBar::tab:selected {"
        "   color: %4;"
        "   border-%7: %2px solid %5;"
        "}")
        .arg(tk::tabInactiveFg())
        .arg(kUnderline)
        .arg(padding.arg(tk::space(3)))
        .arg(tk::fg())
        .arg(tk::accent())
        .arg(tk::fontSizePt())
        .arg(side)
        .arg(size);
}

} // namespace kai::ui
