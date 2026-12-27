#pragma once

#include <QStringList>

#include "ui/features/settings/form-page.h"

// As páginas de Configurações que são só campos simples.
namespace kai::ui::form_pages {

FormPage *system(const core::SettingsData &settings, QWidget *parent);
FormPage *window(const core::SettingsData &settings, QWidget *parent);
FormPage *documents(const core::SettingsData &settings, QWidget *parent);
FormPage *updates(const core::SettingsData &settings, QWidget *parent);
// O seletor de temas (ThemePicker, objectName "themeField") e o botão "themeImport" são ligados por quem cria.
FormPage *theme(const core::SettingsData &settings, const QStringList &themes, const QString &themesDirPath,
                QWidget *parent);
FormPage *actionBars(const core::SettingsData &settings, QWidget *parent);
FormPage *treeBehavior(const core::SettingsData &settings, QWidget *parent);
FormPage *treeLook(const core::SettingsData &settings, QWidget *parent);
FormPage *outputView(const core::SettingsData &settings, QWidget *parent);
FormPage *outputTabs(const core::SettingsData &settings, QWidget *parent);
FormPage *processes(const core::SettingsData &settings, QWidget *parent);
FormPage *languages(const core::SettingsData &settings, QWidget *parent);

} // namespace kai::ui::form_pages
