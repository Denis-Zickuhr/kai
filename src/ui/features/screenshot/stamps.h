#pragma once

#include <QString>
#include <QStringList>

#include "engine/screenshot/annotation-renderer.h"

namespace kai::ui {

// Nome do carimbo com o logo do Kai (os demais são nomes de ícones Lucide).
inline const QString kLogoStamp = QStringLiteral("kai-logo");

// A lista curada oferecida no seletor.
QStringList stampNames();
// Como o renderizador pinta um carimbo: ícone Lucide vetorial na cor pedida, ou o logo. Usável num worker.
engine::StampPainter makeStampPainter();

} // namespace kai::ui
