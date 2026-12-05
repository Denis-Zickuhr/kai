#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "core/collection-csv.h"
#include "core/project-bundle-read.h"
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

QByteArray read(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

struct Project {
    QTemporaryDir repo;
    core::CommandsData data;
    QVector<core::Collection> collections;
    QString rootId;
    QStringList managed;

    Project()
    {
        write(repo.path(), QStringLiteral("p.kai/kai.yml"), "project_name: \"P\"\n");
        write(repo.path(), QStringLiteral("p.kai/commands/use.yml"),
              "name: \"Use\"\ntype: \"command\"\ncommand: \"echo {{server}}\"\n"
              "params:\n  - name: \"server\"\n    type: \"select\"\n    collection: \"Servers\"\n");
        write(repo.path(), QStringLiteral("p.kai/collections/Servers.csv"), "name,url\n\"a, b\",http://x\n");
        write(repo.path(), QStringLiteral("p.kai/notes/Docs/Steps.md"), "# Steps\n");
        const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(repo.path());
        rootId = r.folder.id;
        data.folders = r.subFolders;
        data.folders.prepend(r.folder);
        data.commands = r.commands;
        data.notes = r.notes;
        collections = r.collections;
        managed = r.bundleFiles;
    }

    engine::SyncPlan plan(engine::SyncDirection direction) const
    {
        engine::ProjectSyncManager::PlanInputs in;
        in.direction = direction;
        in.folderId = rootId;
        in.data = data;
        in.collections = collections;
        in.managedFiles = managed;
        return engine::ProjectSyncManager::computePlan(in);
    }
};

QStringList actions(const engine::SyncPlan &plan)
{
    QStringList out;
    for (const core::BundleWriteAction &a : plan.bundleActions) out << a.file;
    out.sort();
    return out;
}

} // namespace

class TestCollectionsProjectFlag : public QObject {
    Q_OBJECT

private slots:
    void csvRoundTripsQuotedCells()
    {
        const QVector<QStringList> rows{{QStringLiteral("a, b"), QStringLiteral("say \"hi\""), QStringLiteral("two\nlines")}};
        QCOMPARE(core::parseDelimited(core::writeDelimited(rows), QLatin1Char(',')), rows);
    }

    void importsCsvCollectionsAndNoteFiles()
    {
        Project p;
        QCOMPARE(p.collections.size(), 1);
        const core::Collection &c = p.collections.first();
        QCOMPARE(c.name, QStringLiteral("Servers"));
        QVERIFY(!c.local); // veio do projeto
        QCOMPARE(c.schema.at(0).type, core::CollectionFieldType::Key);
        QCOMPARE(c.schema.at(1).type, core::CollectionFieldType::Value);
        QCOMPARE(c.entries.at(0).values.value(QStringLiteral("name")), QStringLiteral("a, b"));
        QCOMPARE(p.data.commands.at(0).params.at(0).collectionId, c.id);
        QCOMPARE(p.data.notes.size(), 1);
        QCOMPARE(p.data.notes.first().name, QStringLiteral("Steps"));
        QCOMPARE(p.data.notes.first().content, QStringLiteral("# Steps\n"));
        QCOMPARE(core::Collection().local, true);
    }

    void writingUnchangedTouchesNothing()
    {
        Project p;
        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QVERIFY2(plan.status != engine::SyncPlan::Status::Failed, qPrintable(plan.errorDetail));
        QCOMPARE(actions(plan), QStringList{});
    }

    void onlyProjectCollectionsAreWrittenAndSecretsStayEmpty()
    {
        Project p;
        core::Collection personal;
        personal.id = QStringLiteral("col_personal");
        personal.folderId = p.rootId;
        personal.name = QStringLiteral("Personal");
        personal.schema = core::Collection::defaultSchema();
        core::Collection shared = personal;
        shared.id = QStringLiteral("col_shared");
        shared.name = QStringLiteral("Shared");
        shared.local = false;
        shared.schema = {{QStringLiteral("user"), QStringLiteral("User"), core::CollectionFieldType::Key},
                         {QStringLiteral("token"), QStringLiteral("Token"), core::CollectionFieldType::Text}};
        shared.schema[1].secret = true;
        core::CollectionEntry entry;
        entry.id = QStringLiteral("e1");
        entry.values = {{QStringLiteral("user"), QStringLiteral("ana")}, {QStringLiteral("token"), QStringLiteral("s3cret")}};
        shared.entries = {entry};
        p.collections << personal << shared;
        p.data.notes[0].content = QStringLiteral("# Steps v2\n");

        const engine::SyncPlan plan = p.plan(engine::SyncDirection::KaiToFile);
        QCOMPARE(actions(plan), (QStringList{QStringLiteral("collections/shared.yml"), QStringLiteral("notes/Docs/Steps.md")}));
        QVERIFY(core::applyBundleWrite(plan.bundleDir, plan.bundleActions));
        const QByteArray written = read(p.repo.filePath(QStringLiteral("p.kai/collections/shared.yml")));
        QVERIFY(written.contains("ana"));
        QVERIFY(!written.contains("s3cret"));

        // De volta: o valor secreto local e o id continuam; a coleção pessoal não é tocada.
        const engine::SyncPlan back = p.plan(engine::SyncDirection::FileToKai);
        core::CommandsData after = p.data;
        QVector<core::Collection> merged = p.collections;
        QVERIFY(engine::ProjectSyncManager::mergeFileIntoData(back, after, p.collections));
        engine::ProjectSyncManager::mergeFileCollections(back, p.data, after, merged);
        QCOMPARE(merged.size(), 3);
        for (const core::Collection &c : std::as_const(merged)) {
            if (c.name != QLatin1String("Shared")) continue;
            QCOMPARE(c.id, QStringLiteral("col_shared"));
            QCOMPARE(c.entries.at(0).values.value(QStringLiteral("token")), QStringLiteral("s3cret"));
        }
    }

    // Num kai.yml solto a regra da 1.0 continua: o sync nunca grava coleções.
    void aSingleFileNeverWritesCollections()
    {
        QTemporaryDir repo;
        write(repo.path(), QStringLiteral("kai.yml"), "project_name: \"S\"\n");
        const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(repo.path());
        engine::ProjectSyncManager::PlanInputs in;
        in.folderId = r.folder.id;
        in.data.folders = {r.folder};
        core::Collection shared;
        shared.id = QStringLiteral("c1");
        shared.folderId = r.folder.id;
        shared.name = QStringLiteral("Shared");
        shared.local = false;
        in.collections = {shared};
        in.direction = engine::SyncDirection::KaiToFile;
        const engine::SyncPlan plan = engine::ProjectSyncManager::computePlan(in);
        QVERIFY(!plan.jsonToWrite.contains(QStringLiteral("Shared")));
    }
};

QTEST_MAIN(TestCollectionsProjectFlag)
#include "test_collections_project_flag.moc"
