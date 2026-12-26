#include "ui/features/settings/tabs/shortcuts-tab.h"
#include "ui/shared/shortcut-capture-field.h"
#include "ui/shared/shortcuts-manager-widget.h"
#include "ui/features/settings/tabs/settings-form.h"
#include "ui/shared/fuzzy-search.h"
#include "ui/shared/lucide-icons.h"
#include "utils/translation-manager.h"
#include "utils/design-tokens.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPushButton>
#include <QColor>

namespace kai::ui {

namespace {
QPushButton *makeReset(QWidget *parent)
{
    auto *button = new QPushButton(utils::tr(QStringLiteral("settings.shortcuts.reset")), parent);
    button->setIcon(LucideIcons::icon(QStringLiteral("rotate-ccw"), QColor(utils::tokens::mutedFg()), 14));
    return button;
}
} // namespace

ShortcutsTab::ShortcutsTab(const core::SettingsData &currentSettings, QWidget *parent, int sections)
    : QWidget(parent)
{
    namespace sf = settings_form;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(sf::kPageMargin, sf::kPageMargin, sf::kPageMargin, sf::kPageMargin);
    layout->setSpacing(sf::kPageSpacing);
    QGridLayout *grid = nullptr;

    // Atalhos GLOBAIS do SO: usam QHotkey, uma máquina diferente dos QShortcut da tabela.
    if (sections & Global) {
        auto *globalGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.shortcuts.section.global")), &grid);
        m_hotkeyField = new ShortcutCaptureField(currentSettings.globalHotkey, globalGroup);
        sf::addField(grid, globalGroup, utils::tr(QStringLiteral("settings.shortcut.global")), m_hotkeyField,
                     utils::tr(QStringLiteral("settings.shortcut.global.hint")));
        m_paletteHotkeyField = new ShortcutCaptureField(currentSettings.paletteHotkey, globalGroup);
        sf::addField(grid, globalGroup, utils::tr(QStringLiteral("settings.shortcut.palette")), m_paletteHotkeyField,
                     utils::tr(QStringLiteral("settings.shortcut.palette.hint")));
        m_aiChatHotkeyField = new ShortcutCaptureField(currentSettings.aiChatHotkey, globalGroup);
        sf::addField(grid, globalGroup, utils::tr(QStringLiteral("settings.shortcut.ai_chat_global")),
                     m_aiChatHotkeyField, utils::tr(QStringLiteral("settings.shortcut.ai_chat_global.hint")));
        layout->addWidget(globalGroup);
        auto *reset = makeReset(this);
        layout->addWidget(reset, 0, Qt::AlignLeft);
        connect(reset, &QPushButton::clicked, this, [this]() {
            m_hotkeyField->setKeySequenceString(core::SettingsData().globalHotkey);
            m_paletteHotkeyField->setKeySequenceString(core::SettingsData().paletteHotkey);
            m_aiChatHotkeyField->setKeySequenceString(core::SettingsData().aiChatHotkey);
        });
    }

    if (!(sections & App)) {
        layout->addStretch();
        return;
    }
    // Busca ao vivo (por ação ou por combinação de teclas) + "Restaurar Padrões".
    auto *searchRow = new QHBoxLayout();
    searchRow->setSpacing(utils::tokens::space(2));
    auto *searchField = new FuzzySearchBar(this);
    searchField->setObjectName(QStringLiteral("shortcutsSearch"));
    searchField->setPlaceholderText(utils::tr(QStringLiteral("settings.shortcuts.search.placeholder")));
    searchRow->addWidget(searchField, 1);
    auto *resetButton = makeReset(this);
    searchRow->addWidget(resetButton);
    layout->addLayout(searchRow);

    // Tabela sempre à mostra: recolhida por padrão a busca filtrava linhas invisíveis.
    m_shortcutsManager = new ShortcutsManagerWidget(this);
    m_shortcutsManager->setShortcuts(currentSettings.shortcuts);
    QGridLayout *appGrid = nullptr;
    auto *appGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.shortcuts.section.app")), &appGrid);
    appGroup->setObjectName(QStringLiteral("shortcutsCard"));
    appGrid->addWidget(m_shortcutsManager, 0, 0, 1, 2);
    appGrid->setRowStretch(0, 1);
    connect(searchField, &FuzzySearchBar::queryChanged, m_shortcutsManager, &ShortcutsManagerWidget::setFilterText);
    connect(resetButton, &QPushButton::clicked, m_shortcutsManager, &ShortcutsManagerWidget::resetToDefaults);
    layout->addWidget(appGroup, 1);
}

void ShortcutsTab::writeTo(core::SettingsData &settings) const
{
    if (m_hotkeyField) {
        settings.globalHotkey = m_hotkeyField->keySequenceString();
        settings.paletteHotkey = m_paletteHotkeyField->keySequenceString();
        settings.aiChatHotkey = m_aiChatHotkeyField->keySequenceString();
    }
    if (m_shortcutsManager) {
        // Os campos/mapa legados de atalhos ficam como estavam (só migram instalações antigas).
        settings.shortcuts = m_shortcutsManager->shortcuts();
    }
}

} // namespace kai::ui
