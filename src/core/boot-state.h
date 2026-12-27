#pragma once

#include <QString>

namespace kai::core {

// Estado LOCAL do boot (<config>/boot-state.json): fora do settings.json, não entra em exportação e o OK das
// Configurações não o sobrescreve.
struct BootState {
    // Última versão em que o usuário não tinha novidades pendentes; vazio = nunca registrada.
    QString lastBootVersion;
};

QString bootStatePath(const QString &configDir);

// Arquivo ausente ou corrompido vira estado vazio.
BootState loadBootState(const QString &path);
bool saveBootState(const QString &path, const BootState &state);

// Mostrar "Novidades"? Só quando a versão subiu. Sem registro, vale a existência de dados: quem já usava o Kai
// atualizou de uma versão que não gravava o estado; uma instalação limpa vê as boas-vindas.
bool hasVersionBump(const BootState &state, const QString &current, bool hasUserData);

} // namespace kai::core
