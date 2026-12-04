#include <QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "core/bundle-export.h"
#include "core/project-bundle-read.h"
#include "utils/zip-archive.h"
#include "utils/third_party/miniz/miniz.h"

using namespace kai;

namespace {

void write(const QString &path, const QByteArray &data)
{
    QVERIFY(QDir().mkpath(QFileInfo(path).absolutePath()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(data);
}

// Um zip montado à mão, para os casos que o Kai nunca produziria.
void makeZip(const QString &path, const QList<QPair<QByteArray, QByteArray>> &entries)
{
    mz_zip_archive zip{};
    QVERIFY(mz_zip_writer_init_heap(&zip, 0, 0));
    for (const auto &entry : entries) {
        QVERIFY(mz_zip_writer_add_mem(&zip, entry.first.constData(), entry.second.constData(),
                                      static_cast<size_t>(entry.second.size()), MZ_DEFAULT_COMPRESSION));
    }
    void *data = nullptr;
    size_t size = 0;
    QVERIFY(mz_zip_writer_finalize_heap_archive(&zip, &data, &size));
    write(path, QByteArray(static_cast<const char *>(data), static_cast<qsizetype>(size)));
    mz_free(data);
    mz_zip_writer_end(&zip);
}

} // namespace

class TestZipArchive : public QObject {
    Q_OBJECT

private slots:
    void roundTripsAProjectFolderWithAccents()
    {
        QTemporaryDir dir;
        const QString bundle = dir.filePath(QStringLiteral("ação.kai"));
        write(bundle + QStringLiteral("/kai.yml"), "project_name: \"x\"\n");
        write(bundle + QStringLiteral("/assets/ícone.bin"), QByteArray(100000, '\x7f'));
        const QString zip = dir.filePath(QStringLiteral("out.kai.zip"));
        QVERIFY(utils::zipDirectory(bundle, zip).ok);
        QTemporaryDir target;
        const utils::ZipResult r = utils::unzipProject(zip, target.path());
        QVERIFY2(r.ok, qPrintable(r.error + r.detail));
        QFile asset(r.projectDir + QStringLiteral("/assets/ícone.bin"));
        QVERIFY(asset.open(QIODevice::ReadOnly));
        QCOMPARE(asset.readAll().size(), 100000);
        // Não passa por cima do que já está lá.
        QCOMPARE(utils::unzipProject(zip, target.path()).error, QStringLiteral("exists"));
    }

    void refusesZipSlipAndOversizedArchives()
    {
        QTemporaryDir dir;
        QTemporaryDir target;
        const QString zip = dir.filePath(QStringLiteral("bad.kai.zip"));
        for (const QByteArray &name : {QByteArray("x.kai/../../evil"), QByteArray("/etc/evil"),
                                       QByteArray("x.kai\\..\\evil"), QByteArray("C:/evil")}) {
            // O miniz se recusa a GRAVAR estes nomes: escreve um neutro do mesmo tamanho e troca os bytes.
            const QByteArray placeholder(name.size(), 'q');
            makeZip(zip, {{"x.kai/kai.yml", "a"}, {placeholder, "pwned"}});
            QFile file(zip);
            QVERIFY(file.open(QIODevice::ReadWrite));
            QByteArray bytes = file.readAll();
            bytes.replace(placeholder, name);
            file.seek(0);
            file.write(bytes);
            file.close();
            QCOMPARE(utils::unzipProject(zip, target.path()).error, QStringLiteral("unsafe_entry"));
        }
        QVERIFY(QDir(target.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot).isEmpty());
        makeZip(zip, {{"x.kai/kai.yml", QByteArray(5000, 'a')}});
        QCOMPARE(utils::unzipProject(zip, target.path(), 1000).error, QStringLiteral("too_large"));
        QCOMPARE(utils::unzipProject(zip, target.path(), 100000, 0).error, QStringLiteral("too_many"));
        makeZip(zip, {{"other/kai.yml", "a"}});
        QCOMPARE(utils::unzipProject(zip, target.path()).error, QStringLiteral("not_a_project"));
    }

    // Exportar: o que é referenciado fora vai para assets/ e a pasta criada é lida de volta.
    void bringingFilesInMakesASelfContainedFolder()
    {
        QTemporaryDir dir;
        write(dir.filePath(QStringLiteral("logo.png")), "png");
        write(dir.filePath(QStringLiteral("data/a.bin")), "a");
        const QJsonObject command{
            {QStringLiteral("name"), QStringLiteral("Up")},
            {QStringLiteral("type"), QStringLiteral("http")},
            {QStringLiteral("icon"), QStringLiteral("file:") + dir.filePath(QStringLiteral("logo.png"))},
            {QStringLiteral("http_config"),
             QJsonObject{{QStringLiteral("url"), QStringLiteral("http://x")},
                         {QStringLiteral("body_type"), QStringLiteral("file")},
                         {QStringLiteral("body_file"), QStringLiteral("data/a.bin")}}}};
        const QJsonObject root{{QStringLiteral("project_name"), QStringLiteral("P")},
                               {QStringLiteral("commands"), QJsonArray{command}},
                               {QStringLiteral("icon"), QStringLiteral("file:/nowhere/x.png")}};
        core::BundleBringPlan plan;
        const QJsonObject rewritten = core::rewriteExternalFiles(root, dir.path(), plan);
        QCOMPARE(plan.copies.size(), 2);
        QCOMPARE(plan.missing, QStringList{QStringLiteral("/nowhere/x.png")});
        const QString bundle = dir.filePath(QStringLiteral("out/p.kai"));
        QString error;
        QVERIFY2(core::createBundle(bundle, rewritten, QStringLiteral("."), true, &error), qPrintable(error));
        QVERIFY(core::copyBundleAssets(plan, bundle));
        QVERIFY(QFile::exists(bundle + QStringLiteral("/assets/icons/logo.png")));
        QVERIFY(QFile::exists(bundle + QStringLiteral("/assets/files/a.bin")));
        const core::BundleReadResult read = core::readBundle(*core::locateProject(bundle));
        QVERIFY2(read.ok, qPrintable(read.errorText()));
        const QJsonObject back = read.root.value(QStringLiteral("commands")).toArray().at(0).toObject();
        QCOMPARE(back.value(QStringLiteral("icon")).toString(), QStringLiteral("asset:icons/logo.png"));
        // Não sobrescreve uma pasta existente.
        QVERIFY(!core::createBundle(bundle, rewritten, QStringLiteral("."), true, &error));
    }
};

QTEST_GUILESS_MAIN(TestZipArchive)
#include "test_zip_archive.moc"
