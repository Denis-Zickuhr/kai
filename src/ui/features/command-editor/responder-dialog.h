#pragma once

#include <QDialog>

#include "core/models.h"

class QCheckBox;
class QLabel;
class QLineEdit;
class QMenu;
class QPlainTextEdit;
class QSpinBox;

namespace kai::ui {

// Formulário de um auto-responsor: menu de inserção para a resposta (grupos, variáveis, escolhas e teclas de listas) e
// um teste ao vivo da condição contra uma saída de exemplo.
class ResponderDialog : public QDialog {
    Q_OBJECT

public:
    explicit ResponderDialog(const core::OutputResponder &responder, QWidget *parent = nullptr);

    core::OutputResponder responder() const;

private:
    QMenu *buildInsertMenu();
    // Insere na resposta; [selectFrom, selectFrom+selectLen) fica selecionado para sobrescrever.
    void insert(const QString &text, int selectFrom = -1, int selectLen = 0);
    void updateTest();

    QLineEdit *m_name = nullptr;
    QLineEdit *m_pattern = nullptr;
    QLineEdit *m_response = nullptr;
    QPlainTextEdit *m_sample = nullptr;
    QLabel *m_result = nullptr;
    QCheckBox *m_enabled = nullptr;
    QCheckBox *m_asAction = nullptr;
    QCheckBox *m_limit = nullptr;
    QSpinBox *m_max = nullptr;
};

} // namespace kai::ui
