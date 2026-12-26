#include "ui/features/settings/form-page.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QLineEdit>
#include <QSpinBox>
#include <QVBoxLayout>

#include "ui/features/settings/tabs/settings-form.h"

namespace kai::ui {

namespace sf = settings_form;

namespace {
QComboBox *makeCombo(QWidget *parent, const QString &name, const QVector<FormPage::Option> &options,
                     const QVariant &current)
{
    auto *combo = new QComboBox(parent);
    combo->setObjectName(name);
    for (const FormPage::Option &option : options) {
        combo->addItem(option.text, option.data);
    }
    combo->setCurrentIndex(qMax(0, combo->findData(current)));
    return combo;
}
} // namespace

FormPage::FormPage(const core::SettingsData &settings, QWidget *parent)
    : QWidget(parent)
    , m_initial(settings)
{
    m_layout = new QVBoxLayout(this);
    m_layout->setContentsMargins(sf::kPageMargin, sf::kPageMargin, sf::kPageMargin, sf::kPageMargin);
    m_layout->setSpacing(sf::kPageSpacing);
}

QGroupBox *FormPage::group(const QString &title)
{
    m_group = sf::makeGroup(this, title, &m_grid);
    m_layout->addWidget(m_group);
    return m_group;
}

QCheckBox *FormPage::toggle(const QString &name, const QString &label, const Field<bool> &field, const QString &tip)
{
    QCheckBox *box = sf::addSwitch(m_grid, m_group, label, field(m_initial), tip);
    box->setObjectName(name);
    addWriter([box, field](core::SettingsData &s) { field(s) = box->isChecked(); });
    return box;
}

QComboBox *FormPage::choice(const QString &name, const QString &label, const Field<QString> &field,
                            const QVector<Option> &options, const QString &tip)
{
    QComboBox *combo = makeCombo(m_group, name, options, field(m_initial));
    sf::addField(m_grid, m_group, label, combo, tip);
    addWriter([combo, field](core::SettingsData &s) { field(s) = combo->currentData().toString(); });
    return combo;
}

QComboBox *FormPage::choice(const QString &name, const QString &label, const Field<int> &field,
                            const QVector<Option> &options, const QString &tip)
{
    QComboBox *combo = makeCombo(m_group, name, options, field(m_initial));
    sf::addField(m_grid, m_group, label, combo, tip);
    addWriter([combo, field](core::SettingsData &s) { field(s) = combo->currentData().toInt(); });
    return combo;
}

QSpinBox *FormPage::number(const QString &name, const QString &label, const Field<int> &field, int min, int max,
                           const QString &suffix, const QString &tip)
{
    auto *spin = new QSpinBox(m_group);
    spin->setObjectName(name);
    spin->setRange(min, max);
    spin->setSuffix(suffix);
    spin->setValue(field(m_initial));
    sf::addField(m_grid, m_group, label, spin, tip);
    addWriter([spin, field](core::SettingsData &s) { field(s) = spin->value(); });
    return spin;
}

QLineEdit *FormPage::text(const QString &name, const QString &label, const Field<QString> &field,
                          const QString &fallback, const QString &tip)
{
    auto *line = new QLineEdit(field(m_initial), m_group);
    line->setObjectName(name);
    line->setPlaceholderText(fallback);
    sf::addField(m_grid, m_group, label, line, tip);
    addWriter([line, field, fallback](core::SettingsData &s) {
        const QString value = line->text().trimmed();
        field(s) = value.isEmpty() ? fallback : value;
    });
    return line;
}

void FormPage::finish()
{
    m_layout->addStretch();
}

void FormPage::write(core::SettingsData &settings) const
{
    for (const auto &writer : m_writers) {
        writer(settings);
    }
}

} // namespace kai::ui
