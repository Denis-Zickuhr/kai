#pragma once

#include <QVector>
#include <QWidget>

#include <functional>

#include "core/config-manager.h"

class QCheckBox;
class QComboBox;
class QGridLayout;
class QGroupBox;
class QLineEdit;
class QSpinBox;
class QVBoxLayout;

namespace kai::ui {

// Página de Configurações feita de campos ligados ao SettingsData: cada campo sabe de onde vem e para onde volta, então
// write() grava só o que a página mostra.
class FormPage : public QWidget {
    Q_OBJECT

public:
    template <class T> using Field = std::function<T &(core::SettingsData &)>;
    struct Option {
        QVariant data;
        QString text;
    };

    explicit FormPage(const core::SettingsData &settings, QWidget *parent = nullptr);

    // Começa um grupo (os campos seguintes entram nele).
    QGroupBox *group(const QString &title);
    QGridLayout *grid() const { return m_grid; }

    QCheckBox *toggle(const QString &name, const QString &label, const Field<bool> &field, const QString &tip = {});
    QComboBox *choice(const QString &name, const QString &label, const Field<QString> &field,
                      const QVector<Option> &options, const QString &tip = {});
    QComboBox *choice(const QString &name, const QString &label, const Field<int> &field, const QVector<Option> &options,
                      const QString &tip = {});
    QSpinBox *number(const QString &name, const QString &label, const Field<int> &field, int min, int max,
                     const QString &suffix = {}, const QString &tip = {});
    // Vazio grava `fallback`.
    QLineEdit *text(const QString &name, const QString &label, const Field<QString> &field, const QString &fallback,
                    const QString &tip = {});

    // Para o que não é um campo simples.
    void addWriter(std::function<void(core::SettingsData &)> writer) { m_writers.append(std::move(writer)); }
    const core::SettingsData &initial() const { return m_initial; }
    // Depois do último grupo.
    void finish();

    void write(core::SettingsData &settings) const;

private:
    mutable core::SettingsData m_initial;
    QVBoxLayout *m_layout = nullptr;
    QGroupBox *m_group = nullptr;
    QGridLayout *m_grid = nullptr;
    QVector<std::function<void(core::SettingsData &)>> m_writers;
};

} // namespace kai::ui
