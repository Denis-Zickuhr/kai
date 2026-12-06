#pragma once

#include <QColor>
#include <QFontMetrics>
#include <QLabel>

#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

enum class HookPhase { Pre, Post, Cleanup };

// Etiqueta colorida da fase de um hook: Antes (verde), Depois (amarelo), Limpeza (vermelho).
inline QLabel *makeHookPhaseChip(HookPhase phase, QWidget *parent)
{
    namespace tk = utils::tokens;
    const char *key = "hooks_editor.tag.pre";
    QColor color(tk::successFg());
    if (phase == HookPhase::Post) {
        key = "hooks_editor.tag.post";
        color = QColor(tk::warningFg());
    } else if (phase == HookPhase::Cleanup) {
        key = "hooks_editor.tag.cleanup";
        color = QColor(tk::errorFg());
    }
    const QString text = utils::tr(QString::fromLatin1(key));
    auto *chip = new QLabel(text, parent);
    chip->setObjectName(QStringLiteral("hookPhaseChip"));
    chip->setAlignment(Qt::AlignCenter);
    chip->setStyleSheet(QStringLiteral(
        "QLabel { background-color: rgba(%1,%2,%3,40); color: %4; border: none; border-radius: %5px;"
        " padding: 1px %6px; font-size: %7pt; font-weight: 600; }")
        .arg(color.red()).arg(color.green()).arg(color.blue()).arg(color.name())
        .arg(tk::radiusSm()).arg(tk::space(2)).arg(tk::fontSizeSmallPt()));
    // O sizeHint do QLabel não conta o padding do estilo antes de ele ser exibido: a largura é medida aqui.
    QFont font = chip->font();
    font.setPointSizeF(tk::fontSizeSmallPt());
    font.setWeight(QFont::DemiBold);
    chip->setMinimumWidth(QFontMetrics(font).horizontalAdvance(text) + 2 * tk::space(2) + tk::space(1));
    chip->setMaximumHeight(QFontMetrics(font).height() + tk::space(2));
    return chip;
}

} // namespace kai::ui
