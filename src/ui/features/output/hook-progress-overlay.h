#pragma once

#include <QDateTime>
#include <QFrame>
#include <QHash>
#include <QPointer>
#include <QVector>

#include "engine/execution-pipeline.h"

class QLabel;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace kai::ui {

// Barras flutuantes no canto da saída (busca, controles do JSON, destacar do KIP): as caixas de hooks e de ações ficam abaixo.
bool isFloatingBar(const QWidget *w);
int floatingBarsBottom(const QWidget *host);

// Andamento dos hooks de todos os comandos, dividido entre as caixas (Saída principal, destacada e painéis).
class HookProgressStore : public QObject {
    Q_OBJECT

public:
    using QObject::QObject;

    struct Entry {
        QString hookId;
        QString name;
        engine::PipelineStage stage = engine::PipelineStage::PreHooks;
        engine::HookState state = engine::HookState::Pending;
        QDateTime startedAt;
        qint64 elapsedMs = -1;
        bool interactive = false;
        bool prompting = false;
        bool expand = false; // marcado como "Mostrar execução"
    };
    struct Run {
        QVector<Entry> entries;
        bool expanded = false;
    };

    QHash<QString, Run> runs;

signals:
    void changed(const QString &mainId);
};

// Caixa flutuante sobre a Saída com o andamento dos hooks do comando mostrado: nome, fase, tempo, aviso de entrada
// e botão para abrir a saída do hook. Recolhida, vira um botão; só o usuário recolhe.
class HookProgressOverlay : public QWidget {
    Q_OBJECT

public:
    // Sem `store`, a caixa cria o seu.
    explicit HookProgressOverlay(QWidget *host, HookProgressStore *store = nullptr);

    HookProgressStore *store() const { return m_store; }

    void reset(const QString &mainId);
    void setHookState(const QString &mainId, const QString &hookId, const QString &name, engine::PipelineStage stage,
                      engine::HookState state, bool needsInput, bool expand = false);
    // A execução acabou: pre/post que não chegaram a rodar saem como pulados.
    void finishRun(const QString &mainId);
    // Saída de um hook em execução: detecta um prompt esperando resposta.
    void noteOutput(const QString &hookId, const QString &text);
    // De qual comando mostrar os hooks (o conectado à Saída).
    void showCommand(const QString &commandId);

    bool isExpanded() const { return m_expanded; }
    static bool looksLikePrompt(const QString &text);

signals:
    void openRequested(const QString &hookId);
    // Mostrar o comando do hook na lista (cleanup não tem saída).
    void commandRequested(const QString &hookId);
    void skipRequested(const QString &hookId);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    using Entry = HookProgressStore::Entry;
    using Run = HookProgressStore::Run;

    void refresh();
    void rebuild();
    void reposition();
    void updateTimes();
    int topOffset() const;
    void watchBars();
    int boxWidth() const;
    static bool isActive(const Run &run);

    QPointer<HookProgressStore> m_store;
    QString m_current;
    bool m_expanded = false;
    QFrame *m_box = nullptr;
    QVBoxLayout *m_rows = nullptr;
    QToolButton *m_collapsedButton = nullptr;
    QVector<QLabel *> m_timeLabels; // paralelo às entradas mostradas
    QTimer *m_tick = nullptr;
};

} // namespace kai::ui
