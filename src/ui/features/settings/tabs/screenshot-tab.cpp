#include "ui/features/settings/tabs/screenshot-tab.h"

#include <QCheckBox>
#include <QClipboard>
#include <QColorDialog>
#include <QComboBox>
#include <QDateTime>
#include <QGroupBox>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "core/screenshot-filename.h"
#include "engine/screenshot/session-detect.h"
#include "ui/features/settings/tabs/settings-form.h"
#include "ui/shared/file-dialogs.h"
#include "ui/shared/shortcut-capture-field.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace {

QSpinBox *makeSpin(QWidget *parent, int min, int max, int value, const QString &suffix = QString())
{
    auto *box = new QSpinBox(parent);
    box->setRange(min, max);
    box->setSuffix(suffix);
    box->setValue(value);
    return box;
}

QString tr_(const char *key)
{
    return utils::tr(QLatin1String(key));
}

} // namespace

ScreenshotTab::ScreenshotTab(const core::ScreenshotSettings &settings, QWidget *parent, int sections)
    : QWidget(parent), m_original(settings), m_color(settings.color)
{
    m_captureEnabled = settings.enabled;
    namespace sf = settings_form;
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(sf::kPageMargin, sf::kPageMargin, sf::kPageMargin, sf::kPageMargin);
    layout->setSpacing(sf::kPageSpacing);
    QGridLayout *grid = nullptr;
    const auto group = [&](const char *key, bool dependsOnEnabled) {
        auto *box = sf::makeGroup(this, tr_(key), &grid);
        layout->addWidget(box);
        if (dependsOnEnabled) m_groups << box;
        return box;
    };

    if (sections & Capture) {
    auto *general = group("settings.screenshot.group.general", false);
    m_enabled = sf::addSwitch(grid, general, tr_("settings.screenshot.enabled"), settings.enabled);
    m_enabled->setObjectName(QStringLiteral("screenshotEnabled"));
    auto *behaviour = group("settings.screenshot.group.capture", true);
    m_mode = new QComboBox(behaviour);
    m_mode->addItem(tr_("settings.screenshot.default_mode.current"), QStringLiteral("current"));
    m_mode->addItem(tr_("settings.screenshot.default_mode.all"), QStringLiteral("all"));
    m_mode->setCurrentIndex(qMax(0, m_mode->findData(settings.defaultMode)));
    sf::addField(grid, behaviour, tr_("settings.screenshot.default_mode"), m_mode);
    m_delay = makeSpin(behaviour, 0, core::ScreenshotSettings::kMaxDelaySec, settings.delaySec, QStringLiteral(" s"));
    sf::addField(grid, behaviour, tr_("settings.screenshot.delay"), m_delay);
    m_hideKai = sf::addSwitch(grid, behaviour, tr_("settings.screenshot.hide_kai_windows"), settings.hideKaiWindows);

    }

    if (sections & Shortcuts) {
    auto *shortcuts = group("settings.screenshot.group.shortcuts", true);
    const engine::SessionKind session = engine::detectCurrentSession();
    if (session == engine::SessionKind::Wayland) {
        // Sem atalho global confiável: o ambiente cria um que roda o comando.
        const QString command = QStringLiteral("kai screenshot gui");
        auto *line = new QLineEdit(command, shortcuts);
        line->setReadOnly(true);
        sf::addField(grid, shortcuts, tr_("settings.screenshot.hotkey.wayland"), line);
        auto *copy = new QPushButton(tr_("settings.screenshot.copy_command"), shortcuts);
        copy->setAutoDefault(false);
        connect(copy, &QPushButton::clicked, this, [command]() { QGuiApplication::clipboard()->setText(command); });
        grid->addWidget(copy, sf::nextRow(grid), 1, Qt::AlignLeft);
    }
    for (const QString &id : core::ScreenshotSettings::hotkeyIds()) {
        auto *host = new QWidget(shortcuts);
        host->setObjectName(QStringLiteral("screenshotHotkeyHost"));
        host->setStyleSheet(QStringLiteral("#screenshotHotkeyHost { background: transparent; }"));
        auto *row = new QHBoxLayout(host);
        row->setContentsMargins(0, 0, 0, 0);
        auto *field = new ShortcutCaptureField(settings.hotkeys.value(id), host);
        field->setObjectName(QStringLiteral("screenshotHotkey_") + id);
        auto *status = new QLabel(host);
        status->setObjectName(QStringLiteral("screenshotHotkeyStatus_") + id);
        status->setProperty("kaiRole", QStringLiteral("caption"));
        status->setStyleSheet(QStringLiteral("background: transparent;"));
        row->addWidget(field, 1);
        row->addWidget(status);
        m_hotkeys.insert(id, field);
        m_status.insert(id, status);
        // Chaves: settings.screenshot.hotkey.gui|gui_current|gui_all|screen|full|ocr
        sf::addField(grid, shortcuts, utils::tr(QStringLiteral("settings.screenshot.hotkey.") + id), host);
        host->setVisible(session != engine::SessionKind::Wayland);
        if (auto *label = grid->itemAtPosition(grid->rowCount() - 1, 0)) {
            label->widget()->setVisible(session != engine::SessionKind::Wayland);
        }
    }

    auto *globalLink = new QPushButton(tr_("settings.screenshot.global_shortcuts"), shortcuts);
    globalLink->setObjectName(QStringLiteral("screenshotShortcutsLink"));
    globalLink->setFlat(true);
    globalLink->setCursor(Qt::PointingHandCursor);
    globalLink->setStyleSheet(QStringLiteral(
        "QPushButton { background: transparent; border: none; border-radius: %2px; padding: 0px; color: %1;"
        " text-align: left; } QPushButton:hover { text-decoration: underline; }")
        .arg(utils::tokens::accent()).arg(utils::tokens::radiusSm()));
    connect(globalLink, &QPushButton::clicked, this, &ScreenshotTab::openShortcutsRequested);
    grid->addWidget(globalLink, sf::nextRow(grid), 0, 1, 2, Qt::AlignLeft);

    }

    if (sections & Saving) {
    auto *saving = group("settings.screenshot.group.save", true);
    auto *dirHost = new QWidget(saving);
    dirHost->setObjectName(QStringLiteral("screenshotDirHost"));
    dirHost->setStyleSheet(QStringLiteral("#screenshotDirHost { background: transparent; }"));
    auto *dirRow = new QHBoxLayout(dirHost);
    dirRow->setContentsMargins(0, 0, 0, 0);
    m_saveDir = new QLineEdit(settings.saveDir, dirHost);
    m_saveDir->setObjectName(QStringLiteral("screenshotSaveDir"));
    m_saveDir->setPlaceholderText(tr_("settings.screenshot.save_dir.ask"));
    auto *pick = new QPushButton(tr_("settings.screenshot.save_dir.pick"), dirHost);
    pick->setAutoDefault(false);
    connect(pick, &QPushButton::clicked, this, [this]() {
        const QString chosen = pickDirectory(this, tr_("settings.screenshot.save_dir.pick"));
        if (!chosen.isEmpty()) m_saveDir->setText(chosen);
    });
    dirRow->addWidget(m_saveDir, 1);
    dirRow->addWidget(pick);
    sf::addField(grid, saving, tr_("settings.screenshot.save_dir"), dirHost);
    m_pattern = new QLineEdit(settings.filenamePattern, saving);
    m_pattern->setObjectName(QStringLiteral("screenshotPattern"));
    sf::addField(grid, saving, tr_("settings.screenshot.filename_pattern"), m_pattern);
    m_preview = new QLabel(saving);
    m_preview->setObjectName(QStringLiteral("screenshotPreview"));
    m_preview->setProperty("kaiRole", QStringLiteral("caption"));
    m_preview->setStyleSheet(QStringLiteral("background: transparent;"));
    grid->addWidget(m_preview, sf::nextRow(grid), 1);
    m_format = new QComboBox(saving);
    m_format->setObjectName(QStringLiteral("screenshotFormat"));
    m_format->addItem(QStringLiteral("PNG"), QStringLiteral("png"));
    m_format->addItem(QStringLiteral("JPG"), QStringLiteral("jpg"));
    m_format->setCurrentIndex(qMax(0, m_format->findData(settings.format)));
    sf::addField(grid, saving, tr_("settings.screenshot.format"), m_format);
    m_qualityLabel = new QLabel(tr_("settings.screenshot.jpg_quality"), saving);
    m_quality = makeSpin(saving, 1, 100, settings.jpgQuality);
    m_quality->setObjectName(QStringLiteral("screenshotQuality"));
    const int qualityRow = sf::nextRow(grid);
    grid->addWidget(m_qualityLabel, qualityRow, 0);
    grid->addWidget(m_quality, qualityRow, 1, Qt::AlignLeft);

    auto *after = group("settings.screenshot.group.after", true);
    m_action = new QComboBox(after);
    for (const char *action : {"copy", "save", "copy_and_save", "ask"}) {
        // Chaves: settings.screenshot.primary_action.copy|save|copy_and_save|ask
        m_action->addItem(utils::tr(QStringLiteral("settings.screenshot.primary_action.") + QLatin1String(action)),
                          QLatin1String(action));
    }
    m_action->setCurrentIndex(qMax(0, m_action->findData(settings.primaryAction)));
    sf::addField(grid, after, tr_("settings.screenshot.primary_action"), m_action);
    m_copyPath = sf::addSwitch(grid, after, tr_("settings.screenshot.copy_path"), settings.copyPathAfterSave);
    m_notify = sf::addSwitch(grid, after, tr_("settings.screenshot.notify"), settings.notify);
    m_history = makeSpin(after, 0, core::ScreenshotSettings::kMaxHistory, settings.historySize);
    sf::addField(grid, after, tr_("settings.screenshot.history_size"), m_history);

    }

    if (sections & Editor) {
    auto *annotation = group("settings.screenshot.group.annotation", true);
    m_themeColor = sf::addSwitch(grid, annotation, tr_("settings.screenshot.use_theme_color"), settings.useThemeColor);
    m_themeColor->setObjectName(QStringLiteral("screenshotThemeColor"));
    m_colorButton = new QPushButton(annotation);
    m_colorButton->setObjectName(QStringLiteral("screenshotColor"));
    m_colorButton->setAutoDefault(false);
    connect(m_colorButton, &QPushButton::clicked, this, &ScreenshotTab::chooseColor);
    sf::addField(grid, annotation, tr_("settings.screenshot.color"), m_colorButton);
    setColor(m_color);
    m_thickness = makeSpin(annotation, 1, core::ScreenshotSettings::kMaxThickness, settings.thickness,
                           QStringLiteral(" px"));
    sf::addField(grid, annotation, tr_("settings.screenshot.thickness"), m_thickness);

    auto *interface = group("settings.screenshot.group.interface", true);
    m_hints = sf::addSwitch(grid, interface, tr_("settings.screenshot.show_hints"), settings.showHints);
    m_magnifier = sf::addSwitch(grid, interface, tr_("settings.screenshot.show_magnifier"), settings.showMagnifier);
    m_sidePanel = sf::addSwitch(grid, interface, tr_("settings.screenshot.side_panel_open"), settings.sidePanelOpen);
    m_dim = makeSpin(interface, 0, core::ScreenshotSettings::kMaxDim, settings.dimOpacity, QStringLiteral(" %"));
    sf::addField(grid, interface, tr_("settings.screenshot.dim_opacity"), m_dim);
    m_remember = sf::addSwitch(grid, interface, tr_("settings.screenshot.remember_selection"),
                               settings.rememberSelection);
    }
    layout->addStretch();

    if (m_enabled) {
        connect(m_enabled, &QCheckBox::toggled, this, &ScreenshotTab::setCaptureEnabled);
    }
    if (m_themeColor) {
        connect(m_themeColor, &QCheckBox::toggled, this, &ScreenshotTab::updateDependencies);
    }
    if (m_format) {
        connect(m_format, &QComboBox::currentIndexChanged, this, &ScreenshotTab::updateDependencies);
        connect(m_format, &QComboBox::currentIndexChanged, this, &ScreenshotTab::updatePreview);
        connect(m_pattern, &QLineEdit::textChanged, this, &ScreenshotTab::updatePreview);
    }
    updateDependencies();
    updatePreview();
}

void ScreenshotTab::setCaptureEnabled(bool enabled)
{
    m_captureEnabled = enabled;
    updateDependencies();
}

void ScreenshotTab::updateDependencies()
{
    for (QWidget *group : std::as_const(m_groups)) group->setEnabled(m_captureEnabled);
    if (m_format) {
        const bool jpg = m_format->currentData().toString() == QLatin1String("jpg");
        m_quality->setVisible(jpg);
        m_qualityLabel->setVisible(jpg);
    }
    if (m_themeColor) m_colorButton->setEnabled(!m_themeColor->isChecked());
}

void ScreenshotTab::updatePreview()
{
    if (!m_preview) return;
    core::ScreenshotFilenameContext context;
    context.screen = QStringLiteral("DP-1");
    context.width = 1920;
    context.height = 1080;
    m_preview->setText(core::expandScreenshotFilename(m_pattern->text(), QDateTime::currentDateTime(), context)
                       + QLatin1Char('.') + m_format->currentData().toString());
}

void ScreenshotTab::chooseColor()
{
    const QColor chosen = QColorDialog::getColor(QColor(m_color), this);
    if (chosen.isValid()) setColor(chosen.name());
}

void ScreenshotTab::setColor(const QString &color)
{
    m_color = color;
    m_colorButton->setText(color);
    m_colorButton->setStyleSheet(QStringLiteral(
        "QPushButton { background: %1; color: %2; border: 1px solid %3; border-radius: %4px; padding: 4px 12px; }"
        "QPushButton:disabled { background: transparent; color: %5; }")
        .arg(color, QColor(color).lightness() > 128 ? QStringLiteral("#000000") : QStringLiteral("#ffffff"),
             utils::tokens::borderColor())
        .arg(utils::tokens::radiusSm())
        .arg(utils::tokens::mutedFg()));
}

QMap<QString, QString> ScreenshotTab::hotkeys() const
{
    QMap<QString, QString> out;
    for (auto it = m_hotkeys.constBegin(); it != m_hotkeys.constEnd(); ++it) {
        const QString sequence = it.value()->keySequenceString();
        if (!sequence.isEmpty()) out.insert(it.key(), sequence);
    }
    return out;
}

QWidget *ScreenshotTab::fieldWithSequence(const QString &sequence) const
{
    for (ShortcutCaptureField *field : m_hotkeys) {
        if (field->keySequenceString() == sequence) return field;
    }
    return nullptr;
}

void ScreenshotTab::setHotkeyStatus(const QString &id, const QString &text)
{
    if (QLabel *label = m_status.value(id)) label->setText(text);
}

core::ScreenshotSettings ScreenshotTab::settings() const
{
    core::ScreenshotSettings s = m_original;
    writeTo(s);
    return s.clamped();
}

void ScreenshotTab::writeTo(core::ScreenshotSettings &s) const
{
    if (m_enabled) {
        s.enabled = m_enabled->isChecked();
        s.defaultMode = m_mode->currentData().toString();
        s.delaySec = m_delay->value();
        s.hideKaiWindows = m_hideKai->isChecked();
    }
    if (!m_hotkeys.isEmpty()) {
        s.hotkeys = hotkeys();
    }
    if (m_saveDir) {
        s.saveDir = m_saveDir->text().trimmed();
        s.filenamePattern = m_pattern->text().trimmed();
        s.format = m_format->currentData().toString();
        s.jpgQuality = m_quality->value();
        s.primaryAction = m_action->currentData().toString();
        s.copyPathAfterSave = m_copyPath->isChecked();
        s.notify = m_notify->isChecked();
        s.historySize = m_history->value();
    }
    if (m_themeColor) {
        s.useThemeColor = m_themeColor->isChecked();
        s.color = m_color;
        s.thickness = m_thickness->value();
        s.showHints = m_hints->isChecked();
        s.showMagnifier = m_magnifier->isChecked();
        s.sidePanelOpen = m_sidePanel->isChecked();
        s.dimOpacity = m_dim->value();
        s.rememberSelection = m_remember->isChecked();
    }
}

} // namespace kai::ui
