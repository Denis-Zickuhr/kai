#pragma once

#include <QByteArray>
#include <QWidget>

#include <functional>

class QDialog;
class QDialogButtonBox;
class QHBoxLayout;
class QPushButton;
class QTimer;

namespace kai::ui {

// Rodapé dos editores, o mesmo das Configurações: ? · OK · Cancelar · Aplicar. OK e Cancelar vêm do QDialogButtonBox
// (quem usa liga accepted/rejected); Aplicar só existe quando há o que gravar sem fechar (editar um item que já existe).
class EditorFooter : public QWidget {
    Q_OBJECT

public:
    EditorFooter(QDialog *dialog, const QString &helpTopic);
    ~EditorFooter() override;

    QDialogButtonBox *buttons() const { return m_buttons; }
    // Ação à esquerda, ao lado do "?" (excluir).
    void addSideButton(QWidget *button);
    // `state`: retrato do que seria gravado; `apply`: grava e devolve false se não deu (o Aplicar segue aceso).
    void setApply(std::function<QByteArray()> state, std::function<bool()> apply);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void updateApply();

    QDialog *m_dialog;
    QHBoxLayout *m_row = nullptr;
    QDialogButtonBox *m_buttons = nullptr;
    QTimer *m_timer = nullptr;
    std::function<QByteArray()> m_state;
    std::function<bool()> m_apply;
    QByteArray m_clean;
    bool m_captured = false;
};

} // namespace kai::ui
