#include "core/screenshot-settings.h"

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace kai::core {

QStringList ScreenshotSettings::hotkeyIds()
{
    return {QStringLiteral("gui"), QStringLiteral("gui_current"), QStringLiteral("gui_all"), QStringLiteral("screen"),
            QStringLiteral("full"), QStringLiteral("ocr")};
}

ScreenshotSettings ScreenshotSettings::clamped() const
{
    const ScreenshotSettings defaults;
    ScreenshotSettings s = *this;
    if (s.defaultMode != QLatin1String("current") && s.defaultMode != QLatin1String("all")) {
        s.defaultMode = defaults.defaultMode;
    }
    if (s.format != QLatin1String("png") && s.format != QLatin1String("jpg")) s.format = defaults.format;
    static const QStringList actions{QStringLiteral("copy"), QStringLiteral("save"), QStringLiteral("copy_and_save"),
                                     QStringLiteral("ask")};
    if (!actions.contains(s.primaryAction)) s.primaryAction = defaults.primaryAction;
    if (s.filenamePattern.trimmed().isEmpty()) s.filenamePattern = defaults.filenamePattern;
    // kai-core não liga o QtGui: confere o formato "#rrggbb" (ou "#aarrggbb").
    static const QRegularExpression hex(QStringLiteral("^#([0-9a-fA-F]{6}|[0-9a-fA-F]{8})$"));
    if (!hex.match(s.color).hasMatch()) s.color = defaults.color;
    s.delaySec = std::clamp(s.delaySec, 0, kMaxDelaySec);
    s.jpgQuality = std::clamp(s.jpgQuality, 1, 100);
    s.historySize = std::clamp(s.historySize, 0, kMaxHistory);
    s.thickness = std::clamp(s.thickness, 1, kMaxThickness);
    s.dimOpacity = std::clamp(s.dimOpacity, 0, kMaxDim);
    return s;
}

QJsonObject ScreenshotSettings::toJson() const
{
    QJsonObject keys;
    for (auto it = hotkeys.constBegin(); it != hotkeys.constEnd(); ++it) {
        if (!it.value().isEmpty()) keys.insert(it.key(), it.value());
    }
    return QJsonObject{
        {QStringLiteral("enabled"), enabled},
        {QStringLiteral("default_mode"), defaultMode},
        {QStringLiteral("delay_sec"), delaySec},
        {QStringLiteral("hide_kai_windows"), hideKaiWindows},
        {QStringLiteral("hotkeys"), keys},
        {QStringLiteral("save_dir"), saveDir},
        {QStringLiteral("filename_pattern"), filenamePattern},
        {QStringLiteral("format"), format},
        {QStringLiteral("jpg_quality"), jpgQuality},
        {QStringLiteral("primary_action"), primaryAction},
        {QStringLiteral("copy_path_after_save"), copyPathAfterSave},
        {QStringLiteral("notify"), notify},
        {QStringLiteral("history_size"), historySize},
        {QStringLiteral("use_theme_color"), useThemeColor},
        {QStringLiteral("color"), color},
        {QStringLiteral("thickness"), thickness},
        {QStringLiteral("show_hints"), showHints},
        {QStringLiteral("show_magnifier"), showMagnifier},
        {QStringLiteral("side_panel_open"), sidePanelOpen},
        {QStringLiteral("dim_opacity"), dimOpacity},
        {QStringLiteral("remember_selection"), rememberSelection},
    };
}

ScreenshotSettings ScreenshotSettings::fromJson(const QJsonObject &obj)
{
    ScreenshotSettings s;
    const auto str = [&obj](const char *key, QString &out) {
        if (obj.value(QLatin1String(key)).isString()) out = obj.value(QLatin1String(key)).toString();
    };
    const auto flag = [&obj](const char *key, bool &out) {
        if (obj.value(QLatin1String(key)).isBool()) out = obj.value(QLatin1String(key)).toBool();
    };
    const auto number = [&obj](const char *key, int &out) {
        if (obj.value(QLatin1String(key)).isDouble()) out = obj.value(QLatin1String(key)).toInt(out);
    };
    flag("enabled", s.enabled);
    str("default_mode", s.defaultMode);
    number("delay_sec", s.delaySec);
    flag("hide_kai_windows", s.hideKaiWindows);
    const QJsonObject keys = obj.value(QStringLiteral("hotkeys")).toObject();
    for (const QString &id : hotkeyIds()) {
        if (!keys.value(id).toString().isEmpty()) s.hotkeys.insert(id, keys.value(id).toString());
    }
    str("save_dir", s.saveDir);
    str("filename_pattern", s.filenamePattern);
    str("format", s.format);
    number("jpg_quality", s.jpgQuality);
    str("primary_action", s.primaryAction);
    flag("copy_path_after_save", s.copyPathAfterSave);
    flag("notify", s.notify);
    number("history_size", s.historySize);
    flag("use_theme_color", s.useThemeColor);
    str("color", s.color);
    number("thickness", s.thickness);
    flag("show_hints", s.showHints);
    flag("show_magnifier", s.showMagnifier);
    flag("side_panel_open", s.sidePanelOpen);
    number("dim_opacity", s.dimOpacity);
    flag("remember_selection", s.rememberSelection);
    return s.clamped();
}

} // namespace kai::core
