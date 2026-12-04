#pragma once

#include <QDateTime>
#include <QString>

#include <optional>

namespace kai::core {

// Preferências (settings.json, objeto "updates").
struct UpdateSettings {
    // Busca diária por conta própria: só se o usuário ligar (docs/philosophy.md).
    bool autoCheck = false;
    // Vazio = segue a versão que está rodando (beta vê betas).
    std::optional<bool> includeBetas;
};

// Estado LOCAL da busca de atualização (<config>/update-state.json). Fora do settings.json: não entra em exportação e o
// OK das Configurações não o sobrescreve.
struct UpdateState {
    QString skippedVersion;
    QDateTime lastCheck;
    QString lastResult; // "up_to_date", "available:<versão>" ou "error:<código>"
};

// Caminhos dentro da pasta de configuração.
QString updateStatePath(const QString &configDir);
QString updateCachePath(const QString &configDir);

// Arquivo ausente ou corrompido vira estado vazio.
UpdateState loadUpdateState(const QString &path);
bool saveUpdateState(const QString &path, const UpdateState &state);

} // namespace kai::core
