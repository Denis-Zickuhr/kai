#pragma once

#include <QByteArray>
#include <QPoint>
#include <QString>
#include <QtGlobal>
#include <functional>

class QWidget;

namespace kai::ui {

// Windows: dá a uma janela SEM moldura (a principal, com a barra de título própria) o comportamento nativo de janela:
// encostar nas bordas/cantos da tela (snap), Win+setas, arrastar da barra para restaurar, redimensionar pelas bordas e
// duplo clique para maximizar. Faz isso devolvendo ao sistema as bordas (WS_THICKFRAME) e respondendo ao teste de
// posição do mouse (WM_NCHITTEST), sem desenhar moldura alguma. Fora do Windows não faz nada (retorna false).
//
// `enableNativeSnap` aplica os estilos à janela nativa (já criada); chamar de novo é inofensivo.
bool enableNativeSnap(QWidget *window);

// Maximizada, a janela tem de ocupar só a área útil. O WM_GETMINMAXINFO abaixo garante isso quando o maximizar
// acontece com o snap já ligado; aberta já maximizada, ela ficava sobrando pela espessura da borda em cada lado.
void fitMaximizedToWorkArea(QWidget *window);

// Chamar de QWidget::nativeEvent. `isCaptionAt` recebe um ponto em coordenadas da janela (lógicas) e diz se ele é a área
// de arrastar da barra de título (vazia, sem botão nem menu). Devolve true quando tratou a mensagem.
bool handleNativeSnapMessage(QWidget *window, const QByteArray &eventType, void *message, qintptr *result,
                             const std::function<bool(const QPoint &)> &isCaptionAt);

// Windows: traz a janela ao primeiro plano mesmo quando o pedido vem de um hotkey global (processo em segundo plano),
// caso em que SetForegroundWindow falha em silêncio: a janela desminimiza mas não vem à frente nem recebe o foco.
// Anexar a thread de input à do processo em primeiro plano (AttachThreadInput) faz o Windows tratá-las como uma só
// para a permissão de foreground. Fora do Windows não faz nada.
void forceForegroundWindow(QWidget *window);

// Uma linha de diagnóstico com as medidas que o Windows enxerga (janela, cliente, monitor, área de trabalho, DPI) ao lado das
// do Qt: a comparação mostra de onde vem um deslocamento de alguns pixels. Fora do Windows devolve só as do Qt.
QString describeWindowGeometry(const QWidget *window);

} // namespace kai::ui
