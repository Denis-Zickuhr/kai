#include "ui/features/settings/tabs/identification-tab.h"

#include "ui/features/settings/tabs/settings-form.h"
#include "utils/translation-manager.h"

#include <QCheckBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QVBoxLayout>

namespace kai::ui {

IdentificationTab::IdentificationTab(const core::IdentificationSettings &settings, QWidget *parent)
    : QWidget(parent)
{
    namespace sf = settings_form;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(sf::kPageMargin, sf::kPageMargin, sf::kPageMargin, sf::kPageMargin);
    layout->setSpacing(sf::kPageSpacing);

    QGridLayout *grid = nullptr;

    auto *commands = sf::makeGroup(this, utils::tr(QStringLiteral("settings.identification.commands")), &grid);
    m_httpVerb = sf::addSwitch(grid, commands, utils::tr(QStringLiteral("settings.identification.http_verb")),
        settings.httpVerb, utils::tr(QStringLiteral("settings.identification.http_verb.tip")));
    m_scriptLanguage = sf::addSwitch(grid, commands, utils::tr(QStringLiteral("settings.identification.script_language")),
        settings.scriptLanguage, utils::tr(QStringLiteral("settings.identification.script_language.tip")));
    m_pipeline = sf::addSwitch(grid, commands, utils::tr(QStringLiteral("settings.identification.pipeline")),
        settings.pipeline, QString());
    layout->addWidget(commands);

    auto *items = sf::makeGroup(this, utils::tr(QStringLiteral("settings.identification.items")), &grid);
    m_note = sf::addSwitch(grid, items, utils::tr(QStringLiteral("settings.identification.note")),
        settings.note, utils::tr(QStringLiteral("settings.identification.note.tip")));
    m_folderProject = sf::addSwitch(grid, items, utils::tr(QStringLiteral("settings.identification.folder_project")),
        settings.folderProject, utils::tr(QStringLiteral("settings.identification.folder_project.tip")));
    m_folderHttpCollection = sf::addSwitch(grid, items,
        utils::tr(QStringLiteral("settings.identification.folder_http_collection")),
        settings.folderHttpCollection, utils::tr(QStringLiteral("settings.identification.folder_http_collection.tip")));
    m_folder = sf::addSwitch(grid, items, utils::tr(QStringLiteral("settings.identification.folder")),
        settings.folder, QString());
    m_collection = sf::addSwitch(grid, items, utils::tr(QStringLiteral("settings.identification.collection")),
        settings.collection, QString());
    layout->addWidget(items);

    layout->addStretch(1);
}

core::IdentificationSettings IdentificationTab::settings() const
{
    core::IdentificationSettings out;
    out.httpVerb = m_httpVerb->isChecked();
    out.scriptLanguage = m_scriptLanguage->isChecked();
    out.note = m_note->isChecked();
    out.folderProject = m_folderProject->isChecked();
    out.folderHttpCollection = m_folderHttpCollection->isChecked();
    out.folder = m_folder->isChecked();
    out.collection = m_collection->isChecked();
    out.pipeline = m_pipeline->isChecked();
    return out;
}

} // namespace kai::ui
