#pragma once

#include <QFrame>
#include <QHash>
#include <QVector>

#include "core/terminal-actions.h"

class QToolButton;
class QVBoxLayout;

namespace kai::ui {

// Caixa flutuante sobre a Saída com as ações que o comando mostrado emitiu (`[KAI:...]`), logo abaixo da caixa de
// hooks. As que vieram de um hook levam o nome dele. Só clicar age: nada roda sozinho.
class ActionsOverlay : public QWidget {
    Q_OBJECT

public:
    explicit ActionsOverlay(QWidget *host);

    // Caixa de hooks acima: esta fica logo abaixo dela quando ela está visível.
    void setAnchor(QWidget *anchor);
    void reset(const QString &mainId);
    // `sourceId`/`sourceName` só valem quando a ação veio de um hook (vazios = do próprio comando).
    void addAction(const QString &mainId, const QString &sourceId, const QString &sourceName,
                   const core::TerminalAction &action);
    void showCommand(const QString &commandId);

    int actionCount(const QString &mainId) const { return m_runs.value(mainId).entries.size(); }

signals:
    // `mainId`: de onde a ação deve herdar pasta e ambiente ao rodar.
    void actionTriggered(const QString &mainId, const QString &sourceId, const kai::core::TerminalAction &action);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Entry {
        QString sourceId;
        QString sourceName;
        core::TerminalAction action;
    };
    struct Run {
        QVector<Entry> entries;
        bool expanded = false;
    };

    void refresh();
    void rebuild();
    void watchBars();
    void reposition();

    QHash<QString, Run> m_runs;
    QString m_current;
    QWidget *m_anchor = nullptr;
    QFrame *m_box = nullptr;
    QVBoxLayout *m_rows = nullptr;
    QToolButton *m_collapsedButton = nullptr;
};

} // namespace kai::ui
