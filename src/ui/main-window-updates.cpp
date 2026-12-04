// MainWindow: "Buscar atualização" (menu Ajuda, Configurações, Ajuda e boas-vindas).
#include "ui/main-window.h"

#include "core/update-model.h"
#include "ui/features/updates/update-dialog.h"

namespace kai::ui {

void MainWindow::showUpdateDialog(QWidget *parent, std::optional<bool> includeBetas)
{
    const QString version = QStringLiteral(KAI_VERSION_STRING);
    const QString configDir = m_configManager.configDirPath();
    UpdateDialog::Context context;
    context.checker = engine::UpdateChecker::defaultOptions(core::updateCachePath(configDir), version);
    context.currentVersion = version;
    context.stateFile = core::updateStatePath(configDir);
    context.includeBetas = includeBetas.value_or(
        m_configManager.loadSettings().updates.includeBetas.value_or(core::defaultIncludeBetas(version)));
    UpdateDialog dialog(context, parent ? parent : this);
    dialog.exec();
}

} // namespace kai::ui
