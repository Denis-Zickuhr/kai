#include "utils/theme-builder.h"

#include "utils/design-tokens.h"

namespace kai::utils {

namespace {
QColor mix(const QColor &a, const QColor &b, double t)
{
    return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * t, a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF() + (b.blueF() - a.blueF()) * t);
}
} // namespace

ThemeColors themeColorsFrom(const QMap<QString, QString> &variables)
{
    auto pick = [&variables](const char *key, const QColor &fallback) {
        const QColor c(variables.value(QLatin1String(key)));
        return c.isValid() ? c : fallback;
    };
    ThemeColors colors;
    for (int i = 0; i < 16; ++i) {
        colors.ansi.append(tokens::ansiColor(i, variables));
    }
    colors.background = pick("bg", QColor(QStringLiteral("#101010")));
    colors.output = pick("terminal_bg", colors.background);
    colors.foreground = pick("terminal_fg", pick("fg", QColor(QStringLiteral("#eeeeee"))));
    colors.cursor = pick("terminal_cursor", colors.foreground);
    colors.selection = pick("terminal_selection", colors.foreground);
    colors.accent = pick("accent_color", colors.ansi.at(4));
    return colors;
}

QJsonObject buildTheme(const QJsonObject &base, const QString &name, const ThemeColors &original, const ThemeColors &colors)
{
    QJsonObject variables = base.value(QStringLiteral("variables")).toObject();
    auto set = [&variables](const QString &key, const QColor &color) { variables.insert(key, color.name()); };
    const QColor bg = colors.background;
    const QColor fg = colors.foreground;
    const QColor accent = colors.accent;

    for (int i = 0; i < 16 && i < colors.ansi.size(); ++i) {
        set(tokens::ansiKey(i), colors.ansi.at(i));
    }
    set(QStringLiteral("terminal_bg"), colors.output);
    set(QStringLiteral("terminal_fg"), fg);
    set(QStringLiteral("terminal_cursor"), colors.cursor);
    set(QStringLiteral("terminal_selection"), colors.selection);

    if (bg != original.background || fg != original.foreground || accent != original.accent) {
        const QColor surface = mix(bg, fg, 0.06);
        const QColor raised = mix(bg, fg, 0.10);
        set(QStringLiteral("bg"), bg);
        set(QStringLiteral("fg"), fg);
        set(QStringLiteral("accent_color"), accent);
        for (const char *key : {"alt_bg", "surface"}) set(QLatin1String(key), surface);
        for (const char *key : {"surface_2", "notes_bg", "notification_bg"}) set(QLatin1String(key), raised);
        for (const char *key : {"code_bg", "edit_bg"}) set(QLatin1String(key), mix(bg, fg, 0.03));
        for (const char *key : {"sel_fg", "code_fg", "edit_fg", "notification_fg"}) set(QLatin1String(key), fg);
        for (const char *key : {"alt_fg", "notes_fg"}) set(QLatin1String(key), mix(bg, fg, 0.75));
        set(QStringLiteral("muted_fg"), mix(bg, fg, 0.60));
        set(QStringLiteral("sel_bg"), mix(bg, accent, 0.25));
        set(QStringLiteral("hover_bg"), mix(bg, fg, 0.09));
        for (const char *key : {"border_color", "code_border"}) set(QLatin1String(key), mix(bg, fg, 0.14));
        auto readable = [&](int index) { return tokens::ensureContrast(colors.ansi.value(index), bg, 3.5); };
        set(QStringLiteral("error_fg"), readable(1));
        set(QStringLiteral("danger_bg"), readable(1));
        set(QStringLiteral("success_fg"), readable(2));
        set(QStringLiteral("warning_fg"), readable(3));
        set(QStringLiteral("find_fg"), readable(3));
        set(QStringLiteral("info_fg"), readable(4));
        set(QStringLiteral("num_fg"), readable(4));
        set(QStringLiteral("gradient_primary_start"), bg);
        set(QStringLiteral("gradient_primary_end"), raised);
        set(QStringLiteral("gradient_secondary_start"), raised);
        set(QStringLiteral("gradient_secondary_end"), mix(raised, accent, 0.20));
        set(QStringLiteral("gradient_tertiary_start"), accent);
        set(QStringLiteral("gradient_tertiary_end"), mix(accent, fg, 0.35));
    }

    QJsonObject theme = base;
    theme.insert(QStringLiteral("name"), name);
    theme.insert(QStringLiteral("variables"), variables);
    return theme;
}

} // namespace kai::utils
