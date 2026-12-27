#include "ui/features/settings/theme-picker.h"
#include "ui/features/settings/form-pages.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>

#include "core/update-model.h"
#include "ui/features/settings/tabs/settings-form.h"
#include "ui/shared/file-dialogs.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"
#include "kai-build-version.h"

namespace kai::ui::form_pages {

namespace sf = settings_form;
namespace tk = utils::tokens;
using core::SettingsData;

namespace {

QString tr_(const char *key)
{
    return utils::tr(QLatin1String(key));
}

QVector<FormPage::Option> positions()
{
    QVector<FormPage::Option> out;
    for (const char *position : {"top", "bottom", "left", "right"}) {
        const QString value = QString::fromLatin1(position);
        out.append({value, utils::tr(QStringLiteral("settings.output.tabs_position.") + value)});
    }
    return out;
}

// Linha de controles lado a lado, sem fundo próprio.
QWidget *makeRow(QWidget *parent, QHBoxLayout **layoutOut)
{
    auto *row = new QWidget(parent);
    row->setObjectName(QStringLiteral("formRow"));
    row->setStyleSheet(QStringLiteral("QWidget#formRow { background: transparent; }"));
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(tk::space(2));
    *layoutOut = layout;
    return row;
}

} // namespace

FormPage *system(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.startup"));
    QVector<FormPage::Option> languageOptions;
    for (const QString &code : utils::TranslationManager::instance().availableLanguages()) {
        languageOptions.append({code, utils::TranslationManager::displayName(code)});
    }
    page->choice(QStringLiteral("languageField"), tr_("settings.language"),
                 [](SettingsData &s) -> QString & { return s.language; }, languageOptions);
    page->toggle(QStringLiteral("autostartField"), tr_("settings.autostart.label"),
                 [](SettingsData &s) -> bool & { return s.autostart; }, tr_("settings.autostart.hint"));
    page->finish();
    return page;
}

FormPage *window(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    QGroupBox *box = page->group(tr_("settings.group.window_open"));
    QComboBox *mode = page->choice(QStringLiteral("windowModeField"), tr_("settings.window.open_as"),
        [](SettingsData &s) -> QString & { return s.windowMode; },
        {{QStringLiteral("size"), tr_("settings.window.size")},
         {QStringLiteral("maximized"), tr_("settings.window.maximized")},
         {QStringLiteral("fullscreen"), tr_("settings.window.fullscreen")},
         {QStringLiteral("remember"), tr_("settings.window.remember")}});

    QHBoxLayout *sizeLayout = nullptr;
    QWidget *sizeRow = makeRow(box, &sizeLayout);
    auto *preset = new QComboBox(box);
    preset->setObjectName(QStringLiteral("windowPresetField"));
    preset->addItem(tr_("settings.window.custom"), QSize());
    for (const QSize &p : {QSize(1024, 640), QSize(1280, 760), QSize(1440, 900), QSize(1600, 900), QSize(1920, 1080)}) {
        preset->addItem(tr_("settings.window.size_format").arg(p.width()).arg(p.height()), p);
    }
    const auto makeSide = [sizeRow](const QString &name, int min, int value) {
        auto *spin = new QSpinBox(sizeRow);
        spin->setObjectName(name);
        spin->setRange(min, 10000);
        spin->setSingleStep(20);
        spin->setSuffix(QStringLiteral(" px"));
        spin->setValue(value);
        return spin;
    };
    QSpinBox *width = makeSide(QStringLiteral("windowWidthField"), 720, settings.windowWidth);
    QSpinBox *height = makeSide(QStringLiteral("windowHeightField"), 480, settings.windowHeight);
    sf::addField(page->grid(), box, tr_("settings.window.size_label"), preset);
    sizeLayout->addWidget(new QLabel(tr_("settings.window.width"), sizeRow));
    sizeLayout->addWidget(width);
    sizeLayout->addWidget(new QLabel(tr_("settings.window.height"), sizeRow));
    sizeLayout->addWidget(height);
    sizeLayout->addStretch();
    page->grid()->addWidget(sizeRow, sf::nextRow(page->grid()), 1);
    page->addWriter([width, height](SettingsData &s) {
        s.windowWidth = width->value();
        s.windowHeight = height->value();
    });
    QObject::connect(preset, &QComboBox::currentIndexChanged, page, [preset, width, height](int) {
        const QSize chosen = preset->currentData().toSize();
        if (chosen.isValid() && !chosen.isEmpty()) {
            width->setValue(chosen.width());
            height->setValue(chosen.height());
        }
    });
    const auto updateSize = [mode, preset, sizeRow]() {
        const QString value = mode->currentData().toString();
        const bool sized = value == QLatin1String("size") || value == QLatin1String("remember");
        preset->setEnabled(sized);
        sizeRow->setEnabled(sized);
    };
    QObject::connect(mode, &QComboBox::currentIndexChanged, page, updateSize);
    updateSize();

    page->group(tr_("settings.group.window_behavior"));
    page->toggle(QStringLiteral("startVisibleField"), tr_("settings.window.start_visible"),
                 [](SettingsData &s) -> bool & { return s.startVisible; }, tr_("settings.window.start_visible.tip"));
    page->toggle(QStringLiteral("autoHideField"), tr_("settings.window.auto_hide"),
                 [](SettingsData &s) -> bool & { return s.autoHideOnFocusLoss; }, tr_("settings.window.auto_hide.tip"));
    page->finish();
    return page;
}

FormPage *documents(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.images"));
    page->toggle(QStringLiteral("remoteImagesField"), tr_("settings.remote_images.label"),
                 [](SettingsData &s) -> bool & { return s.autoLoadRemoteImages; }, tr_("settings.remote_images.hint"));
    page->finish();
    return page;
}

FormPage *updates(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    QGroupBox *box = page->group(tr_("settings.group.updates"));
    page->toggle(QStringLiteral("updatesAutoCheckField"), tr_("updates.settings.auto_check"),
                 [](SettingsData &s) -> bool & { return s.updates.autoCheck; });
    auto *betas = sf::addSwitch(page->grid(), box, tr_("updates.settings.include_betas"),
        settings.updates.includeBetas.value_or(core::defaultIncludeBetas(QStringLiteral(KAI_VERSION_STRING))));
    betas->setObjectName(QStringLiteral("updatesIncludeBetasField"));
    // Só grava o canal quando o usuário diverge do padrão da versão (ou já tinha escolhido): quem nunca mexeu continua
    // seguindo a versão que roda.
    page->addWriter([betas](SettingsData &s) {
        if (s.updates.includeBetas
            || betas->isChecked() != core::defaultIncludeBetas(QStringLiteral(KAI_VERSION_STRING))) {
            s.updates.includeBetas = betas->isChecked();
        }
    });
    auto *checkNow = new QPushButton(tr_("updates.settings.check_now"), box);
    checkNow->setObjectName(QStringLiteral("updatesCheckNowButton"));
    auto *status = new QLabel(box);
    status->setObjectName(QStringLiteral("updatesStatusLabel"));
    status->setProperty("kaiRole", QStringLiteral("caption"));
    status->setWordWrap(true);
    const int row = sf::nextRow(page->grid());
    page->grid()->addWidget(checkNow, row, 0, Qt::AlignLeft);
    page->grid()->addWidget(status, row, 1, Qt::AlignVCenter);
    page->finish();
    return page;
}

FormPage *theme(const SettingsData &settings, const QStringList &themes, const QString &themesDirPath, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    QGroupBox *box = page->group(tr_("settings.group.theme"));
    auto *picker = new ThemePicker(themesDirPath, themes, settings.activeTheme, box);
    picker->setObjectName(QStringLiteral("themeField"));
    sf::addField(page->grid(), box, tr_("settings.active_theme"), picker);
    QHBoxLayout *themeLayout = nullptr;
    QWidget *themeRow = makeRow(box, &themeLayout);
    auto *importButton = new QPushButton(tr_("settings.theme.import"), themeRow);
    importButton->setObjectName(QStringLiteral("themeImport"));
    importButton->setIcon(LucideIcons::icon(QStringLiteral("upload"), QColor(tk::mutedFg()), 14));
    importButton->setToolTip(tr_("settings.theme.import.tip"));
    themeLayout->addWidget(importButton);
    themeLayout->addStretch(1);
    sf::addField(page->grid(), box, QString(), themeRow);
    page->addWriter([picker](SettingsData &s) { s.activeTheme = picker->currentTheme(); });

    page->group(tr_("settings.group.interface_style"));
    page->choice(QStringLiteral("densityField"), tr_("settings.density"),
                 [](SettingsData &s) -> QString & { return s.uiDensity; },
                 {{QStringLiteral("comfortable"), tr_("settings.density.comfortable")},
                  {QStringLiteral("compact"), tr_("settings.density.compact")}},
                 tr_("settings.density.hint"));
    page->choice(QStringLiteral("cornerStyleField"), tr_("settings.corners"),
                 [](SettingsData &s) -> int & { return s.uiCornerStyle; },
                 {{0, tr_("settings.corner.straight")},
                  {1, tr_("settings.corner.soft")},
                  {2, tr_("settings.corner.rounded")}});
    page->toggle(QStringLiteral("borderlessField"), tr_("settings.borderless"),
                 [](SettingsData &s) -> bool & { return s.uiBorderless; });
    page->toggle(QStringLiteral("acrylicField"), tr_("settings.acrylic"),
                 [](SettingsData &s) -> bool & { return s.uiAcrylic; });
    page->finish();
    return page;
}

FormPage *actionBars(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.action_positions"));
    const QVector<FormPage::Option> places = {
        {QStringLiteral("upper"), tr_("settings.action_groups.upper")},
        {QStringLiteral("bottom"), tr_("settings.action_groups.bottom")},
        {QStringLiteral("left"), tr_("settings.action_groups.left")},
        {QStringLiteral("side"), tr_("settings.action_groups.side")},
        {QStringLiteral("hidden"), tr_("settings.action_groups.hidden")}};
    page->choice(QStringLiteral("itemActionsField"), tr_("settings.action_groups.item"),
                 [](SettingsData &s) -> QString & { return s.itemActionsPlacement; }, places);
    page->choice(QStringLiteral("displayActionsField"), tr_("settings.action_groups.display"),
                 [](SettingsData &s) -> QString & { return s.displayActionsPlacement; }, places);
    page->choice(QStringLiteral("executionActionsField"), tr_("settings.action_groups.execution"),
                 [](SettingsData &s) -> QString & { return s.executionActionsPlacement; }, places);
    page->finish();
    return page;
}

FormPage *treeBehavior(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.selection"));
    page->toggle(QStringLiteral("smartFocusField"), tr_("settings.smart_focus.label"),
                 [](SettingsData &s) -> bool & { return s.smartFocus; }, tr_("settings.smart_focus.hint"));
    page->toggle(QStringLiteral("inlineActionsField"), tr_("settings.inline_actions.label"),
                 [](SettingsData &s) -> bool & { return s.inlineActions; }, tr_("settings.inline_actions.hint"));
    page->group(tr_("settings.group.visibility"));
    page->toggle(QStringLiteral("showHiddenField"), tr_("settings.show_hidden"),
                 [](SettingsData &s) -> bool & { return s.showHiddenCommands; });
    page->finish();
    return page;
}

FormPage *treeLook(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.tree_style"));
    page->choice(QStringLiteral("treeLookField"), tr_("settings.tree_look"),
                 [](SettingsData &s) -> QString & { return s.treeLook; },
                 {{QStringLiteral("classic"), tr_("settings.tree_look.classic")},
                  {QStringLiteral("explorer"), tr_("settings.tree_look.explorer")}});
    page->choice(QStringLiteral("treeLinesField"), tr_("settings.tree_lines"),
                 [](SettingsData &s) -> int & { return s.treeConnectorStyle; },
                 {{0, tr_("settings.tree_lines.native")},
                  {1, tr_("settings.tree_lines.none")},
                  {2, tr_("settings.tree_lines.continuous")}});

    page->group(tr_("settings.group.folder_tabs"));
    page->toggle(QStringLiteral("treeFolderCardsField"), tr_("settings.tree_folder_cards"),
                 [](SettingsData &s) -> bool & { return s.treeFolderCards; });
    page->choice(QStringLiteral("treeTabsPositionField"), tr_("settings.tree.tabs_position"),
                 [](SettingsData &s) -> QString & { return s.treeTabsPosition; }, positions());
    page->toggle(QStringLiteral("treeSideTabsAutoWidthField"), tr_("settings.tree.side_tabs_auto_width"),
                 [](SettingsData &s) -> bool & { return s.treeSideTabsAutoWidth; });

    QGroupBox *box = page->group(tr_("settings.group.background"));
    QHBoxLayout *imageLayout = nullptr;
    QWidget *imageRow = makeRow(box, &imageLayout);
    auto *image = new QLineEdit(settings.commandsBackgroundImage, imageRow);
    image->setObjectName(QStringLiteral("commandsBgImageField"));
    image->setPlaceholderText(tr_("settings.commands_background.placeholder"));
    image->setReadOnly(true);
    auto *browse = new QPushButton(tr_("settings.commands_background.browse"), imageRow);
    auto *clear = new QPushButton(tr_("settings.commands_background.clear"), imageRow);
    imageLayout->addWidget(image, 1);
    imageLayout->addWidget(browse);
    imageLayout->addWidget(clear);
    sf::addField(page->grid(), box, tr_("settings.commands_background.image"), imageRow);
    QObject::connect(browse, &QPushButton::clicked, page, [page, image]() {
        const QString file = pickOpenFile(page, tr_("settings.commands_background.browse"),
                                          tr_("settings.commands_background.filter"), image->text());
        if (!file.isEmpty()) {
            image->setText(file);
        }
    });
    QObject::connect(clear, &QPushButton::clicked, image, &QLineEdit::clear);

    QHBoxLayout *opacityLayout = nullptr;
    QWidget *opacityRow = makeRow(box, &opacityLayout);
    auto *opacity = new QSlider(Qt::Horizontal, opacityRow);
    opacity->setObjectName(QStringLiteral("commandsBgOpacityField"));
    opacity->setRange(0, 100);
    opacity->setValue(qBound(0, settings.commandsBackgroundOpacity, 100));
    opacity->setStyleSheet(QStringLiteral(
        "QSlider { background: transparent; }"
        "QSlider::groove:horizontal { height: 4px; border-radius: 2px; background: %1; }"
        "QSlider::sub-page:horizontal { height: 4px; border-radius: 2px; background: %2; }"
        "QSlider::handle:horizontal { width: 14px; height: 14px; margin: -5px 0;"
        " border-radius: 7px; background: %2; }")
        .arg(tk::surface2(), tk::accent()));
    auto *percent = new QLabel(QStringLiteral("%1%").arg(opacity->value()), opacityRow);
    QObject::connect(opacity, &QSlider::valueChanged, percent,
                     [percent](int v) { percent->setText(QStringLiteral("%1%").arg(v)); });
    opacityLayout->addWidget(opacity, 1);
    opacityLayout->addWidget(percent);
    sf::addField(page->grid(), box, tr_("settings.commands_background.opacity"), opacityRow);
    page->addWriter([image, opacity](SettingsData &s) {
        s.commandsBackgroundImage = image->text().trimmed();
        s.commandsBackgroundOpacity = opacity->value();
    });
    page->finish();
    return page;
}

FormPage *outputView(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.output_text"));
    page->toggle(QStringLiteral("outputLineNumbersField"), tr_("settings.output.line_numbers"),
                 [](SettingsData &s) -> bool & { return s.outputLineNumbers; });
    page->toggle(QStringLiteral("outputWrapField"), tr_("settings.output.wrap"),
                 [](SettingsData &s) -> bool & { return s.outputWrap; });
    page->toggle(QStringLiteral("outputTimestampsField"), tr_("settings.output.timestamps"),
                 [](SettingsData &s) -> bool & { return s.outputTimestamps; });
    page->toggle(QStringLiteral("outputCompactField"), tr_("settings.output.compact"),
                 [](SettingsData &s) -> bool & { return s.outputCompact; });
    page->toggle(QStringLiteral("outputAutoScrollField"), tr_("settings.output.auto_scroll"),
                 [](SettingsData &s) -> bool & { return s.outputAutoScroll; });
    QSpinBox *font = page->number(QStringLiteral("outputFontSizeField"), tr_("settings.output.font_size"),
                                  [](SettingsData &s) -> int & { return s.outputFontSize; }, 0, 72,
                                  QStringLiteral(" pt"));
    font->setSpecialValueText(tr_("settings.output.font_size.theme")); // 0
    page->finish();
    return page;
}

FormPage *outputTabs(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.output_tabs"));
    page->choice(QStringLiteral("outputTabsPositionField"), tr_("settings.output.tabs_position"),
                 [](SettingsData &s) -> QString & { return s.outputTabsPosition; }, positions());
    page->toggle(QStringLiteral("outputHideFinishedField"), tr_("settings.output.hide_finished"),
                 [](SettingsData &s) -> bool & { return s.outputHideFinished; });
    page->finish();
    return page;
}

FormPage *processes(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    page->group(tr_("settings.group.stop"));
    page->number(QStringLiteral("gracefulStopTimeoutField"), tr_("settings.graceful_stop_timeout"),
                 [](SettingsData &s) -> int & { return s.gracefulStopTimeoutSec; }, 1, 300, QStringLiteral(" s"),
                 tr_("settings.graceful_stop_timeout.hint"));
    page->group(tr_("settings.group.log"));
    QSpinBox *log = page->number(QStringLiteral("outputMaxLogSizeField"), tr_("settings.output_max_log_size"),
                                 [](SettingsData &s) -> int & { return s.outputMaxLogSizeKb; }, 64, 64 * 1024,
                                 QStringLiteral(" KB"));
    log->setSingleStep(256);
    page->finish();
    return page;
}

FormPage *languages(const SettingsData &settings, QWidget *parent)
{
    auto *page = new FormPage(settings, parent);
    QGroupBox *box = page->group(tr_("settings.group.languages"));
    box->setToolTip(tr_("settings.languages.hint"));
    const core::InterpreterSettings defaults;
    page->text(QStringLiteral("languagesPythonField"), tr_("settings.languages.python"),
               [](SettingsData &s) -> QString & { return s.interpreters.python; }, defaults.python,
               tr_("settings.languages.python.tip"));
    page->text(QStringLiteral("languagesNodeField"), tr_("settings.languages.node"),
               [](SettingsData &s) -> QString & { return s.interpreters.node; }, defaults.node,
               tr_("settings.languages.node.tip"));
    page->text(QStringLiteral("languagesPhpField"), tr_("settings.languages.php"),
               [](SettingsData &s) -> QString & { return s.interpreters.php; }, defaults.php,
               tr_("settings.languages.php.tip"));
    page->finish();
    return page;
}

} // namespace kai::ui::form_pages
