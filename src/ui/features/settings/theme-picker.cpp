#include "ui/features/settings/theme-picker.h"

#include <QAbstractButton>
#include <QButtonGroup>
#include <QDir>
#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui/features/settings/theme-creator-dialog.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/theme-manager.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {

constexpr int kPreviewHeight = 96;
constexpr int kPad = 6;

// Miniatura do app com as cores que o tema de fato põe na tela: menu, lista de comandos, seleção, Saída e botão.
class ThemeCard : public QAbstractButton {
public:
    ThemeCard(const QString &name, const QMap<QString, QString> &variables, QWidget *parent)
        : QAbstractButton(parent)
        , m_variables(variables)
    {
        setText(name);
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedHeight(kPreviewHeight + fontMetrics().height() + 3 * kPad + 4);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override { return QSize(200, height()); }

protected:
    QColor pick(const char *key, const QColor &fallback) const
    {
        const QColor color(m_variables.value(QLatin1String(key)));
        return color.isValid() ? color : fallback;
    }

    void paintEvent(QPaintEvent *) override
    {
        const QColor bg = pick("bg", QColor(QStringLiteral("#101010")));
        const QColor fg = pick("fg", QColor(QStringLiteral("#eeeeee")));
        const QColor surface = pick("surface", pick("alt_bg", bg));
        const QColor border = pick("border_color", surface);
        const QColor muted = pick("muted_fg", fg);
        const QColor accent = pick("accent_color", fg);

        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const bool marked = isChecked() || hasFocus() || underMouse();
        const QRectF card = QRectF(rect()).adjusted(1, 1, -1, -1);
        painter.setPen(QPen(marked ? QColor(tk::accent()) : QColor(tk::borderColor()), isChecked() ? 2 : 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(card, tk::radiusMd(), tk::radiusMd());

        const QRectF window(kPad, kPad, width() - 2 * kPad, kPreviewHeight);
        const qreal radius = tk::radiusSm();
        QPainterPath clip;
        clip.addRoundedRect(window, radius, radius);
        painter.save();
        painter.setClipPath(clip);
        painter.fillRect(window, bg);
        painter.setPen(Qt::NoPen);
        auto bar = [&painter](qreal x, qreal y, qreal w, const QColor &color, qreal h = 4) {
            painter.setBrush(color);
            painter.drawRoundedRect(QRectF(x, y, w, h), h / 2, h / 2);
        };
        // Barra de menu.
        painter.fillRect(QRectF(window.left(), window.top(), window.width(), 14), surface);
        bar(window.left() + 6, window.top() + 5, 10, accent);
        for (int i = 0; i < 3; ++i) {
            bar(window.left() + 22 + i * 22, window.top() + 5, 16, muted);
        }
        // Lista de comandos, com um item selecionado.
        const qreal listWidth = window.width() * 0.36;
        const QRectF list(window.left(), window.top() + 15, listWidth, window.height() - 15);
        painter.fillRect(list, surface);
        painter.fillRect(QRectF(list.left(), list.top() + 16, list.width(), 13), pick("sel_bg", border));
        const qreal widths[] = {0.62, 0.75, 0.5, 0.68, 0.45};
        for (int i = 0; i < 5; ++i) {
            bar(list.left() + 8, list.top() + 7 + i * 13, (list.width() - 16) * widths[i], i == 1 ? accent : fg);
        }
        painter.fillRect(QRectF(list.right(), list.top(), 1, list.height()), border);
        // Saída.
        const QRectF output(list.right() + 1, list.top(), window.right() - list.right() - 1, list.height());
        const QColor terminalBg = pick("terminal_bg", bg);
        painter.fillRect(output, terminalBg);
        QFont mono = font();
        mono.setFamilies({QStringLiteral("JetBrains Mono"), QStringLiteral("Cascadia Code"), QStringLiteral("Ubuntu Mono"),
                          QStringLiteral("Consolas"), QStringLiteral("monospace")});
        mono.setPixelSize(10);
        painter.setFont(mono);
        const QColor text = pick("terminal_fg", fg);
        const QList<QPair<QString, QColor>> lines = {{QStringLiteral("$ ls"), text},
                                                     {QStringLiteral("docs  src"), tk::ansiColor(4, m_variables)},
                                                     {QStringLiteral("✓ build"), pick("success_fg", text)},
                                                     {QStringLiteral("✗ test"), pick("error_fg", text)}};
        qreal y = output.top() + 13;
        for (const auto &[line, color] : lines) {
            painter.setPen(tk::ensureContrast(color, terminalBg, 3.0));
            painter.drawText(QPointF(output.left() + 7, y), line);
            y += 13;
        }
        painter.setPen(Qt::NoPen);
        painter.setBrush(accent);
        painter.drawRoundedRect(QRectF(output.right() - 32, output.bottom() - 17, 26, 11), qMin<qreal>(radius, 5.5),
                                qMin<qreal>(radius, 5.5));
        painter.restore();
        painter.setPen(QPen(border, 1));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(window, radius, radius);

        QFont nameFont = font();
        nameFont.setBold(isChecked());
        painter.setFont(nameFont);
        painter.setPen(QColor(tk::fg()));
        const QRect nameRect(kPad + 2, int(window.bottom()) + 2, width() - 2 * kPad - 4, height() - int(window.bottom()) - 4);
        painter.drawText(nameRect, Qt::AlignCenter, painter.fontMetrics().elidedText(this->text(), Qt::ElideRight, nameRect.width()));
    }

private:
    QMap<QString, QString> m_variables;
};

} // namespace

ThemePicker::ThemePicker(const QString &themesDirPath, const QStringList &themes, const QString &current, QWidget *parent)
    : QWidget(parent)
    , m_dir(themesDirPath)
{
    setStyleSheet(QStringLiteral("ThemePicker, QWidget#themePickerHost { background: transparent; }"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(tk::space(2));

    auto *add = new QPushButton(utils::tr(QStringLiteral("settings.theme.new")), this);
    add->setObjectName(QStringLiteral("themeNew"));
    add->setIcon(LucideIcons::icon(QStringLiteral("plus"), QColor(tk::mutedFg()), 14));
    add->setAutoDefault(false);
    connect(add, &QPushButton::clicked, this, &ThemePicker::addNewTheme);
    layout->addWidget(add, 0, Qt::AlignLeft);

    auto *host = new QWidget(this);
    host->setObjectName(QStringLiteral("themePickerHost"));
    m_grid = new QGridLayout(host);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(tk::space(2));
    layout->addWidget(host);

    m_group = new QButtonGroup(this);
    QStringList all = themes;
    if (!current.isEmpty() && !all.contains(current)) {
        all << current;
    }
    setThemes(all);
    setCurrentTheme(current);
}

void ThemePicker::setThemes(const QStringList &themes)
{
    const QString previous = currentTheme();
    m_themes = themes;
    for (QAbstractButton *card : m_group->buttons()) {
        m_group->removeButton(card);
        delete card;
    }
    for (int i = 0; i < themes.size(); ++i) {
        const auto variables = utils::ThemeManager::readVariables(QDir(m_dir).filePath(themes.at(i) + QStringLiteral(".json")));
        auto *card = new ThemeCard(themes.at(i), variables, m_grid->parentWidget());
        card->setProperty("themeName", themes.at(i));
        m_group->addButton(card);
        m_grid->addWidget(card, i / 2, i % 2);
    }
    setCurrentTheme(previous);
}

QString ThemePicker::currentTheme() const
{
    const QAbstractButton *card = m_group->checkedButton();
    return card ? card->property("themeName").toString() : QString();
}

void ThemePicker::setCurrentTheme(const QString &name)
{
    for (QAbstractButton *card : m_group->buttons()) {
        if (card->property("themeName").toString() == name) {
            card->setChecked(true);
        }
    }
}

void ThemePicker::addNewTheme()
{
    ThemeCreatorDialog dialog(m_dir, currentTheme(), this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    QStringList names = m_themes;
    names << dialog.createdTheme();
    names.sort();
    setThemes(names);
    setCurrentTheme(dialog.createdTheme()); // vale ao Aplicar
}

} // namespace kai::ui
