#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

#include <functional>

#include "core/update-state.h"
#include "engine/update-checker.h"

namespace kai::ui {

// Busca automática, DESLIGADA por padrão: no máximo uma vez a cada 24 h, a primeira um minuto depois da partida. Só
// consulta a lista de releases: nunca abre janela, baixa ou instala. Com a preferência desligada não toca na rede.
class UpdateAutoCheck : public QObject {
    Q_OBJECT

public:
    struct Context {
        std::function<core::UpdateSettings()> settings; // lidas a cada disparo
        engine::UpdateChecker::Options checker;
        QString currentVersion;
        QString stateFile;
    };

    explicit UpdateAutoCheck(const Context &context, QObject *parent = nullptr);

    void start(int firstDelayMs = 60 * 1000, int pollMs = 60 * 60 * 1000);
    // Os testes apontam para um servidor local.
    void setCheckerOptions(const engine::UpdateChecker::Options &options);
    // Republica o que já se sabe (preferência mudou, versão pulada, partida), sem rede.
    void refresh();

signals:
    // Versão nova conhecida; vazio = nada a mostrar.
    void availableChanged(const QString &version);

private:
    void tick();

    Context m_context;
    engine::UpdateChecker *m_checker = nullptr;
    QTimer m_timer;
    int m_pollMs = 0;
};

} // namespace kai::ui
