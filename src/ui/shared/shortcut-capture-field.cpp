#include "ui/shared/shortcut-capture-field.h"
#include "utils/translation-manager.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QKeyEvent>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace kai::ui {

ShortcutCaptureField::ShortcutCaptureField(const QString &initialSequence, QWidget *parent)
    : QLineEdit(parent)
{
    setReadOnly(true);
    setPlaceholderText(utils::tr(QStringLiteral("shortcut_capture.placeholder.idle")));
    setKeySequenceString(initialSequence);
}

QString ShortcutCaptureField::keySequenceString() const
{
    return m_sequence.isEmpty() ? QString() : m_sequence.toString(QKeySequence::PortableText);
}

void ShortcutCaptureField::setKeySequenceString(const QString &sequence)
{
    m_sequence = QKeySequence(sequence, QKeySequence::PortableText);
    updateDisplayText();
}

void ShortcutCaptureField::updateDisplayText()
{
    setText(m_sequence.isEmpty()
        ? QString()
        : m_sequence.toString(QKeySequence::NativeText));
}

void ShortcutCaptureField::focusInEvent(QFocusEvent *event)
{
    QLineEdit::focusInEvent(event);
    setPlaceholderText(utils::tr(QStringLiteral("shortcut_capture.placeholder.recording")));
    // Só enquanto grava.
    qApp->installNativeEventFilter(this);
}

void ShortcutCaptureField::focusOutEvent(QFocusEvent *event)
{
    qApp->removeNativeEventFilter(this);
    QLineEdit::focusOutEvent(event);
}

bool ShortcutCaptureField::handleNativeKey(unsigned message, quintptr virtualKey, Qt::KeyboardModifiers modifiers)
{
    constexpr unsigned kKeyUp = 0x0101;      // WM_KEYUP
    constexpr unsigned kSysKeyUp = 0x0105;   // WM_SYSKEYUP (com Alt)
    constexpr quintptr kSnapshot = 0x2C;     // VK_SNAPSHOT
    if ((message != kKeyUp && message != kSysKeyUp) || virtualKey != kSnapshot) return false;
    record(modifiers, Qt::Key_Print);
    return true;
}

bool ShortcutCaptureField::nativeEventFilter(const QByteArray &, void *message, qintptr *)
{
#if defined(Q_OS_WIN)
    const MSG *msg = static_cast<const MSG *>(message);
    return handleNativeKey(msg->message, msg->wParam, QGuiApplication::queryKeyboardModifiers());
#else
    Q_UNUSED(message)
    return false;
#endif
}

void ShortcutCaptureField::record(Qt::KeyboardModifiers modifiers, int key)
{
    const int kept = static_cast<int>(modifiers
        & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier | Qt::MetaModifier));
    m_sequence = QKeySequence(kept | key);
    updateDisplayText();
}

void ShortcutCaptureField::keyPressEvent(QKeyEvent *event)
{
    const int key = event->key();

    // Escape cancela a captura sem alterar o valor e devolve o foco ao próximo widget.
    if (key == Qt::Key_Escape) {
        event->ignore();
        return;
    }

    if (key == Qt::Key_Backspace || key == Qt::Key_Delete) {
        m_sequence = QKeySequence();
        updateDisplayText();
        event->accept();
        return;
    }

    // Ignora modificadores sozinhos: espera a tecla real que os acompanha.
    if (key == Qt::Key_Control || key == Qt::Key_Shift ||
        key == Qt::Key_Alt || key == Qt::Key_Meta || key == 0) {
        event->accept();
        return;
    }

    record(event->modifiers(), key);
    event->accept();
}

void ShortcutCaptureField::keyReleaseEvent(QKeyEvent *event)
{
    if (event->key() != Qt::Key_Print && event->key() != Qt::Key_SysReq) {
        QLineEdit::keyReleaseEvent(event);
        return;
    }
    record(event->modifiers(), Qt::Key_Print);
    event->accept();
}

} // namespace kai::ui
