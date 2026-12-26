#pragma once

#include <QString>
#include <QVector>

namespace kai::ui {

// Um destaque de versão: ícone Lucide, textos (chaves i18n) e o tópico da Ajuda que explica.
struct ReleaseHighlight {
    QString icon;
    QString titleKey;
    QString bodyKey;
    QString helpTopic;
    bool beta = false; // etiqueta "Beta" no card
};

struct ReleaseNotes {
    QString version; // X.Y.Z (os betas acumulam na versão que preparam)
    QVector<ReleaseHighlight> highlights;
};

// Da mais nova para a mais antiga. Ao abrir uma versão nova, acrescente a entrada no topo.
const QVector<ReleaseNotes> &releaseNotes();

} // namespace kai::ui
