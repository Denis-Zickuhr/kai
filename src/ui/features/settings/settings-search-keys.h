#pragma once

#include <QString>
#include <QStringList>

namespace kai::ui {

// Chaves i18n dos textos de cada página das Configurações, para a busca achar um controle sem criar a página.
// Um controle novo entra aqui também: test_settings_dialog confere cada página criada contra esta lista.
QStringList settingsSearchKeys(const QString &pageId);

} // namespace kai::ui
