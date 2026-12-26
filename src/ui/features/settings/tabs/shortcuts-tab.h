#pragma once

#include <QWidget>

#include "core/config-manager.h"

namespace kai::ui {

class ShortcutCaptureField;
class ShortcutsManagerWidget;

// Aba "Atalhos": atalho global do SO (QHotkey) + tabela de atalhos de
// todas as ações (ShortcutsManagerWidget v2), com busca e reset embutidos.
class ShortcutsTab : public QWidget {
    Q_OBJECT

public:
    enum Section { Global = 1, App = 2, All = Global | App };
    explicit ShortcutsTab(const core::SettingsData &currentSettings, QWidget *parent = nullptr, int sections = All);
    // Escreve só o que esta página mostra.
    void writeTo(core::SettingsData &settings) const;

    ShortcutCaptureField *hotkeyField() const { return m_hotkeyField; }
    ShortcutCaptureField *paletteHotkeyField() const { return m_paletteHotkeyField; }
    ShortcutCaptureField *aiChatHotkeyField() const { return m_aiChatHotkeyField; }
    ShortcutsManagerWidget *shortcutsManager() const { return m_shortcutsManager; }

private:
    ShortcutCaptureField *m_hotkeyField = nullptr;
    ShortcutCaptureField *m_paletteHotkeyField = nullptr;
    ShortcutCaptureField *m_aiChatHotkeyField = nullptr;
    ShortcutsManagerWidget *m_shortcutsManager = nullptr;
};

} // namespace kai::ui
