#pragma once

#include <QFrame>
#include <QHash>
#include <QVector>

#include <functional>

#include "core/terminal-actions.h"

class QToolButton;
class QVBoxLayout;

namespace kai::ui {

// Caixa flutuante no canto inferior direito da Saída (acima do campo de resposta) com as ações que o comando mostrado
// emitiu (`[KAI:...]`). As que vieram de um hook levam o nome dele. Só clicar age: nada roda sozinho.
class ActionsOverlay : public QWidget {
    Q_OBJECT

public:
    explicit ActionsOverlay(QWidget *host);

    // Rodapé do host que a caixa não pode cobrir (o campo de resposta).
    void setFooter(QWidget *footer);
    void reset(const QString &mainId);
    // `sourceId`/`sourceName` só valem quando a ação veio de um hook (vazios = do próprio comando).
    void addAction(const QString &mainId, const QString &sourceId, const QString &sourceName,
                   const core::TerminalAction &action);
    // O processo recebeu uma resposta digitada: as respostas efêmeras dele já não valem.
    void consumeReplies(const QString &mainId, const QString &sourceId);
    // O processo terminou: nenhuma resposta (nem as `:keep`) tem para onde ir.
    void closeReplies(const QString &mainId, const QString &sourceId);
    void showCommand(const QString &commandId);

    int actionCount(const QString &mainId) const { return m_runs.value(mainId).entries.size(); }

signals:
    // `mainId`: de onde a ação deve herdar pasta e ambiente ao rodar.
    // `values`: o digitado nas caixinhas, na ordem de core::actionInputs.
    void actionTriggered(const QString &mainId, const QString &sourceId, const kai::core::TerminalAction &action,
                         const QStringList &values);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Entry {
        QString sourceId;
        QString sourceName;
        core::TerminalAction action;
        QStringList values;
    };
    struct Run {
        QVector<Entry> entries;
        bool expanded = false;
    };

    void removeIf(const QString &mainId, const std::function<bool(const Entry &)> &matches);
    void refresh();
    void rebuild();
    void reposition();

    QHash<QString, Run> m_runs;
    QString m_current;
    QWidget *m_footer = nullptr;
    QFrame *m_box = nullptr;
    QVBoxLayout *m_rows = nullptr;
    QToolButton *m_collapsedButton = nullptr;
};

} // namespace kai::ui
