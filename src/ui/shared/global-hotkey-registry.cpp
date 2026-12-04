#include "ui/shared/global-hotkey-registry.h"

#include <QKeySequence>

#include "qhotkey.h"
#include "utils/logger.h"

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace kai::ui {

namespace {

struct QHotkeyHandle : GlobalHotkeyRegistry::Handle {
    std::unique_ptr<QHotkey> hotkey;
};

std::unique_ptr<GlobalHotkeyRegistry::Handle> registerWithQHotkey(const QKeySequence &sequence, QObject *context,
                                                                  const std::function<void()> &activated)
{
    auto handle = std::make_unique<QHotkeyHandle>();
    // autoRegister=false: a falha do backend nativo acontece numa chamada explícita.
#if defined(Q_OS_WIN)
    // O QHotkey 1.5.0 mapeia Print para VK_PRINT; a tecla PrintScreen envia VK_SNAPSHOT.
    const QKeyCombination combination = sequence[0];
    if (combination.key() == Qt::Key_Print) {
        quint32 modifiers = 0;
        if (combination.keyboardModifiers() & Qt::ShiftModifier) modifiers |= MOD_SHIFT;
        if (combination.keyboardModifiers() & Qt::ControlModifier) modifiers |= MOD_CONTROL;
        if (combination.keyboardModifiers() & Qt::AltModifier) modifiers |= MOD_ALT;
        if (combination.keyboardModifiers() & Qt::MetaModifier) modifiers |= MOD_WIN;
        handle->hotkey = std::make_unique<QHotkey>(QHotkey::NativeShortcut(VK_SNAPSHOT, modifiers), false);
    }
#endif
    if (!handle->hotkey) handle->hotkey = std::make_unique<QHotkey>(sequence, false);
    QObject::connect(handle->hotkey.get(), &QHotkey::activated, context, activated);
    if (!handle->hotkey->setRegistered(true)) return nullptr;
    return handle;
}

} // namespace

GlobalHotkeyRegistry::GlobalHotkeyRegistry(QObject *parent) : QObject(parent), m_registrar(&registerWithQHotkey) {}

GlobalHotkeyRegistry::~GlobalHotkeyRegistry() = default;

void GlobalHotkeyRegistry::setRegistrar(const Registrar &registrar)
{
    m_entries.clear();
    m_registrar = registrar;
}

void GlobalHotkeyRegistry::setSupported(const std::function<bool(const QString &)> &supported)
{
    m_entries.clear();
    m_supported = supported;
}

GlobalHotkeyRegistry::Status GlobalHotkeyRegistry::status(const QString &id) const
{
    return m_entries.value(id).status;
}

void GlobalHotkeyRegistry::apply(const QMap<QString, QString> &sequencesById)
{
    // A mesma combinação em duas ações: nenhuma das duas registra.
    QMap<QString, int> uses;
    for (auto it = sequencesById.constBegin(); it != sequencesById.constEnd(); ++it) {
        const QString canonical = QKeySequence(it.value().trimmed()).toString();
        if (!canonical.isEmpty()) ++uses[canonical];
    }
    // Primeiro solta o que mudou, para uma tecla poder passar de uma ação para outra.
    for (auto it = m_entries.begin(); it != m_entries.end();) {
        const QString wanted = sequencesById.value(it.key()).trimmed();
        const bool duplicate = uses.value(QKeySequence(wanted).toString()) > 1;
        const bool keep = it->sequence == wanted
            && (it->status == Status::Registered ? !duplicate : false);
        if (keep) {
            ++it;
        } else {
            it = m_entries.erase(it);
        }
    }
    for (auto it = sequencesById.constBegin(); it != sequencesById.constEnd(); ++it) {
        const QString id = it.key();
        if (m_entries.contains(id)) continue;
        Entry entry;
        entry.sequence = it.value().trimmed();
        const QKeySequence sequence(entry.sequence);
        if (entry.sequence.isEmpty()) {
            entry.status = Status::Unbound;
        } else if (sequence.isEmpty() || sequence[0].key() == Qt::Key_unknown) {
            entry.status = Status::Invalid;
        } else if (uses.value(sequence.toString()) > 1) {
            entry.status = Status::DuplicateInKai;
        } else if (m_supported && !m_supported(id)) {
            entry.status = Status::Unsupported;
        } else {
            std::unique_ptr<Handle> handle =
                m_registrar(sequence, this, [this, id]() { emit activated(id); });
            entry.status = handle ? Status::Registered : Status::InUse;
            entry.handle = std::move(handle);
        }
        if (entry.status != Status::Registered && entry.status != Status::Unbound) {
            utils::Logger::warning(QStringLiteral("Hotkeys"),
                QStringLiteral("global shortcut '%1' (%2) not registered, status %3")
                    .arg(entry.sequence, id).arg(static_cast<int>(entry.status)));
        }
        m_entries.insert(id, entry);
    }
}

} // namespace kai::ui
