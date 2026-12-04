#include <QtTest>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSignalSpy>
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

// Um bundle importado, como o Kai o teria: dados em memória e o que a importação lembrou.
struct Project {
    QTemporaryDir repo;
    core::CommandsData data;
    QString rootId;
    QStringList managed;

    Project()
    {
        writeBundle(repo.path());
        const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(repo.path());
        rootId = r.folder.id;
        data.folders = r.subFolders;
        data.folders.prepend(r.folder);
        data.commands = r.commands;
        managed = r.bundleFiles;
    }

    core::Command &command(const QString &name)
    {
        for (core::Command &c : data.commands) {
            if (c.name == name) return c;
        }
        qFatal("comando ausente");
    }

    engine::SyncPlan plan(engine::SyncDirection direction) const
    {
        engine::ProjectSyncManager::PlanInputs in;
        in.direction = direction;
        in.folderId = rootId;
        in.data = data;
        in.managedFiles = managed;
        return engine::ProjectSyncManager::computePlan(in);
    }

    // Aplica pela interface assíncrona real.
    bool apply(const engine::SyncPlan &plan)
    {
        engine::ProjectSyncManager manager(repo.filePath(QStringLiteral("state.json")));
        QSignalSpy done(&manager, &engine::ProjectSyncManager::kaiToFileFinished);
        manager.applyKaiToFile(plan);
        if (!done.wait(5000)) return false;
        managed = plan.bundleFiles;
        return done.first().at(1).toBool();
    }
};

QStringList actionsOf(const engine::SyncPlan &plan)
{
    QStringList out;
    for (const core::BundleWriteAction &a : plan.bundleActions) {
        const QString mark = a.kind == core::BundleWriteAction::Kind::Create ? QStringLiteral("+")
            : a.kind == core::BundleWriteAction::Kind::Update ? QStringLiteral("~") : QStringLiteral("-");
        out << mark + QLatin1Char(' ') + a.file;
    }
    out.sort();
    return out;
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

    // Kai -> pasta de projeto sem mudar nada não toca em arquivo nenhum (comentários e formatação ficam).
    void roundTripWritesNothing()
    {
        Project p;
        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QVERIFY2(plan.status != engine::SyncPlan::Status::Failed, qPrintable(plan.errorDetail));
        QCOMPARE(actionsOf(plan), QStringList{});
    }

    void oneEditChangesOneFileAndKeepsMultiCommandFiles()
    {
        Project p;
        p.command(QStringLiteral("Get")).command = QStringLiteral("echo changed");
        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QCOMPARE(actionsOf(plan), QStringList{QStringLiteral("~ commands/API/users.yml")});
        QVERIFY(p.apply(plan));
        const core::BundleReadResult read = core::readBundle(*core::locateProject(p.repo.path()));
        QVERIFY2(read.ok, qPrintable(read.errorText()));
        QCOMPARE(read.commandFiles.count(QStringLiteral("commands/API/users.yml")), 2); // continua um arquivo só
        QVERIFY(!QFile::exists(p.repo.filePath(QStringLiteral("kai.yml"))));            // nada solto ao lado
        // E o outro sentido reconhece que os dois lados estão iguais.
        QCOMPARE(p.plan(engine::SyncDirection::KaiToFile).bundleActions.size(), 0);
    }

    void newCommandsGetTheirOwnFileWithoutCaseCollisions()
    {
        Project p;
        const QString dev = p.command(QStringLiteral("Start")).folderId;
        for (const QString &name : {QStringLiteral("Build"), QStringLiteral("build")}) {
            core::Command added = p.command(QStringLiteral("Start"));
            added.id = QStringLiteral("new_") + name + QString::number(p.data.commands.size());
            added.name = name;
            added.cliPath.clear();
            added.folderId = dev;
            p.data.commands << added;
        }
        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QCOMPARE(actionsOf(plan), (QStringList{QStringLiteral("+ commands/Dev/build-2.yml"),
                                              QStringLiteral("+ commands/Dev/build.yml")}));
    }

    void deletesOnlyFilesItReadBefore()
    {
        Project p;
        write(p.repo.path(), QStringLiteral("api.kai/assets/logo.txt"), "x");
        write(p.repo.path(), QStringLiteral("api.kai/README.md"), "readme");
        p.data.commands.removeIf([](const core::Command &c) { return c.name == QStringLiteral("Start"); });
        // Um arquivo que apareceu depois da importação não é apagado, mesmo sem item no Kai.
        write(p.repo.path(), QStringLiteral("api.kai/commands/Dev/later.yml"),
              "name: \"Later\"\ntype: \"command\"\ncommand: \"x\"\n");
        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QVERIFY(actionsOf(plan).contains(QStringLiteral("- commands/Dev/start.yml")));
        QVERIFY(!actionsOf(plan).contains(QStringLiteral("- commands/Dev/later.yml")));
        QCOMPARE(plan.status, engine::SyncPlan::Status::NeedsConfirmation); // apagar sempre pergunta
        QVERIFY(p.apply(plan));
        QVERIFY(!QFile::exists(p.repo.filePath(QStringLiteral("api.kai/commands/Dev/start.yml"))));
        QVERIFY(QFile::exists(p.repo.filePath(QStringLiteral("api.kai/commands/Dev/later.yml"))));
        QVERIFY(QFile::exists(p.repo.filePath(QStringLiteral("api.kai/commands/Dev/report.py"))));
        QVERIFY(QFile::exists(p.repo.filePath(QStringLiteral("api.kai/assets/logo.txt"))));
        QVERIFY(QFile::exists(p.repo.filePath(QStringLiteral("api.kai/README.md"))));
    }

    void aBrokenFileBlocksTheSyncAndDriftSeesChanges()
    {
        Project p;
        QVERIFY(p.apply(p.plan(engine::SyncDirection::KaiToFile))); // registra o sync
        const engine::SyncPlan first = p.plan(engine::SyncDirection::KaiToFile);
        engine::ProjectSyncManager::DriftInputs drift;
        drift.folderId = p.rootId;
        drift.data = p.data;
        drift.lastFileHash = first.fileHash;
        drift.lastKaiHash = first.kaiHash;
        QCOMPARE(*engine::ProjectSyncManager::computeDrift(drift), core::SyncDrift::InSync);
        write(p.repo.path(), QStringLiteral("api.kai/commands/Dev/start.yml"),
              "name: \"Start\"\ntype: \"command\"\ncommand: \"echo edited outside\"\n");
        QCOMPARE(*engine::ProjectSyncManager::computeDrift(drift), core::SyncDrift::FileChanged);
        write(p.repo.path(), QStringLiteral("api.kai/commands/Dev/start.yml"), "- not\n- a command\n");
        for (const auto direction : {engine::SyncDirection::KaiToFile, engine::SyncDirection::FileToKai}) {
            QCOMPARE(p.plan(direction).status, engine::SyncPlan::Status::Failed);
        }
    }

    void aFailedWriteReportsTheFile()
    {
        QTemporaryDir dir;
        write(dir.path(), QStringLiteral("commands"), "a file where a directory is needed");
        QString failed;
        QVERIFY(!core::applyBundleWrite(dir.path(),
            {{core::BundleWriteAction::Kind::Create, QStringLiteral("commands/x.yml"), QStringLiteral("a")}}, &failed));
        QCOMPARE(failed, QStringLiteral("commands/x.yml"));
        QVERIFY(!core::applyBundleWrite(dir.path(),
            {{core::BundleWriteAction::Kind::Create, QStringLiteral("../out.yml"), QStringLiteral("a")}}, &failed));
        QVERIFY(!QFile::exists(QFileInfo(dir.path()).absolutePath() + QStringLiteral("/out.yml")));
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
