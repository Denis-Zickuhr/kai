#include "ui/features/settings/theme-creator-dialog.h"

#include <QColorDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QGridLayout>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QVBoxLayout>

#include "ui/shared/dialog-utils.h"
#include "utils/design-tokens.h"
#include "utils/logger.h"
#include "utils/theme-manager.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {

QStringList colorNames()
{
    return {utils::tr(QStringLiteral("theme.color.black")), utils::tr(QStringLiteral("theme.color.red")),
            utils::tr(QStringLiteral("theme.color.green")), utils::tr(QStringLiteral("theme.color.yellow")),
            utils::tr(QStringLiteral("theme.color.blue")), utils::tr(QStringLiteral("theme.color.magenta")),
            utils::tr(QStringLiteral("theme.color.cyan")), utils::tr(QStringLiteral("theme.color.white"))};
}

class ThemePreview : public QWidget {
public:
    ThemePreview(const utils::ThemeColors *colors, QWidget *parent)
        : QWidget(parent)
        , m_colors(colors)
    {
        setStyleSheet(QStringLiteral("background: transparent;"));
    }

    // 9 linhas de texto, com folga para a fonte mono ser mais alta que a da interface.
    QSize sizeHint() const override { return QSize(480, (fontMetrics().height() + 3) * 9 + 24); }
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setBrush(m_colors->output);
        painter.setPen(QPen(QColor(tk::borderColor()), 1));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), tk::radiusMd(), tk::radiusMd());
        QFont mono = font();
        mono.setFamilies({QStringLiteral("JetBrains Mono"), QStringLiteral("Cascadia Code"), QStringLiteral("Ubuntu Mono"),
                          QStringLiteral("Consolas"), QStringLiteral("monospace")});
        painter.setFont(mono);
        const int line = qMin(painter.fontMetrics().height(), (height() - 24) / 9);
        const int second = width() / 2;
        int y = 12 + painter.fontMetrics().ascent();
        painter.setPen(m_colors->foreground);
        const QString title = utils::tr(QStringLiteral("theme.color.foreground"));
        painter.drawText(12, y, title);
        painter.fillRect(QRect(16 + painter.fontMetrics().horizontalAdvance(title), y - painter.fontMetrics().ascent(), 8, line),
                         m_colors->cursor);
        const QStringList names = colorNames();
        for (int i = 0; i < 8; ++i) {
            y += line;
            painter.setPen(m_colors->ansi.at(i));
            painter.drawText(12, y, names.at(i));
            painter.setPen(m_colors->ansi.at(i + 8));
            painter.drawText(second, y, utils::tr(QStringLiteral("theme.color.bright")).arg(names.at(i)));
        }
    }

private:
    const utils::ThemeColors *m_colors;
};

} // namespace

ThemeCreatorDialog::ThemeCreatorDialog(const QString &themesDirPath, const QString &baseTheme, QWidget *parent)
    : QDialog(parent)
    , m_dir(themesDirPath)
{
    setWindowTitle(utils::tr(QStringLiteral("theme.new.title")));
    QString basePath = QDir(m_dir).filePath(baseTheme + QStringLiteral(".json"));
    QFile file(basePath);
    if (file.open(QIODevice::ReadOnly)) {
        m_base = QJsonDocument::fromJson(file.readAll()).object();
    }
    m_original = utils::themeColorsFrom(utils::ThemeManager::readVariables(basePath));
    m_colors = m_original;

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(tk::space(3));

    m_name = new QLineEdit(this);
    m_name->setObjectName(QStringLiteral("themeNameField"));
    connect(m_name, &QLineEdit::textChanged, this, &ThemeCreatorDialog::refresh);
    layout->addWidget(layout_helpers::wrapWithLabel(this, utils::tr(QStringLiteral("theme.new.name")), m_name));

    m_preview = new ThemePreview(&m_colors, this);
    layout->addWidget(m_preview);

    auto *grid = new QGridLayout();
    grid->setHorizontalSpacing(tk::space(2));
    grid->setVerticalSpacing(tk::space(1));
    const QStringList names = colorNames();
    for (int i = 0; i < 8; ++i) {
        grid->addWidget(new QLabel(names.at(i), this), i, 0);
        grid->addWidget(swatch(&m_colors.ansi[i], names.at(i)), i, 1);
        grid->addWidget(swatch(&m_colors.ansi[i + 8], utils::tr(QStringLiteral("theme.color.bright")).arg(names.at(i))), i, 2);
    }
    grid->setColumnMinimumWidth(3, tk::space(6));
    const QList<QPair<QString, QColor *>> others = {
        {utils::tr(QStringLiteral("theme.color.foreground")), &m_colors.foreground},
        {utils::tr(QStringLiteral("theme.color.background")), &m_colors.background},
        {utils::tr(QStringLiteral("theme.color.output")), &m_colors.output},
        {utils::tr(QStringLiteral("theme.color.cursor")), &m_colors.cursor},
        {utils::tr(QStringLiteral("theme.color.selection")), &m_colors.selection},
        {utils::tr(QStringLiteral("theme.color.accent")), &m_colors.accent}};
    for (int i = 0; i < others.size(); ++i) {
        grid->addWidget(new QLabel(others.at(i).first, this), i, 4);
        grid->addWidget(swatch(others.at(i).second, others.at(i).first), i, 5);
    }
    grid->setColumnStretch(6, 1);
    layout->addLayout(grid);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_create = buttons->addButton(utils::tr(QStringLiteral("theme.new.create")), QDialogButtonBox::AcceptRole);
    stripDialogButtonIcons(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &ThemeCreatorDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    refresh();
    resize(520, sizeHint().height());
    centerOnParent(this);
}

QPushButton *ThemeCreatorDialog::swatch(QColor *color, const QString &label)
{
    auto *button = new QPushButton(this);
    button->setAutoDefault(false);
    button->setCursor(Qt::PointingHandCursor);
    button->setAccessibleName(label);
    connect(button, &QPushButton::clicked, this, [this, color, label]() {
        const QColor chosen = QColorDialog::getColor(*color, this, label, QColorDialog::DontUseNativeDialog);
        if (chosen.isValid()) {
            *color = chosen;
            refresh();
        }
    });
    m_swatches.append({button, color});
    return button;
}

QString ThemeCreatorDialog::targetPath() const
{
    // O nome vira o arquivo: só o que é seguro num nome de arquivo.
    const QString name = m_name->text().trimmed();
    static const QRegularExpression safe(QStringLiteral("^[\\p{L}\\p{N}][\\p{L}\\p{N} ._+-]{0,39}$"));
    return safe.match(name).hasMatch() ? QDir(m_dir).filePath(name + QStringLiteral(".json")) : QString();
}

void ThemeCreatorDialog::refresh()
{
    for (const auto &[button, color] : std::as_const(m_swatches)) {
        button->setStyleSheet(QStringLiteral(
            "QPushButton { background-color: %1; border: 1px solid %2; border-radius: %3px; padding: 0px;"
            " min-width: 28px; max-width: 28px; min-height: 22px; max-height: 22px; }")
            .arg(color->name(), tk::borderColor()).arg(tk::radiusMdForHeight(24)));
        button->setToolTip(button->accessibleName() + QStringLiteral(" ") + color->name());
    }
    m_preview->update();
    const QString path = targetPath();
    m_create->setEnabled(!path.isEmpty() && !QFile::exists(path));
}

void ThemeCreatorDialog::setThemeName(const QString &name)
{
    m_name->setText(name);
}

void ThemeCreatorDialog::setColors(const utils::ThemeColors &colors)
{
    m_colors = colors;
    refresh();
}

void ThemeCreatorDialog::accept()
{
    const QString path = targetPath();
    if (path.isEmpty() || QFile::exists(path)) {
        return;
    }
    const QString name = m_name->text().trimmed();
    QSaveFile file(path);
    QDir().mkpath(m_dir);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(utils::buildTheme(m_base, name, m_original, m_colors)).toJson()) < 0 || !file.commit()) {
        utils::Logger::warning("ThemeCreator", QStringLiteral("Não foi possível gravar o tema em '%1'.").arg(path));
        return;
    }
    m_created = name;
    QDialog::accept();
}

} // namespace kai::ui
