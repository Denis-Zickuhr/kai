#pragma once

#include <QAbstractNativeEventFilter>
#include <QLineEdit>
#include <QKeySequence>

namespace kai::ui {

// Campo de captura de atalho: em vez de digitar a string, o usuário foca e pressiona a combinação, que vira
// QKeySequence e é exibida formatada (ex.: "Ctrl+Shift+N"). Escape cancela e restaura o valor anterior;
// Backspace/Delete limpam.
class ShortcutCaptureField : public QLineEdit, public QAbstractNativeEventFilter {
    Q_OBJECT

public:
    explicit ShortcutCaptureField(const QString &initialSequence = QString(), QWidget *parent = nullptr);

    // Sequência atual como string canônica de QKeySequence (ex.: "Ctrl+Q"); vazia sem atalho.
    QString keySequenceString() const;

    void setKeySequenceString(const QString &sequence);

    // Mensagem de teclado do Windows. O PrintScreen só gera o "soltar", que o Qt descarta por não ter visto o
    // "apertar": é lido aqui, antes do Qt. Devolve true se gravou. Público para os testes.
    bool handleNativeKey(unsigned message, quintptr virtualKey, Qt::KeyboardModifiers modifiers);
    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override;

protected:
    void keyPressEvent(QKeyEvent *event) override;
    // Onde o PrintScreen chega como KeyRelease.
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void updateDisplayText();
    void record(Qt::KeyboardModifiers modifiers, int key);

    QKeySequence m_sequence;
};

} // namespace kai::ui
