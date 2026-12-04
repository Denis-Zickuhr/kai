#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>

#include "cli/cli-local-executor.h"
#include "core/kai-file-validator.h"
#include "core/project-bundle-read.h"
#include "core/project-location.h"
#include "core/project-tree-scan.h"
#include "core/yaml-bridge.h"
#include "engine/project-sync-manager.h"
#include "ui/features/collections/project-selector.h"

using namespace kai;

namespace {

void write(const QString &root, const QString &relative, const QByteArray &text)
{
    const QString path = QDir(root).filePath(relative);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
}

const char *const kStart = "name: \"Start\"\ntype: \"command\"\ncommand: \"echo start\"\ncli_path: \"start\"\n";
const char *const kUsers = "commands:\n  - name: \"List\"\n    type: \"command\"\n    command: \"echo list\"\n"
                           "  - name: \"Get\"\n    type: \"command\"\n    command: \"echo get\"\n";

void writeBundle(const QString &repo, const QString &name = QStringLiteral("api.kai"))
{
    write(repo, name + QStringLiteral("/kai.yml"),
          "format: 2\nproject_name: \"Api\"\ncli_path: \"api\"\ncommands:\n  - name: \"Root\"\n    type: \"command\"\n    command: \"echo root\"\n");
    write(repo, name + QStringLiteral("/commands/API/users.yml"), kUsers);
    write(repo, name + QStringLiteral("/commands/Dev/_folder.yml"),
          "icon: \"hammer\"\ncli_path: \"dev\"\nenv_vars:\n  PORT: \"3000\"\n");
    write(repo, name + QStringLiteral("/commands/Dev/start.yml"), kStart);
    write(repo, name + QStringLiteral("/commands/Dev/report.py"), "print(1)\n");
}

} // namespace

class TestProjectBundle : public QObject {
    Q_OBJECT

private slots:
    void locatesLooseBundleHiddenAndSeveral()
    {
        QTemporaryDir repo;
        QVERIFY(!core::locateProject(repo.path()));
        write(repo.path(), QStringLiteral("kai.yml"), "project_name: \"loose\"\n");
        QCOMPARE(core::locateProject(repo.path())->storage, core::ProjectStorage::SingleFile);

        writeBundle(repo.path());
        QStringList warnings;
        const auto bundle = core::locateProject(repo.path(), &warnings);
        QVERIFY(bundle->isBundle()); // a pasta de projeto vence o arquivo solto
        QCOMPARE(warnings.size(), 1);
        QCOMPARE(bundle->rootDir, QDir::cleanPath(repo.path()));
        QCOMPARE(core::fallbackProjectName(*bundle), QStringLiteral("api"));
        // Apontar para a própria pasta de projeto dá o mesmo projeto.
        QCOMPARE(core::locateProject(repo.filePath(QStringLiteral("api.kai")))->bundleDir, bundle->bundleDir);

        write(repo.path(), QStringLiteral(".kai/kai.yml"), "root: \".\"\n");
        const auto both = core::locateProjects(repo.path());
        QCOMPARE(both.size(), 2);
        QCOMPARE(both.at(0).rootDir, both.at(0).bundleDir); // ".kai" com root "."
        // Uma pasta *.kai sem manifesto não é projeto.
        QTemporaryDir empty;
        QVERIFY(QDir(empty.path()).mkpath(QStringLiteral("x.kai/commands")));
        QVERIFY(!core::locateProject(empty.path()));
    }

    // Propriedade-chave: o bundle lido é o mesmo documento do kai.yml equivalente.
    void readsTheSameDocumentAsTheSingleFile()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        const core::BundleReadResult read = core::readBundle(*core::locateProject(repo.path()));
        QVERIFY2(read.ok, qPrintable(read.errorText()));
        const char *single =
            "project_name: \"Api\"\ncli_path: \"api\"\n"
            "commands:\n"
            "  - name: \"Root\"\n    type: \"command\"\n    command: \"echo root\"\n"
            "  - name: \"List\"\n    type: \"command\"\n    command: \"echo list\"\n    folder: \"API\"\n"
            "  - name: \"Get\"\n    type: \"command\"\n    command: \"echo get\"\n    folder: \"API\"\n"
            "  - name: \"Start\"\n    type: \"command\"\n    command: \"echo start\"\n    cli_path: \"start\"\n"
            "    folder: \"Dev\"\n"
            "folders:\n  - path: \"Dev\"\n    icon: \"hammer\"\n    cli_path: \"dev\"\n    env_vars:\n      PORT: \"3000\"\n";
        bool ok = false;
        const QString json = core::yamlTextToJsonText(QString::fromUtf8(single), &ok);
        QVERIFY(ok);
        QCOMPARE(engine::ProjectSyncManager::canonicalHash(QString::fromUtf8(QJsonDocument(read.root).toJson())),
                 engine::ProjectSyncManager::canonicalHash(json));
        QCOMPARE(read.commandFiles.size(), 4);
        QCOMPARE(read.commandFiles.at(3), QStringLiteral("commands/Dev/start.yml"));
    }

    void rejectsWhatCannotBeImportedWhole()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        write(repo.path(), QStringLiteral("api.kai/commands/Dev/again.yml"), kStart);
        write(repo.path(), QStringLiteral("api.kai/commands/Dev/folder-key.yml"),
              "name: \"X\"\nfolder: \"Other\"\ncommand: \"x\"\n");
        const core::BundleReadResult read = core::readBundle(*core::locateProject(repo.path()));
        QVERIFY(!read.ok);
        QVERIFY(read.errorText().contains(QStringLiteral("commands/Dev/start.yml")));
        QVERIFY(read.errorText().contains(QStringLiteral("commands/Dev/again.yml")));
        QVERIFY(read.errorText().contains(QStringLiteral("commands/Dev/folder-key.yml")));
        const ui::ProjectImportResult imported = ui::ProjectSelector().importFromDirectory(repo.path());
        QVERIFY(!imported.success);
    }

    void importsTheBundleWithItsRootAndFolderMetadata()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        const QString root = QDir::cleanPath(repo.path());
        for (const QString &chosen : {root, root + QStringLiteral("/api.kai")}) {
            const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(chosen);
            QVERIFY2(r.success, qPrintable(r.errorMessage));
            QCOMPARE(r.folder.name, QStringLiteral("Api"));
            QCOMPARE(r.folder.workingDir, root);
            QCOMPARE(r.folder.projectBundle, QStringLiteral("api.kai"));
            QCOMPARE(r.commands.size(), 4);
            QCOMPARE(r.subFolders.size(), 2);
            const core::Folder dev = r.subFolders.at(1);
            QCOMPARE(dev.name, QStringLiteral("Dev"));
            QCOMPARE(dev.cliPath, QStringLiteral("dev"));
            QCOMPARE(dev.envVars.value(QStringLiteral("PORT")), QStringLiteral("3000"));
            QCOMPARE(core::Folder::fromJson(r.folder.toJson()).projectBundle, QStringLiteral("api.kai"));
        }
    }

    void validatorNamesTheFileAndLine()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        write(repo.path(), QStringLiteral("api.kai/commands/Dev/bad.yml"),
              "# comentário\nname: \"Bad\"\ntype: \"nope\"\ncommand: \"x\"\n");
        const core::ValidationResult result = core::validateProjectBundle(*core::locateProject(repo.path()));
        QVERIFY(result.hasErrors());
        QStringList errors;
        for (const core::ValidationIssue &issue : result.issues) {
            if (issue.severity == core::ValidationSeverity::Error) errors << issue.path;
        }
        QCOMPARE(errors, QStringList{QStringLiteral("commands/Dev/bad.yml:2")}); // arquivo e linha do "name"
    }

    void recursiveScanAndLocalCliSeeBundles()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        writeBundle(repo.path(), QStringLiteral("ops.kai"));
        write(repo.path(), QStringLiteral("sub/kai.yml"), "project_name: \"sub\"\n");
        const QString root = QDir::cleanPath(repo.path());
        QCOMPARE(core::findProjectDirectories(root),
                 (QStringList{root + QStringLiteral("/api.kai"), root + QStringLiteral("/ops.kai"),
                              root + QStringLiteral("/sub")}));

        // Dois projetos com o mesmo cli_path/nome não podem ser endereçados juntos.
        QVector<core::Folder> folders;
        QVector<core::Command> commands;
        QVERIFY(!cli::loadLocalCliTree(root, folders, commands));
        write(repo.path(), QStringLiteral("ops.kai/kai.yml"), "project_name: \"Ops\"\ncli_path: \"ops\"\n");
        folders.clear();
        commands.clear();
        QVERIFY(cli::loadLocalCliTree(root, folders, commands));
        QCOMPARE(commands.size(), 7);
    }

    void syncRefusesABundleInsteadOfWritingALooseFile()
    {
        QTemporaryDir repo;
        writeBundle(repo.path());
        const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(repo.path());
        engine::ProjectSyncManager::PlanInputs in;
        in.folderId = r.folder.id;
        in.data.folders = r.subFolders;
        in.data.folders.prepend(r.folder);
        in.data.commands = r.commands;
        in.direction = engine::SyncDirection::KaiToFile;
        QCOMPARE(engine::ProjectSyncManager::computePlan(in).status, engine::SyncPlan::Status::Failed);
        QVERIFY(!QFile::exists(repo.filePath(QStringLiteral("kai.yml"))));
    }

    void theSampleBundleIsValid()
    {
        const auto location = core::locateProject(QStringLiteral("sample/bundle"));
        QVERIFY(location && location->isBundle());
        const core::ValidationResult result = core::validateProjectBundle(*location);
        QVERIFY2(!result.hasErrors(), qPrintable(result.issues.value(0).path + result.issues.value(0).message));
    }
};

QTEST_MAIN(TestProjectBundle)
#include "test_project_bundle.moc"
