#include "utils/design-tokens.h"

#include <qmath.h>

#include <algorithm>
#include <cmath>

namespace kai::utils::tokens {
namespace {

QMap<QString, QString> g_vars;
Density g_density = Density::Comfortable;
Effects g_effects;

// Tema claro ou escuro: as derivações empurram a cor para o lado certo (escurecer no claro, clarear no escuro).
bool isDarkTheme()
{
    const QColor base(value(QStringLiteral("bg"), QStringLiteral("#282a36")));
    return base.isValid() ? base.lightnessF() < 0.5 : true;
}

// Mistura duas cores (t=0 -> a, t=1 -> b).
QColor mix(const QColor &a, const QColor &b, qreal t)
{
    return QColor::fromRgbF(a.redF()   + (b.redF()   - a.redF())   * t,
                            a.greenF() + (b.greenF() - a.greenF()) * t,
                            a.blueF()  + (b.blueF()  - a.blueF())  * t);
}

// Aproxima/afasta do "fundo" conforme o tema, para gerar camadas.
QColor shift(const QColor &c, qreal amount)
{
    return mix(c, isDarkTheme() ? QColor(Qt::white) : QColor(Qt::black), amount);
}

QString hex(const QColor &c) { return c.name(QColor::HexRgb); }

// Lê um token; se ausente, calcula a partir das cores base.
QString derived(const QString &key, const std::function<QString()> &fn)
{
    const QString explicitValue = g_vars.value(key);
    return explicitValue.isEmpty() ? fn() : explicitValue;
}

int intToken(const QString &key, int fallback)
{
    const QString raw = g_vars.value(key);
    if (raw.isEmpty()) {
        return fallback;
    }
    QString digits;
    for (const QChar &ch : raw) {
        if (ch.isDigit()) digits += ch;
        else if (!digits.isEmpty()) break;
    }
    bool ok = false;
    const int parsed = digits.toInt(&ok);
    return ok ? parsed : fallback;
}

} // namespace

void publishTheme(const QMap<QString, QString> &variables) { g_vars = variables; }

QString value(const QString &key, const QString &fallback)
{
    const QString v = g_vars.value(key);
    return v.isEmpty() ? fallback : v;
}

QColor color(const QString &key, const QColor &fallback)
{
    const QColor c(value(key));
    return c.isValid() ? c : fallback;
}

QString bg()     { return value(QStringLiteral("bg"), QStringLiteral("#282a36")); }
QString fg()     { return value(QStringLiteral("fg"), QStringLiteral("#f8f8f2")); }
QString altBg()  { return value(QStringLiteral("alt_bg"), QStringLiteral("#21222c")); }
QString selBg()  { return value(QStringLiteral("sel_bg"), QStringLiteral("#44475a")); }

QString accent()
{
    QString a = g_vars.value(QStringLiteral("accent_color"));
    if (a.isEmpty()) a = g_vars.value(QStringLiteral("accent"));
    return a.isEmpty() ? QStringLiteral("#bd93f9") : a;
}

QString buttonColor()
{
    // "button_color" é variável de tema opcional; ausente, cai no accent.
    QString b = g_vars.value(QStringLiteral("button_color"));
    return b.isEmpty() ? accent() : b;
}

QString buttonFg()
{
    // "button_fg" é opcional; ausente, escolhe preto/branco pelo brilho da cor do botão.
    QString f = g_vars.value(QStringLiteral("button_fg"));
    if (!f.isEmpty()) return f;
    return QColor(buttonColor()).lightnessF() > 0.6
        ? QStringLiteral("#101014") : QStringLiteral("#ffffff");
}

namespace {
double relativeLuminance(const QColor &c)
{
    const auto channel = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
}
double contrastRatio(const QColor &a, const QColor &b)
{
    const double la = relativeLuminance(a);
    const double lb = relativeLuminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}
} // namespace

QColor ensureContrast(const QColor &fg, const QColor &bg, double minRatio)
{
    if (!fg.isValid() || !bg.isValid() || contrastRatio(fg, bg) >= minRatio) {
        return fg;
    }
    const QColor target = relativeLuminance(bg) > 0.4 ? QColor(Qt::black) : QColor(Qt::white);
    for (int step = 1; step <= 20; ++step) {
        const double t = step / 20.0;
        const QColor mixed = QColor::fromRgbF(fg.redF() + (target.redF() - fg.redF()) * t,
                                              fg.greenF() + (target.greenF() - fg.greenF()) * t,
                                              fg.blueF() + (target.blueF() - fg.blueF()) * t);
        if (contrastRatio(mixed, bg) >= minRatio) {
            return mixed;
        }
    }
    return target;
}

QString mutedFg()
{
    return derived(QStringLiteral("muted_fg"), [] {
        return hex(mix(QColor(fg()), QColor(bg()), 0.40));
    });
}

QString tabInactiveFg()
{
    return derived(QStringLiteral("tab_inactive_fg"), [] {
        return hex(mix(QColor(fg()), QColor(bg()), 0.26));
    });
}

QString borderColor()
{
    return derived(QStringLiteral("border_color"), [] {
        return hex(mix(QColor(bg()), QColor(fg()), isDarkTheme() ? 0.14 : 0.18));
    });
}

QString hoverBg()
{
    return derived(QStringLiteral("hover_bg"), [] {
        return hex(shift(QColor(bg()), 0.10));
    });
}

QString treeStripeBg()
{
    // Zebra sutil das árvores/listas (estilo CopyQ), com o mesmo desvio de app-stylesheet.cpp; exposta como token
    // para quem pinta a linha à mão (ex.: DraggableTreeWidget).
    return hex(mix(QColor(bg()), QColor(fg()), isDarkTheme() ? 0.035 : 0.028));
}

// A luz do app vem de cima; as duas cores saem só do tema, calculadas aqui.
QString backdrop()
{
    return hex(mix(QColor(bg()), QColor(Qt::black), isDarkTheme() ? 0.30 : 0.05));
}

QString surface()
{
    // 0.08: em temas sem "surface" próprio (ex.: Dracula) o derivado ficava claro demais perto de bg() e o card
    // mal se distinguia do fundo.
    return derived(QStringLiteral("surface"), [] {
        return hex(shift(QColor(bg()), isDarkTheme() ? 0.08 : 0.03));
    });
}

QString surface2()
{
    // 0.15: mesma razão de surface(), mantendo a distância relativa entre surface e surface2.
    return derived(QStringLiteral("surface_2"), [] {
        return hex(shift(QColor(bg()), isDarkTheme() ? 0.15 : 0.06));
    });
}

// Terminal/código: afunda em relação ao fundo no tema escuro e fica levemente acinzentado no claro.
QString terminalBg()
{
    return derived(QStringLiteral("terminal_bg"), [] {
        const QColor base(bg());
        return hex(isDarkTheme() ? mix(base, QColor(Qt::black), 0.45)
                                 : mix(base, QColor(Qt::black), 0.04));
    });
}

QString ansiKey(int index)
{
    static const char *const names[8] = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
    const int i = qBound(0, index, 15);
    return (i < 8 ? QStringLiteral("ansi_") : QStringLiteral("ansi_bright_")) + QLatin1String(names[i % 8]);
}

QColor ansiColor(int index, const QMap<QString, QString> &variables)
{
    static const char *const fallback[16] = {"#000000", "#cd0000", "#00cd00", "#cdcd00", "#0000ee", "#cd00cd", "#00cdcd", "#e5e5e5",
                                             "#7f7f7f", "#ff0000", "#00ff00", "#ffff00", "#5c5cff", "#ff00ff", "#00ffff", "#ffffff"};
    const QColor themed(variables.value(ansiKey(index)));
    return themed.isValid() ? themed : QColor(QLatin1String(fallback[qBound(0, index, 15)]));
}

QColor ansiColor(int index)
{
    return ansiColor(index, g_vars);
}

QString terminalFg()
{
    return derived(QStringLiteral("terminal_fg"), [] { return fg(); });
}

QString codeBg()
{
    return derived(QStringLiteral("code_bg"), [] {
        const QColor base(bg());
        return hex(isDarkTheme() ? mix(base, QColor(Qt::black), 0.35)
                                 : mix(base, QColor(Qt::black), 0.03));
    });
}

QString codeFg()     { return derived(QStringLiteral("code_fg"), [] { return fg(); }); }
QString codeBorder() { return derived(QStringLiteral("code_border"), [] { return borderColor(); }); }

QString successFg()
{
    return derived(QStringLiteral("success_fg"), [] {
        return isDarkTheme() ? QStringLiteral("#50fa7b") : QStringLiteral("#137a3a");
    });
}

QString errorFg()
{
    return derived(QStringLiteral("error_fg"), [] {
        return isDarkTheme() ? QStringLiteral("#ff5555") : QStringLiteral("#c02626");
    });
}

QString warningFg()
{
    return derived(QStringLiteral("warning_fg"), [] {
        return isDarkTheme() ? QStringLiteral("#f1fa8c") : QStringLiteral("#8a6d00");
    });
}

QString infoFg()
{
    return derived(QStringLiteral("info_fg"), [] {
        return isDarkTheme() ? QStringLiteral("#8be9fd") : QStringLiteral("#0b6b86");
    });
}

QString dangerBg()
{
    return derived(QStringLiteral("danger_bg"), [] { return QStringLiteral("#e81123"); });
}

namespace {
bool g_gradientsEnabled = false;

// "primary" -> "gradient_primary_start"; "" (só chamadas legadas em teste) -> "gradient_start".
QString gradientKey(const QString &slot, const QString &suffix)
{
    return slot.isEmpty()
        ? (QStringLiteral("gradient_") + suffix)
        : (QStringLiteral("gradient_") + slot + QStringLiteral("_") + suffix);
}
} // namespace

void setGradientsEnabled(bool enabled)
{
    g_gradientsEnabled = enabled;
}

bool gradientsEnabled()
{
    return g_gradientsEnabled;
}

bool hasGradient(const QString &slot)
{
    if (!g_gradientsEnabled) {
        return false;
    }
    return !g_vars.value(gradientKey(slot, QStringLiteral("start"))).isEmpty()
        && !g_vars.value(gradientKey(slot, QStringLiteral("end"))).isEmpty();
}

QString gradientStart(const QString &slot)
{
    return value(gradientKey(slot, QStringLiteral("start")), accent());
}

QString gradientEnd(const QString &slot)
{
    return value(gradientKey(slot, QStringLiteral("end")), surface2());
}

int gradientAngle(const QString &slot)
{
    return intToken(gradientKey(slot, QStringLiteral("angle")), 135);
}

QString gradientQss(const QString &property, const QString &slot)
{
    if (!hasGradient(slot)) {
        return QString();
    }
    // Converte o ângulo CSS (0°=esquerda->direita, 90°=cima->baixo, horário) em x1/y1/x2/y2 normalizados [0,1], que o QSS do Qt usa.
    const qreal rad = qDegreesToRadians(static_cast<qreal>(gradientAngle(slot)));
    const qreal dx = qSin(rad);
    const qreal dy = -qCos(rad);
    const qreal x1 = 0.5 - dx * 0.5, y1 = 0.5 - dy * 0.5;
    const qreal x2 = 0.5 + dx * 0.5, y2 = 0.5 + dy * 0.5;
    return QStringLiteral("%1: qlineargradient(x1:%2, y1:%3, x2:%4, y2:%5, "
                          "stop:0 %6, stop:1 %7);")
        .arg(property)
        .arg(x1, 0, 'f', 3).arg(y1, 0, 'f', 3).arg(x2, 0, 'f', 3).arg(y2, 0, 'f', 3)
        .arg(gradientStart(slot), gradientEnd(slot));
}

int radiusSm()
{
    switch (g_effects.cornerStyle) {
    case 0: return 0;
    case 2: return 8;
    default: return intToken(QStringLiteral("radius_sm"), 5);
    }
}

int radiusMdForHeight(int height)
{
    return qMin(radiusMd(), qMax(0, (height - 6) / 2));
}

int radiusMd()
{
    switch (g_effects.cornerStyle) {
    case 0: return 0;
    case 2: return 16;
    default: return intToken(QStringLiteral("radius_md"), 9);
    }
}

int radiusLg()
{
    switch (g_effects.cornerStyle) {
    case 0: return 0;
    case 2: return 24;
    default: return intToken(QStringLiteral("radius_lg"), 14);
    }
}

// Grade de 4px.
int space(int steps)
{
    const int unit = (g_density == Density::Compact) ? 3 : 4;
    return unit * (steps < 0 ? 0 : steps);
}

int floatingButtonSize()
{
    return controlHeight() + space(1);
}

int floatingIconSize()
{
    return 22;
}

int iconButtonSize()
{
    return (g_density == Density::Compact) ? 26 : 30;
}

int controlHeight()
{
    return (g_density == Density::Compact) ? 28 : 32;
}

QString fontFamily()
{
    return value(QStringLiteral("font_family"), QStringLiteral("Ubuntu"));
}

QString monoFamily()
{
    return value(QStringLiteral("mono_family"),
                 QStringLiteral("'JetBrains Mono','Cascadia Code','Fira Code',"
                                "'Ubuntu Mono',Consolas,monospace"));
}

QStringList monoFamilies()
{
    QStringList families;
    for (QString family : monoFamily().split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        family = family.trimmed();
        if (family.startsWith(QLatin1Char('\'')) && family.endsWith(QLatin1Char('\''))) {
            family = family.mid(1, family.size() - 2);
        }
        if (!family.isEmpty()) {
            families << family;
        }
    }
    return families;
}

QFont monoFont(int pointSize)
{
    QFont f;
    f.setFamilies(monoFamilies());
    f.setStyleHint(QFont::Monospace);
    f.setFixedPitch(true);
    f.setPointSize(pointSize > 0 ? pointSize : fontSizePt());
    return f;
}

int fontSizePt()      { return intToken(QStringLiteral("font_size"), 12) - (g_density == Density::Compact ? 1 : 0); }
int fontSizeSmallPt() { return qMax(7, fontSizePt() - 2); }
int fontSizeTitlePt() { return fontSizePt() + 1; }
int titleWeight()     { return intToken(QStringLiteral("title_weight"), 600); }

Density density() { return g_density; }
void setDensity(Density d) { g_density = d; }
bool flatChrome() { return g_density == Density::Compact; }
bool borderless() { return g_effects.borderless; }

const Effects &effects() { return g_effects; }
void setEffects(const Effects &e) { g_effects = e; }

QString codeAreaQss()
{
    return QStringLiteral(
        "background-color: %1; color: %2; border: 1px solid %3;"
        " border-radius: %4px; font-family: %5;")
        .arg(codeBg(), codeFg(), codeBorder())
        .arg(radiusMd())
        .arg(monoFamily());
}

} // namespace kai::utils::tokens
