// MainWindow: pastas de projeto (.kai) — exportar, converter, juntar, trazer arquivos, .kai.zip e arrastar-soltar.
#include "ui/main-window.h"

#include <QCheckBox>
#include <QDirIterator>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QMimeData>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <memory>

#include "core/asset-ref.h"
#include "core/bundle-export.h"
#include "core/note-files.h"
#include "core/project-bundle-read.h"
#include "core/project-location.h"
#include "core/working-dir.h"
#include "core/yaml-bridge.h"
#include "engine/project-sync-manager.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/file-dialogs.h"
#include "ui/shared/loading-overlay.h"
#include "utils/translation-manager.h"
#include "utils/zip-archive.h"

namespace kai::ui {

namespace {

QString title()
{
    return utils::tr(QStringLiteral("bundle.title"));
}

QString safeName(const QString &name)
{
    core::Note probe;
    probe.name = name.trimmed();
    probe.type = QStringLiteral("text");
    QString file = core::noteFileName(probe);
    file.chop(4);
    return file;
}

qint64 directorySize(const QString &directory)
{
    qint64 total = 0;
    QDirIterator it(directory, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}

QJsonObject readYaml(const QString &path, bool *ok)
{
    *ok = false;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    const QString json = core::yamlTextToJsonText(QString::fromUtf8(file.readAll()), ok, nullptr);
    return QJsonDocument::fromJson(json.toUtf8()).object();
}

} // namespace

void MainWindow::runBundleWork(const std::function<void()> &work, const std::function<void()> &done)
{
    auto loading = std::make_shared<LoadingScope>(m_loadingOverlay,
                                                  utils::tr(QStringLiteral("mainwindow.import_project.loading")));
    QThread *worker = QThread::create(work);
    connect(worker, &QThread::finished, this, [loading, done]() mutable {
        loading.reset();
        done();
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void MainWindow::exportProjectFolder(bool command, const QString &targetId, const QVector<core::Collection> &include,
                                     bool zip, bool bringFiles)
{
    core::CommandsData data = m_commandsData;
    data.notes = m_notes;
    QString folderId = targetId;
    if (command) {
        // Um comando sozinho vira um projeto com o nome dele.
        for (const core::Command &c : std::as_const(m_commandsData.commands)) {
            if (c.id != targetId) continue;
            core::Folder wrapper;
            wrapper.id = QStringLiteral("export_wrapper");
            wrapper.name = c.name;
            core::Command only = c;
            only.folderId = wrapper.id;
            data.folders = {wrapper};
            data.commands = {only};
            data.notes.clear();
            folderId = wrapper.id;
        }
    }
    QString name;
    for (const core::Folder &f : std::as_const(data.folders)) {
        if (f.id == folderId) name = safeName(f.name);
    }
    if (name.isEmpty()) return;

    QString destination;
    if (zip) {
        destination = pickSaveFile(this, title(), name + QStringLiteral(".kai.zip"),
                                   QStringLiteral("Kai (*.kai.zip)"));
    } else {
        const QString parent = pickDirectory(this, utils::tr(QStringLiteral("bundle.pick_parent")));
        if (!parent.isEmpty()) destination = parent + QLatin1Char('/') + name + QStringLiteral(".kai");
    }
    if (destination.isEmpty()) return;
    if (!zip && QFileInfo::exists(destination)) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.exists")).arg(destination));
        return;
    }

    const QString baseDir = core::effectiveFolderWorkingDir(folderId, data.folders);
    QJsonObject root = engine::ProjectSyncManager::projectDocument(folderId, data, m_collections, include);
    auto bring = std::make_shared<core::BundleBringPlan>();
    if (bringFiles) {
        root = core::rewriteExternalFiles(root, baseDir, *bring);
    }
    struct Outcome {
        bool ok = false;
        QString detail;
        bool large = false;
    };
    auto outcome = std::make_shared<Outcome>();
    runBundleWork(
        [=]() {
            QTemporaryDir temporary;
            const QString bundle =
                zip ? temporary.filePath(name + QStringLiteral(".kai")) : destination;
            QString error;
            // Autocontido: quem recebe roda a partir da própria pasta.
            if (!core::createBundle(bundle, root, QStringLiteral("."), true, &error)
                || !core::copyBundleAssets(*bring, bundle, &error)) {
                outcome->detail = error;
                return;
            }
            outcome->large = directorySize(bundle) > 50LL * 1024 * 1024;
            if (zip) {
                const utils::ZipResult r = utils::zipDirectory(bundle, destination);
                if (!r.ok) {
                    outcome->detail = r.detail;
                    return;
                }
            }
            outcome->ok = true;
        },
        [this, destination, bring, outcome]() {
            if (!outcome->ok) {
                QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.failed")).arg(outcome->detail));
                return;
            }
            QString message = utils::tr(QStringLiteral("bundle.done")).arg(QDir::toNativeSeparators(destination));
            if (!bring->missing.isEmpty()) {
                message += QStringLiteral("\n\n")
                    + utils::tr(QStringLiteral("bundle.missing_files")).arg(bring->missing.join(QLatin1Char('\n')));
            }
            if (outcome->large) message += QStringLiteral("\n\n") + utils::tr(QStringLiteral("bundle.large"));
            QMessageBox::information(this, title(), message);
        });
}

void MainWindow::handleProjectBundleRequest(const QString &folderId, const QString &action)
{
    if (action == QLatin1String("convert")) convertProjectToBundle(folderId);
    else if (action == QLatin1String("join")) joinBundleIntoFile(folderId);
    else if (action == QLatin1String("bring")) bringProjectFiles(folderId);
}

void MainWindow::convertProjectToBundle(const QString &folderId)
{
    const QString rootDir = core::effectiveFolderWorkingDir(folderId, m_commandsData.folders);
    const QString manifest = rootDir + QStringLiteral("/kai.yml");
    if (!QFileInfo(manifest).isFile()) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.convert.no_file")).arg(rootDir));
        return;
    }
    bool accepted = false;
    QString name = QInputDialog::getText(this, title(), utils::tr(QStringLiteral("bundle.name")), QLineEdit::Normal,
                                         QDir(rootDir).dirName() + QStringLiteral(".kai"), &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    if (!core::isBundleDirName(name)) name += QStringLiteral(".kai");
    if (name.contains(QLatin1Char('/')) || name.contains(QLatin1Char('\\'))) return;
    const QString bundleDir = rootDir + QLatin1Char('/') + name;

    QMessageBox box(QMessageBox::Question, title(),
                    utils::tr(QStringLiteral("bundle.convert.question")).arg(name),
                    QMessageBox::Yes | QMessageBox::Cancel, this);
    auto *scripts = new QCheckBox(utils::tr(QStringLiteral("bundle.convert.scripts")), &box);
    scripts->setProperty("kaiRole", QStringLiteral("switch"));
    scripts->setChecked(true);
    box.setCheckBox(scripts);
    auto *keep = box.addButton(utils::tr(QStringLiteral("bundle.convert.keep_old")), QMessageBox::AcceptRole);
    box.exec();
    if (box.clickedButton() != keep && box.standardButton(box.clickedButton()) != QMessageBox::Yes) return;
    const bool keepOld = box.clickedButton() == keep;

    bool ok = false;
    const QJsonObject root = readYaml(manifest, &ok);
    QString error = manifest;
    if (!ok || !core::createBundle(bundleDir, root, QStringLiteral(".."), scripts->isChecked(), &error)) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.failed")).arg(error));
        return;
    }
    if (!keepOld) {
        const QString backup = manifest + QStringLiteral(".bak");
        QFile::remove(backup);
        QFile::rename(manifest, backup);
    }
    for (core::Folder &f : m_commandsData.folders) {
        if (f.id == folderId) f.projectBundle = name;
    }
    persistCommands();
    QStringList files = core::readBundle(*core::locateProject(bundleDir)).files;
    files.removeAll(QStringLiteral("kai.yml"));
    core::CommandsData data = m_commandsData;
    data.notes = m_notes;
    m_projectSync->rebaseSync(folderId, data, m_collections, bundleDir + QStringLiteral("/kai.yml"), files);
    reloadCommandTree();
    m_projectSync->requestDriftCheck(data, m_collections);
    QMessageBox::information(this, title(), utils::tr(QStringLiteral("bundle.done")).arg(name));
}

void MainWindow::joinBundleIntoFile(const QString &folderId)
{
    const QString rootDir = core::effectiveFolderWorkingDir(folderId, m_commandsData.folders);
    QString bundleName;
    for (const core::Folder &f : std::as_const(m_commandsData.folders)) {
        if (f.id == folderId) bundleName = f.projectBundle;
    }
    const QString manifest = rootDir + QStringLiteral("/kai.yml");
    if (bundleName.isEmpty() || bundleName == QLatin1String(".") || QFileInfo::exists(manifest)) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.join.exists")));
        return;
    }
    if (!confirmYesNo(this, title(), utils::tr(QStringLiteral("bundle.join.question")).arg(bundleName), false)) return;

    core::CommandsData data = m_commandsData;
    data.notes = m_notes;
    const QJsonObject root = engine::ProjectSyncManager::projectDocument(folderId, data, m_collections, {});
    QSaveFile file(manifest);
    if (!file.open(QIODevice::WriteOnly)) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.failed")).arg(manifest));
        return;
    }
    file.write(core::jsonTextToYamlText(QString::fromUtf8(QJsonDocument(root).toJson())).toUtf8());
    // A pasta fica, com outro nome: nada é apagado, e ela deixa de valer como projeto.
    if (!file.commit()
        || !QDir(rootDir).rename(bundleName, bundleName + QStringLiteral(".bak"))) {
        QFile::remove(manifest);
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.failed")).arg(bundleName));
        return;
    }
    for (core::Folder &f : m_commandsData.folders) {
        if (f.id == folderId) f.projectBundle.clear();
    }
    persistCommands();
    data = m_commandsData;
    data.notes = m_notes;
    m_projectSync->rebaseSync(folderId, data, m_collections, manifest, {});
    reloadCommandTree();
    m_projectSync->requestDriftCheck(data, m_collections);
}

void MainWindow::bringProjectFiles(const QString &folderId)
{
    const QString bundle = core::bundleDirForFolder(folderId, m_commandsData.folders);
    if (bundle.isEmpty()) return;
    const QString baseDir = core::effectiveFolderWorkingDir(folderId, m_commandsData.folders);
    QSet<QString> subtree{folderId};
    for (int added = 1; added > 0;) {
        added = 0;
        for (const core::Folder &f : std::as_const(m_commandsData.folders)) {
            if (f.parentId && subtree.contains(*f.parentId) && !subtree.contains(f.id)) {
                subtree.insert(f.id);
                ++added;
            }
        }
    }
    // As referências são reescritas no modelo; o Sync Kai → Arquivo as grava.
    core::BundleBringPlan plan;
    QJsonArray folders, commands;
    for (const core::Folder &f : std::as_const(m_commandsData.folders)) {
        if (subtree.contains(f.id)) folders.append(f.toJson());
    }
    for (const core::Command &c : std::as_const(m_commandsData.commands)) {
        if (subtree.contains(c.folderId)) commands.append(c.toJson());
    }
    const QJsonObject rewritten = core::rewriteExternalFiles(
        QJsonObject{{QStringLiteral("folders"), folders}, {QStringLiteral("commands"), commands}}, baseDir, plan);
    if (plan.copies.isEmpty()) {
        QMessageBox::information(this, title(), utils::tr(QStringLiteral("bundle.bring.nothing")));
        return;
    }
    QStringList list;
    for (const core::BundleFileCopy &copy : std::as_const(plan.copies)) list << copy.source;
    if (!confirmYesNo(this, title(), utils::tr(QStringLiteral("bundle.bring.question")).arg(list.join(QLatin1Char('\n'))),
                      false)) {
        return;
    }
    QString failed;
    if (!core::copyBundleAssets(plan, bundle, &failed)) {
        QMessageBox::warning(this, title(), utils::tr(QStringLiteral("bundle.failed")).arg(failed));
        return;
    }
    for (const QJsonValue &v : rewritten.value(QStringLiteral("folders")).toArray()) {
        const core::Folder changed = core::Folder::fromJson(v.toObject());
        for (core::Folder &f : m_commandsData.folders) {
            if (f.id == changed.id) f = changed;
        }
    }
    for (const QJsonValue &v : rewritten.value(QStringLiteral("commands")).toArray()) {
        const core::Command changed = core::Command::fromJson(v.toObject());
        for (core::Command &c : m_commandsData.commands) {
            if (c.id == changed.id) c = changed;
        }
    }
    persistCommands();
    reloadCommandTree();
    QMessageBox::information(this, title(), utils::tr(QStringLiteral("bundle.bring.done")));
}

void MainWindow::openProjectZip(const QString &zipPath)
{
    const QString target = pickDirectory(this, utils::tr(QStringLiteral("bundle.pick_extract")));
    if (target.isEmpty()) return;
    auto result = std::make_shared<utils::ZipResult>();
    runBundleWork([zipPath, target, result]() { *result = utils::unzipProject(zipPath, target); },
                  [this, result]() {
                      if (!result->ok) {
                          // Chaves: bundle.zip.error.read|write|not_a_project|unsafe_entry|too_large|too_many|exists
                          QString message = utils::tr(QStringLiteral("bundle.zip.error.") + result->error);
                          if (message.contains(QStringLiteral("%1"))) message = message.arg(result->detail);
                          QMessageBox::warning(this, title(), message);
                          return;
                      }
                      importProjectFromDirectory(result->projectDir);
                  });
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event)
{
    // Só uma pasta de projeto (ou um diretório que a contém) e um .kai.zip.
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile()) return;
    const QString path = urls.first().toLocalFile();
    const bool project = QFileInfo(path).isDir() && !core::locateProjects(path).isEmpty();
    if (project || path.endsWith(QStringLiteral(".kai.zip"), Qt::CaseInsensitive)) {
        event->acceptProposedAction();
    }
}

void MainWindow::dropEvent(QDropEvent *event)
{
    const QList<QUrl> urls = event->mimeData()->urls();
    if (urls.size() != 1 || !urls.first().isLocalFile()) return;
    const QString path = urls.first().toLocalFile();
    event->acceptProposedAction();
    // Depois que o arraste terminar: um diálogo modal dentro do dropEvent prende a origem.
    QTimer::singleShot(0, this, [this, path]() {
        if (QFileInfo(path).isDir()) importProjectFromDirectory(path);
        else openProjectZip(path);
    });
}

} // namespace kai::ui
