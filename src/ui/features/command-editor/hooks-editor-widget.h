#pragma once

#include <QStringList>
#include <QVector>
#include <QWidget>

#include "core/models.h"

namespace kai::ui {

class DraggableTableWidget;

// Hooks do comando/pasta no padrão dos parâmetros: tabela só de leitura (arrastar, nome, chips das fases,
// lápis/lixeira) e um formulário por linha (comando, fases em seleção múltipla, oculto). A ordem das linhas é a
// ordem de execução dentro de cada fase. O modelo continua core::Hooks.
class HooksEditorWidget : public QWidget {
    Q_OBJECT

public:
    struct Row {
        QString commandId;
        bool pre = false;
        bool post = false;
        bool cleanup = false;
        bool hidden = false;
        bool expanded = false;
    };

    explicit HooksEditorWidget(QWidget *parent = nullptr);

    // Oferecidos primeiro no formulário (comandos da mesma pasta).
    void setAvailableCommands(const QVector<core::Command> &availableCommands);
    // Universo completo (todas as pastas, sem o comando atual), oferecido depois.
    void setAllAvailableCommands(const QVector<core::Command> &allCommands);

    void setHooks(const core::Hooks &hooks);
    core::Hooks hooks() const;
    // Total de hooks nas 3 fases (badge do CollapsibleSectionCard).
    int totalCount() const;
    QVector<Row> rows() const { return m_rows; }
    // Mesmo efeito de arrastar a linha `fromRow` para antes de `toRow`.
    void moveRow(int fromRow, int toRow);
    void removeRow(int row);

public slots:
    void handleAddRowClicked();

signals:
    void changed();

private:
    void rebuildTable();
    bool editRow(Row &row, int index);
    QVector<core::Command> candidates() const;
    QString commandName(const QString &id) const;

    DraggableTableWidget *m_table = nullptr;
    QVector<core::Command> m_availableCommands;
    QVector<core::Command> m_allCommands;
    QVector<Row> m_rows;
    // Sem edição, hooks() devolve exatamente o que entrou (fases com ordens diferentes não são reordenadas).
    core::Hooks m_original;
    bool m_edited = false;
};

} // namespace kai::ui
