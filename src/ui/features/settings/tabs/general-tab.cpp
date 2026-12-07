#include "ui/features/settings/tabs/general-tab.h"
#include "ui/features/settings/tabs/settings-form.h"
#include "core/update-model.h"
#include "utils/translation-manager.h"

#include <QVBoxLayout>
#include <QGroupBox>
#include <QComboBox>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QLineEdit>
#include <QSpinBox>

namespace kai::ui {

namespace {
QSpinBox *makeSpin(QWidget *parent, int min, int max, int value, const QString &suffix)
{
    auto *box = new QSpinBox(parent);
    box->setRange(min, max);
    box->setSuffix(suffix);
    box->setValue(value);
    return box;
}

QLineEdit *makeInterpreterField(QWidget *parent, const QString &objectName, const QString &value,
                                const QString &placeholder)
{
    auto *field = new QLineEdit(value, parent);
    field->setObjectName(objectName);
    field->setPlaceholderText(placeholder);
    return field;
}
} // namespace

GeneralTab::GeneralTab(const core::SettingsData &currentSettings, QWidget *parent)
    : QWidget(parent)
{
    namespace sf = settings_form;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(sf::kPageMargin, sf::kPageMargin, sf::kPageMargin, sf::kPageMargin);
    layout->setSpacing(sf::kPageSpacing);

    QGridLayout *grid = nullptr;

    auto *systemGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.startup")), &grid);
    m_languageField = new QComboBox(systemGroup);
    for (const QString &code : utils::TranslationManager::instance().availableLanguages()) {
        m_languageField->addItem(utils::TranslationManager::displayName(code), code);
    }
    const int langIndex = m_languageField->findData(currentSettings.language);
    m_languageField->setCurrentIndex(langIndex >= 0 ? langIndex : 0);
    sf::addField(grid, systemGroup, utils::tr(QStringLiteral("settings.language")), m_languageField);
    m_autostartField = sf::addSwitch(grid, systemGroup, utils::tr(QStringLiteral("settings.autostart.label")),
        currentSettings.autostart, utils::tr(QStringLiteral("settings.autostart.hint")));
    layout->addWidget(systemGroup);

    auto *executionGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.execution")), &grid);
    m_gracefulStopTimeoutField = makeSpin(executionGroup, 1, 300, currentSettings.gracefulStopTimeoutSec,
                                          QStringLiteral(" s"));
    sf::addField(grid, executionGroup, utils::tr(QStringLiteral("settings.graceful_stop_timeout")),
        m_gracefulStopTimeoutField, utils::tr(QStringLiteral("settings.graceful_stop_timeout.hint")));
    m_outputMaxLogSizeField = makeSpin(executionGroup, 64, 64 * 1024, currentSettings.outputMaxLogSizeKb,
                                       QStringLiteral(" KB"));
    m_outputMaxLogSizeField->setSingleStep(256);
    sf::addField(grid, executionGroup, utils::tr(QStringLiteral("settings.output_max_log_size")),
        m_outputMaxLogSizeField);
    layout->addWidget(executionGroup);

    auto *treeGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.tree_behavior")), &grid);
    m_smartFocusField = sf::addSwitch(grid, treeGroup, utils::tr(QStringLiteral("settings.smart_focus.label")),
        currentSettings.smartFocus, utils::tr(QStringLiteral("settings.smart_focus.hint")));
    m_smartFocusField->setObjectName(QStringLiteral("smartFocusField"));
    m_inlineActionsField = sf::addSwitch(grid, treeGroup, utils::tr(QStringLiteral("settings.inline_actions.label")),
        currentSettings.inlineActions, utils::tr(QStringLiteral("settings.inline_actions.hint")));
    m_inlineActionsField->setObjectName(QStringLiteral("inlineActionsField"));
    m_remoteImagesField = sf::addSwitch(grid, treeGroup, utils::tr(QStringLiteral("settings.remote_images.label")),
        currentSettings.autoLoadRemoteImages, utils::tr(QStringLiteral("settings.remote_images.hint")));
    m_remoteImagesField->setObjectName(QStringLiteral("remoteImagesField"));
    m_treeTabsPosition = new QComboBox(treeGroup);
    m_treeTabsPosition->setObjectName(QStringLiteral("treeTabsPositionField"));
    for (const char *position : {"top", "bottom", "left", "right"}) {
        const QString value = QString::fromLatin1(position);
        m_treeTabsPosition->addItem(utils::tr(QStringLiteral("settings.output.tabs_position.") + value), value);
    }
    m_treeTabsPosition->setCurrentIndex(qMax(0, m_treeTabsPosition->findData(currentSettings.treeTabsPosition)));
    sf::addField(grid, treeGroup, utils::tr(QStringLiteral("settings.tree.tabs_position")), m_treeTabsPosition);
    m_treeSideTabsAutoWidth = sf::addSwitch(grid, treeGroup, utils::tr(QStringLiteral("settings.tree.side_tabs_auto_width")),
        currentSettings.treeSideTabsAutoWidth);
    m_treeSideTabsAutoWidth->setObjectName(QStringLiteral("treeSideTabsAutoWidthField"));
    layout->addWidget(treeGroup);

    auto *outputGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.output")), &grid);
    m_outputTabsPosition = new QComboBox(outputGroup);
    m_outputTabsPosition->setObjectName(QStringLiteral("outputTabsPositionField"));
    for (const char *position : {"top", "bottom", "left", "right"}) {
        const QString value = QString::fromLatin1(position);
        m_outputTabsPosition->addItem(utils::tr(QStringLiteral("settings.output.tabs_position.") + value), value);
    }
    m_outputTabsPosition->setCurrentIndex(qMax(0, m_outputTabsPosition->findData(currentSettings.outputTabsPosition)));
    sf::addField(grid, outputGroup, utils::tr(QStringLiteral("settings.output.tabs_position")), m_outputTabsPosition);
    m_outputHideFinished = sf::addSwitch(grid, outputGroup, utils::tr(QStringLiteral("settings.output.hide_finished")),
        currentSettings.outputHideFinished);
    m_outputHideFinished->setObjectName(QStringLiteral("outputHideFinishedField"));
    layout->addWidget(outputGroup);

    auto *languagesGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.languages")), &grid);
    languagesGroup->setToolTip(utils::tr(QStringLiteral("settings.languages.hint")));
    const core::InterpreterSettings defaults;
    m_python = makeInterpreterField(languagesGroup, QStringLiteral("languagesPythonField"),
                                    currentSettings.interpreters.python, defaults.python);
    sf::addField(grid, languagesGroup, utils::tr(QStringLiteral("settings.languages.python")), m_python,
                 utils::tr(QStringLiteral("settings.languages.python.tip")));
    m_node = makeInterpreterField(languagesGroup, QStringLiteral("languagesNodeField"),
                                  currentSettings.interpreters.node, defaults.node);
    sf::addField(grid, languagesGroup, utils::tr(QStringLiteral("settings.languages.node")), m_node,
                 utils::tr(QStringLiteral("settings.languages.node.tip")));
    m_php = makeInterpreterField(languagesGroup, QStringLiteral("languagesPhpField"),
                                 currentSettings.interpreters.php, defaults.php);
    sf::addField(grid, languagesGroup, utils::tr(QStringLiteral("settings.languages.php")), m_php,
                 utils::tr(QStringLiteral("settings.languages.php.tip")));
    layout->addWidget(languagesGroup);

    auto *updatesGroup = sf::makeGroup(this, utils::tr(QStringLiteral("settings.group.updates")), &grid);
    m_autoCheck = sf::addSwitch(grid, updatesGroup, utils::tr(QStringLiteral("updates.settings.auto_check")),
        currentSettings.updates.autoCheck);
    m_autoCheck->setObjectName(QStringLiteral("updatesAutoCheckField"));
    m_includeBetas = sf::addSwitch(grid, updatesGroup, utils::tr(QStringLiteral("updates.settings.include_betas")),
        currentSettings.updates.includeBetas.value_or(core::defaultIncludeBetas(QStringLiteral(KAI_VERSION_STRING))));
    m_includeBetas->setObjectName(QStringLiteral("updatesIncludeBetasField"));
    auto *checkNow = new QPushButton(utils::tr(QStringLiteral("updates.settings.check_now")), updatesGroup);
    checkNow->setObjectName(QStringLiteral("updatesCheckNowButton"));
    checkNow->setAutoDefault(false);
    connect(checkNow, &QPushButton::clicked, this, &GeneralTab::checkUpdatesRequested);
    m_updateStatus = new QLabel(updatesGroup);
    m_updateStatus->setObjectName(QStringLiteral("updatesStatusLabel"));
    m_updateStatus->setProperty("kaiRole", QStringLiteral("caption"));
    m_updateStatus->setWordWrap(true);
    const int row = sf::nextRow(grid);
    grid->addWidget(checkNow, row, 0, Qt::AlignLeft);
    grid->addWidget(m_updateStatus, row, 1, Qt::AlignVCenter);
    layout->addWidget(updatesGroup);

    layout->addStretch();
}

void GeneralTab::setUpdateStatus(const QString &text)
{
    m_updateStatus->setText(text);
}

core::InterpreterSettings GeneralTab::interpreters() const
{
    core::InterpreterSettings out;
    // Vazio volta ao padrão da linguagem (mantém o settings.json sempre usável).
    if (!m_python->text().trimmed().isEmpty()) {
        out.python = m_python->text().trimmed();
    }
    if (!m_node->text().trimmed().isEmpty()) {
        out.node = m_node->text().trimmed();
    }
    if (!m_php->text().trimmed().isEmpty()) {
        out.php = m_php->text().trimmed();
    }
    return out;
}

} // namespace kai::ui
