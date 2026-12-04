#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "core/asset-ref.h"
#include "core/kai-file-validator.h"
#include "core/project-bundle-read.h"
#include "core/project-bundle-write.h"
#include "ui/features/collections/project-selector.h"

using namespace kai;
using Status = core::AssetResolution::Status;

namespace {
void write(const QString &root, const QString &relative, const QByteArray &text)
{
    const QString path = QDir(root).filePath(relative);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
}
} // namespace

class TestAssetRef : public QObject {
    Q_OBJECT

private slots:
    void resolvesOnlyInsideAssets()
    {
        QTemporaryDir dir;
        const QString bundle = dir.filePath(QStringLiteral("x.kai"));
        write(bundle, QStringLiteral("assets/icons/db.svg"), "<svg/>");
        write(bundle, QStringLiteral("kai.yml"), "project_name: \"x\"\n");
        write(dir.path(), QStringLiteral("secret.txt"), "s");
        const auto status = [&bundle](const char *ref) {
            return core::resolveAsset(bundle, QString::fromUtf8(ref)).status;
        };
        QCOMPARE(status("asset:icons/db.svg"), Status::Ok);
        QCOMPARE(status("asset:icons/none.svg"), Status::Missing);
        QCOMPARE(status("asset:../kai.yml"), Status::Outside);
        QCOMPARE(status("asset:icons/../../../secret.txt"), Status::Outside);
        QCOMPARE(status("asset:/etc/passwd"), Status::Outside);
        QCOMPARE(status("asset:C:/x"), Status::Outside);
        QCOMPARE(core::resolveAsset(QString(), QStringLiteral("asset:icons/db.svg")).status, Status::NoBundle);
#ifndef Q_OS_WIN
        QVERIFY(QFile::link(dir.filePath(QStringLiteral("secret.txt")), bundle + QStringLiteral("/assets/link.txt")));
        QCOMPARE(status("asset:link.txt"), Status::Outside);
#endif
    }

    void validatorRefusesEscapingAssets()
    {
        QTemporaryDir dir;
        write(dir.path(), QStringLiteral("x.kai/kai.yml"), "project_name: \"x\"\n");
        write(dir.path(), QStringLiteral("x.kai/commands/up.yml"),
              "name: \"Up\"\ntype: \"command\"\ncommand: \"x\"\nicon: \"asset:../../etc/passwd\"\n");
        const auto result = core::validateProjectBundle(*core::locateProject(dir.path()));
        QVERIFY(result.hasErrors());
        const auto loose = core::validateKaiFileText(
            QStringLiteral("commands:\n  - name: \"a\"\n    type: \"command\"\n    command: \"x\"\n    icon: \"asset:a.png\"\n"));
        QVERIFY(!loose.hasErrors());
        QCOMPARE(loose.warningCount(), 1);
    }

    void siblingFilesAreReadAndWrittenBack()
    {
        QTemporaryDir dir;
        write(dir.path(), QStringLiteral("x.kai/kai.yml"), "project_name: \"x\"\n");
        write(dir.path(), QStringLiteral("x.kai/commands/report.py"), "print(1)\n");
        write(dir.path(), QStringLiteral("x.kai/commands/report.yml"),
              "name: \"Report\"\ntype: \"command\"\nlanguage: \"python\"\ncommand_file: \"report.py\"\n");
        const auto location = *core::locateProject(dir.path());
        const core::BundleReadResult read = core::readBundle(location);
        QVERIFY2(read.ok, qPrintable(read.errorText()));
        const QJsonObject command = read.root.value(QStringLiteral("commands")).toArray().at(0).toObject();
        QCOMPARE(command.value(QStringLiteral("command")).toString(), QStringLiteral("print(1)\n"));
        QVERIFY(!command.contains(QStringLiteral("command_file")));
        QVERIFY(read.files.contains(QStringLiteral("commands/report.py")));

        // Mudar o código no Kai grava só o .py.
        QJsonObject changed = command;
        changed.insert(QStringLiteral("command"), QStringLiteral("print(2)\n"));
        QJsonObject added{{QStringLiteral("name"), QStringLiteral("Other")}, {QStringLiteral("type"), QStringLiteral("command")},
                          {QStringLiteral("language"), QStringLiteral("node")}, {QStringLiteral("command"), QStringLiteral("x")}};
        const core::BundleWritePlan plan = core::planBundleWrite(location,
            QJsonObject{{QStringLiteral("project_name"), QStringLiteral("x")},
                        {QStringLiteral("commands"), QJsonArray{changed, added}}},
            QJsonObject{{QStringLiteral("project_name"), QStringLiteral("x")},
                        {QStringLiteral("commands"), QJsonArray{command}}}, read.files);
        QVERIFY2(plan.ok, qPrintable(plan.error));
        QStringList touched;
        for (const auto &action : plan.actions) touched << action.file;
        touched.sort();
        QCOMPARE(touched, (QStringList{QStringLiteral("commands/other.js"), QStringLiteral("commands/other.yml"),
                                       QStringLiteral("commands/report.py")}));
    }

    void siblingsCannotLeaveTheProjectFolder()
    {
        QTemporaryDir dir;
        write(dir.path(), QStringLiteral("secret.txt"), "s");
        write(dir.path(), QStringLiteral("x.kai/kai.yml"), "project_name: \"x\"\n");
        write(dir.path(), QStringLiteral("x.kai/commands/a.yml"),
              "name: \"A\"\ntype: \"command\"\ncommand_file: \"../../secret.txt\"\n");
        write(dir.path(), QStringLiteral("x.kai/commands/b.yml"),
              "name: \"B\"\ntype: \"command\"\ncommand: \"x\"\ncommand_file: \"a.yml\"\n");
        const core::BundleReadResult read = core::readBundle(*core::locateProject(dir.path()));
        QVERIFY(!read.ok);
        QCOMPARE(read.issues.size(), 2);
    }

    void displayIconNameUsesTheProjectOfTheItem()
    {
        QTemporaryDir dir;
        write(dir.path(), QStringLiteral("x.kai/kai.yml"), "project_name: \"x\"\nicon: \"asset:logo.png\"\n");
        write(dir.path(), QStringLiteral("x.kai/assets/logo.png"), "png");
        const ui::ProjectImportResult r = ui::ProjectSelector().importFromDirectory(dir.path());
        QVERIFY(r.success);
        const QVector<core::Folder> folders{r.folder};
        QVERIFY(core::displayIconName(r.folder.icon, r.folder.id, folders).endsWith(QStringLiteral("assets/logo.png")));
        QCOMPARE(core::displayIconName(QStringLiteral("asset:none.png"), r.folder.id, folders), QString());
        QCOMPARE(core::displayIconName(QStringLiteral("box"), r.folder.id, folders), QStringLiteral("box"));
    }
};

QTEST_MAIN(TestAssetRef)
#include "test_asset_ref.moc"
