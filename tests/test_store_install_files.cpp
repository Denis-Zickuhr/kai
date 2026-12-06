#include <QtTest>

#include <QJsonDocument>
#include <QTemporaryDir>

#include "core/config-manager.h"
#include "core/project-bundle-read.h"
#include "core/store-preview.h"
#include "core/working-dir.h"
#include "engine/store-installer.h"
#include "engine/store-publisher.h"
#include "ui/main-window.h"

using namespace kai;

namespace {

void write(const QString &root, const char *relative, const QByteArray &text)
{
    const QString path = root + QLatin1Char('/') + QString::fromLatin1(relative);
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
}

// Config, dados e staging temporários (o staging fora de <dados>/store: o instalador copia em vez de mover).
struct Env {
    QTemporaryDir config, data, staging;
    Env()
    {
        qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
        qputenv("XDG_DATA_HOME", data.path().toUtf8());
    }
};

core::StoreInstallRequest request(const QString &kaiFile, const char *id)
{
    core::StoreInstallRequest r;
    r.providerId = QStringLiteral("sample");
    r.packageId = QString::fromLatin1(id);
    r.version = QStringLiteral("1.0.0");
    r.kind = QStringLiteral("project");
    r.kaiFilePath = kaiFile;
    return r;
}

QString folderNamed(const QString &name)
{
    for (const core::Folder &f : core::ConfigManager().loadCommands().folders) {
        if (f.name == name) return f.id;
    }
    return QString();
}

} // namespace

class TestStoreInstallFiles : public QObject {
    Q_OBJECT

private slots:
    // B1: os arquivos de um pacote embutido continuam existindo depois que o staging é apagado.
    void anEmbeddedPackageKeepsItsFilesAfterInstalling()
    {
        Env env;
        // O pacote do B1 como a 1.0.0 o publicava: kai.yml solto + scripts/.
        const QString payload = env.staging.filePath(QStringLiteral("abc123"));
        write(payload, "kai.yml", "project_name: \"Loose scripts\"\ncommands:\n  - name: \"Deploy\"\n"
                                  "    type: \"command\"\n    command: \"./scripts/deploy.sh\"\n");
        write(payload, "scripts/deploy.sh", "echo deploy\n");

        ui::MainWindow window;
        QString message;
        QVERIFY2(window.installStorePackage(request(payload + QStringLiteral("/kai.yml"), "demo/loose"), message),
                 qPrintable(message));
        QDir(payload).removeRecursively(); // quem instalou descarta o staging

        const QString folderId = folderNamed(QStringLiteral("Loose scripts"));
        QVERIFY(!folderId.isEmpty());
        const QString workingDir = core::effectiveFolderWorkingDir(folderId, core::ConfigManager().loadCommands().folders);
        QVERIFY2(QFile::exists(workingDir + QStringLiteral("/scripts/deploy.sh")),
                 qPrintable(QStringLiteral("working dir: '%1'").arg(workingDir)));
        // Desinstalar apaga só o diretório que a Store criou.
        QVERIFY2(window.uninstallStorePackage(folderId, message), qPrintable(message));
        QVERIFY(!QDir(workingDir).exists());
    }

    // No Windows o caminho nativo ia para a pasta convertido para o formato do WSL (/mnt/c/...) e o Kai não achava o
    // projeto para gravar ("Não foi possível guardar os arquivos do pacote"). Aqui a `\` no nome da pasta de dados faz
    // a mesma conversão estragar o caminho.
    void aBundleKeepsTheNativePathOfWhereItWasInstalled()
    {
        Env env;
        qputenv("XDG_DATA_HOME", (env.data.path() + QStringLiteral("/win\\data")).toUtf8());
        const QString payload = env.staging.filePath(QStringLiteral("win789"));
        write(payload, "p.kai/kai.yml", "format: 2\nroot: \".\"\nproject_name: \"Native\"\n");
        write(payload, "p.kai/commands/job.yml", "name: \"Job\"\ntype: \"command\"\ncommand: \"echo job\"\n");

        ui::MainWindow window;
        QString message;
        QVERIFY2(window.installStorePackage(request(payload + QStringLiteral("/p.kai/kai.yml"), "demo/native"), message),
                 qPrintable(message));
        const QString folderId = folderNamed(QStringLiteral("Native"));
        const QString workingDir = core::effectiveFolderWorkingDir(folderId, core::ConfigManager().loadCommands().folders);
        QVERIFY2(QDir(workingDir).exists(), qPrintable(workingDir));
    }

    // Pacote-bundle: instalado como projeto; o que foi recusado na prévia sai também do DISCO.
    void aBundleInstallsAsAProjectAndRefusalsReachTheFiles()
    {
        Env env;
        const QString payload = env.staging.filePath(QStringLiteral("def456"));
        write(payload, "p.kai/kai.yml", "format: 2\nroot: \".\"\nproject_name: \"Bundle\"\n");
        write(payload, "p.kai/commands/job.yml",
              "name: \"Job\"\ntype: \"command\"\ncommand: \"echo job\"\ncron_expression: \"* * * * *\"\n"
              "auto_run: true\nhooks:\n  pre: [\"Other\"]\n");
        write(payload, "p.kai/commands/Sub/_folder.yml", "hooks:\n  pre: [\"Other\"]\n");
        write(payload, "p.kai/commands/Sub/other.yml", "name: \"Other\"\ntype: \"command\"\ncommand: \"echo o\"\n");
        write(payload, "p.kai/commands/Sub/skip.yml", "name: \"Skipped\"\ntype: \"command\"\ncommand: \"echo s\"\n");

        ui::MainWindow window;
        QString message;
        core::StoreInstallRequest r = request(payload + QStringLiteral("/p.kai/kai.yml"), "demo/bundle");
        r.excludeCommands = {QStringLiteral("Skipped")};
        QVERIFY2(window.installStorePackage(r, message), qPrintable(message));

        const core::CommandsData saved = core::ConfigManager().loadCommands();
        const QString folderId = folderNamed(QStringLiteral("Bundle"));
        core::Folder root;
        for (const core::Folder &f : saved.folders) {
            if (f.id == folderId) root = f;
        }
        QVERIFY(root.isProject);
        QVERIFY(!root.projectBundle.isEmpty());
        const QString bundleDir = QDir::cleanPath(root.workingDir + QLatin1Char('/') + root.projectBundle);
        QVERIFY(bundleDir.contains(QStringLiteral("/store/installed/demo/bundle")));
        QVERIFY(!QFile::exists(bundleDir + QStringLiteral("/commands/Sub/skip.yml")));

        // Um "Sync File -> Kai" relê os arquivos: nada do que ficou de fora volta.
        core::ProjectLocation location = *core::locateProject(bundleDir);
        const core::BundleReadResult read = core::readBundle(location);
        QVERIFY2(read.ok, qPrintable(read.errorText()));
        const QString text = QString::fromUtf8(QJsonDocument(read.root).toJson());
        QVERIFY2(!text.contains(QStringLiteral("cron_expression")), qPrintable(text));
        QVERIFY2(!text.contains(QStringLiteral("auto_run")), qPrintable(text));
        QVERIFY2(!text.contains(QStringLiteral("hooks")), qPrintable(text));
        QVERIFY(!text.contains(QStringLiteral("Skipped")));

        // Editar um arquivo instalado conta como edição (Update oferece cópia).
        const core::CommandsData now = core::ConfigManager().loadCommands();
        const QString before = core::storeContentHash(folderId, now);
        write(bundleDir, "commands/Sub/other.yml", "name: \"Other\"\ntype: \"command\"\ncommand: \"edited\"\n");
        QVERIFY(core::storeContentHash(folderId, now) != before);
    }

    void anInstallNeverLeavesTheInstalledRoot()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("payload")), "kai.yml", "x");
        for (const char *id : {"../x", "a/../../x", "a", "/etc/x"}) {
            QVERIFY(engine::StoreInstaller::keepPayload(dir.filePath(QStringLiteral("payload")),
                dir.filePath(QStringLiteral("installed")), dir.filePath(QStringLiteral("staging")),
                QString::fromLatin1(id)).isEmpty());
        }
    }

    // Um publicador usa caminho relativo: a lista de arquivos é relativa ao pacote.
    void packingARelativeDirectoryListsRelativePaths()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("pkg")), "package.yml",
              "package_format: 1\nid: \"demo/rel\"\nkind: \"project\"\nversion: \"1.0.0\"\nname: \"Rel\"\nfiles: []\n");
        write(dir.filePath(QStringLiteral("pkg")), "r.kai/kai.yml", "project_name: \"Rel\"\n");
        const QString previous = QDir::currentPath();
        QVERIFY(QDir::setCurrent(dir.path()));
        const engine::StorePublishReport packed = engine::packStorePackageDir(QStringLiteral("pkg"));
        const engine::StorePublishReport checked = engine::validateStorePackageDir(QStringLiteral("pkg"));
        QDir::setCurrent(previous);
        QVERIFY(packed.ok);
        QCOMPARE(checked.errorCount(), 0);
        QFile manifest(dir.filePath(QStringLiteral("pkg/package.yml")));
        QVERIFY(manifest.open(QIODevice::ReadOnly));
        const QByteArray text = manifest.readAll();
        QVERIFY(text.contains("path: \"r.kai/kai.yml\""));
        QVERIFY(text.contains("project_bundle"));
        QVERIFY(text.contains("1.1.0-beta.1"));
    }
};

QTEST_MAIN(TestStoreInstallFiles)
#include "test_store_install_files.moc"
