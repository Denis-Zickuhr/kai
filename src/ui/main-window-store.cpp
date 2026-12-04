#include "core/project-bundle-write.h"
#include "engine/project-sync-manager.h"
#include "engine/store-installer.h"
#include "ui/main-window.h"

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include "core/store-local.h"
#include "ui/features/collections/project-selector.h"
#include "utils/logger.h"
#include "utils/path-format.h"
#include "utils/translation-manager.h"

namespace kai::ui {

bool MainWindow::installStorePackage(const core::StoreInstallRequest &request, QString &message)
{
    const core::StoreLocalState local(m_configManager.configDirPath());
    core::StoreInstalledRecord record;
    record.provider = request.providerId;
    record.package = request.packageId;
    record.version = request.version;
    record.kind = request.kind;
    record.installedAt = QDateTime::currentDateTimeUtc();

    if (request.kaiFilePath.isEmpty() || !QFileInfo::exists(request.kaiFilePath)) {
        message = utils::tr(QStringLiteral("store.install.missing_content"));
        return false;
    }

    // Ambientes e perfis de terminal vêm num pacote de configuração: só essa categoria entra.
    if (request.kind == QLatin1String("environment") || request.kind == QLatin1String("profile")) {
        core::ConfigManager::ImportResult package;
        QString readError;
        if (!readConfigPackage(request.kaiFilePath, package, readError)) {
            message = utils::tr(QStringLiteral("importcfg.failed")).arg(readError);
            return false;
        }
        ImportSelectionDialog::Selection selection;
        selection.commands = false;
        selection.collections = false;
        selection.settings = false;
        selection.globalActions = false;
        selection.actionCommands = false;
        selection.environments = request.kind == QLatin1String("environment");
        selection.terminalProfiles = request.kind == QLatin1String("profile");
        applyConfigImport(package, selection, message);
        local.recordInstall(record);
        return true;
    }

    // Num clone, `source.clone.path` aponta um projeto específico (o repositório pode ter várias pastas .kai).
    QString directory = request.cloneDir.isEmpty() ? engine::StoreInstaller::payloadRoot(request.kaiFilePath)
                                                   : QFileInfo(request.kaiFilePath).absolutePath();
    // Pacote embutido com arquivos (scripts, assets, pasta .kai): o payload tem que continuar em disco depois que o
    // staging sai.
    QString installDir;
    if (request.cloneDir.isEmpty() && engine::StoreInstaller::payloadHasFiles(directory)) {
        const QString dataRoot =
            QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/store");
        installDir = engine::StoreInstaller::keepPayload(directory, dataRoot + QStringLiteral("/installed"),
                                                         dataRoot + QStringLiteral("/staging"), request.packageId);
        if (installDir.isEmpty()) {
            message = utils::tr(QStringLiteral("store.install.keep_failed"));
            return false;
        }
        directory = installDir;
    }
    const auto abort = [&installDir]() {
        if (!installDir.isEmpty()) QDir(installDir).removeRecursively();
        return false;
    };
    ProjectImportResult result = m_projectSelector->importFromDirectory(directory, utils::toPosixPath(directory), false);
    if (!result.success) {
        message = result.errorMessage;
        return abort();
    }
    const bool bundle = !result.folder.projectBundle.isEmpty();
    if (bundle) {
        result.folder.workingDir = QDir::cleanPath(
            QFileInfo(result.folder.workingDir).isAbsolute() ? result.folder.workingDir : directory);
    }

    // Aplica as regras com a raiz e as subpastas juntas, depois separa de novo.
    QVector<core::Folder> folders;
    folders << result.folder << result.subFolders;
    // Instalação parcial: o que o usuário desmarcou na prévia não entra.
    core::removeExcludedStoreCommands(folders, result.commands, QSet<QString>(request.excludeCommands.begin(), request.excludeCommands.end()));
    core::applyStoreInstallRules(folders, result.commands, result.folder.id, request.choices(), request.secrets);
    // Os ids do pacote são determinísticos: numa cópia/atualização eles colidem com a instalação anterior.
    QSet<QString> existingIds;
    for (const core::Folder &f : m_commandsData.folders) existingIds.insert(f.id);
    for (const core::Command &c : m_commandsData.commands) existingIds.insert(c.id);
    core::remapCollidingStoreIds(folders, result.commands, result.folder.id, existingIds);
    result.folder = folders.takeFirst();
    result.subFolders = folders;
    // Um pacote embutido não aponta para a pasta temporária de staging; um projeto por referência aponta para o clone;
    // um pacote com arquivos aponta para onde eles ficaram. Só uma pasta de projeto continua sendo projeto (com sync).
    if (request.cloneDir.isEmpty() && !bundle) {
        if (installDir.isEmpty()) {
            result.folder.workingDirMode = core::WorkingDirMode::Inherit;
            result.folder.workingDir.clear();
        } else {
            result.folder.workingDirMode = core::WorkingDirMode::Custom;
            result.folder.workingDir = installDir;
        }
        result.folder.isProject = false; // não é um projeto com kai.yml em disco para sincronizar
    }

    // Atualização: a pasta nova entra no mesmo lugar da antiga.
    QString parentId = request.parentFolderId;
    if (!request.replaceFolderId.isEmpty() && parentId.isEmpty()) {
        for (const core::Folder &f : m_commandsData.folders) {
            if (f.id == request.replaceFolderId && f.parentId.has_value()) parentId = f.parentId.value();
        }
    }
    QString newRootId;
    if (!mergeImportedProject(result, parentId, &newRootId)) {
        message = utils::tr(QStringLiteral("mainwindow.import_project.save_failed"));
        return abort();
    }
    // Pasta de projeto: o disco passa a dizer o que foi APROVADO, senão um "Sync File → Kai" traria de volta os hooks,
    // o cron e o auto_run que ficaram de fora.
    if (bundle && !writeApprovedBundle(newRootId, result.bundleFiles)) {
        message = utils::tr(QStringLiteral("store.install.keep_failed"));
        deleteFolderRecursively(newRootId);
        persistCommands();
        reloadCommandTree();
        return abort();
    }
    record.folderId = newRootId;
    record.installDir = installDir;
    record.cloneDir = request.cloneDir;
    record.contentHash = core::storeContentHash(newRootId, m_commandsData);
    if (!local.recordInstall(record)) {
        utils::Logger::warning(QStringLiteral("Store"), QStringLiteral("Não foi possível gravar a procedência da instalação."));
    }
    if (!request.replaceFolderId.isEmpty() && request.replaceFolderId != newRootId) {
        QString ignored;
        uninstallStorePackage(request.replaceFolderId, ignored);
    }
    message = utils::tr(QStringLiteral("store.install.done")).arg(result.folder.name).arg(result.commands.size());
    return true;
}

bool MainWindow::writeApprovedBundle(const QString &folderId, const QStringList &installedFiles)
{
    engine::ProjectSyncManager::PlanInputs in;
    in.direction = engine::SyncDirection::KaiToFile;
    in.folderId = folderId;
    in.data = m_commandsData;
    in.collections = m_collections;
    in.managedFiles = installedFiles;
    const engine::SyncPlan plan = engine::ProjectSyncManager::computePlan(in);
    if (plan.status == engine::SyncPlan::Status::Failed
        || !core::applyBundleWrite(plan.bundleDir, plan.bundleActions)) {
        utils::Logger::warning(QStringLiteral("Store"),
                               QStringLiteral("Não foi possível gravar o projeto aprovado: %1").arg(plan.errorDetail));
        return false;
    }
    m_projectSync->rememberBundleFiles(folderId, plan.bundleFiles);
    return true;
}

bool MainWindow::uninstallStorePackage(const QString &folderId, QString &message)
{
    const core::StoreLocalState local(m_configManager.configDirPath());
    const QVector<core::StoreInstalledRecord> records = local.loadInstalled();
    const core::StoreInstalledRecord *tracked = nullptr;
    for (const core::StoreInstalledRecord &r : records) {
        if (r.folderId == folderId) tracked = &r;
    }
    if (!tracked) {
        message = utils::tr(QStringLiteral("store.uninstall.not_tracked"));
        return false;
    }
    const QString cloneDir = tracked->cloneDir;
    const QString installDir = tracked->installDir;
    deleteFolderRecursively(folderId);
    const bool saved = m_configManager.saveCommands(m_commandsData);
    local.removeRecordForFolder(folderId);
    // Só o clone que o próprio Kai criou (sob a pasta de dados da Store) é apagado.
    if (!cloneDir.isEmpty() && QDir::cleanPath(cloneDir).contains(QStringLiteral("/store/"))) {
        QDir(cloneDir).removeRecursively();
    }
    // Idem para o payload guardado: só dentro de store/installed.
    const QString installedRoot = QDir::cleanPath(
        QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/store/installed"));
    if (!installDir.isEmpty() && QDir::cleanPath(installDir).startsWith(installedRoot + QLatin1Char('/'))) {
        QDir(installDir).removeRecursively();
    }
    reloadCommandTree();
    message = utils::tr(QStringLiteral("store.uninstall.done"));
    return saved;
}

} // namespace kai::ui
