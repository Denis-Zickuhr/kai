#pragma once

#include <QString>
#include <QVector>

namespace kai::core {

// Terminal fixado pelo usuário: reabre com o Kai, na pasta em que estava. Estado LOCAL
// (<config>/pinned-terminals.json): não entra em exportação nem em projeto.
struct PinnedTerminal {
    QString profile;
    QString cwd; // vazio = a pasta inicial do perfil
    QString name; // vazio = o nome automático
};

QString pinnedTerminalsPath(const QString &configDir);

// Arquivo ausente ou corrompido vira lista vazia.
QVector<PinnedTerminal> loadPinnedTerminals(const QString &path);
bool savePinnedTerminals(const QString &path, const QVector<PinnedTerminal> &terminals);

} // namespace kai::core
