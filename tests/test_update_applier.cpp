#include <QtTest>

#include <QTemporaryDir>

#include "engine/update-applier.h"

using namespace kai;

class TestUpdateApplier : public QObject {
    Q_OBJECT

    static void write(const QString &path, const QByteArray &data)
    {
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(data);
    }

    static QByteArray read(const QString &path)
    {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    }

private slots:
    void swapsTheAppImageKeepingTheOldOne()
    {
        QTemporaryDir dir;
        const QString app = dir.filePath(QStringLiteral("Kai.AppImage"));
        const QString fresh = dir.filePath(QStringLiteral("download.AppImage"));
        write(app, "old");
        write(app + QStringLiteral(".old"), "older");
        write(fresh, "new");
        const auto result = engine::applyAppImage(fresh, app, dir.filePath(QStringLiteral("Downloads")));
        QVERIFY(result.ok);
        QVERIFY(!result.savedElsewhere);
        QCOMPARE(result.path, app);
        QCOMPARE(read(app), QByteArray("new"));
        QCOMPARE(read(app + QStringLiteral(".old")), QByteArray("old"));
        QVERIFY(!QFile::exists(app + QStringLiteral(".new")));
        QVERIFY(QFile::permissions(app) & QFile::ExeOwner);
    }

    void fallsBackWhenTheFolderIsNotWritable()
    {
        QTemporaryDir dir;
        const QString locked = dir.filePath(QStringLiteral("locked"));
        QVERIFY(QDir().mkpath(locked));
        const QString app = locked + QStringLiteral("/Kai.AppImage");
        const QString fresh = dir.filePath(QStringLiteral("download.AppImage"));
        write(app, "old");
        write(fresh, "new");
        QVERIFY(QFile::setPermissions(locked, QFile::ReadOwner | QFile::ExeOwner));
        QFile probe(locked + QStringLiteral("/probe"));
        if (probe.open(QIODevice::WriteOnly)) {
            QFile::setPermissions(locked, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
            QSKIP("rodando como root: a pasta somente leitura ainda aceita escrita");
        }
        const auto result = engine::applyAppImage(fresh, app, dir.filePath(QStringLiteral("Downloads")));
        QFile::setPermissions(locked, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        QVERIFY(result.ok);
        QVERIFY(result.savedElsewhere);
        QCOMPARE(read(app), QByteArray("old"));
        QCOMPARE(read(result.path), QByteArray("new"));
    }

    void removesStaleDownloadsButTheOfferedVersion()
    {
        QTemporaryDir dir;
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("1.0.1")));
        QVERIFY(QDir(dir.path()).mkpath(QStringLiteral("1.0.2")));
        write(dir.filePath(QStringLiteral("1.0.1/a")), "a");
        engine::removeStaleDownloads(dir.path(), QStringLiteral("1.0.2"));
        QTRY_VERIFY(!QFile::exists(dir.filePath(QStringLiteral("1.0.1"))));
        QVERIFY(QFile::exists(dir.filePath(QStringLiteral("1.0.2"))));
    }
};

QTEST_GUILESS_MAIN(TestUpdateApplier)
#include "test_update_applier.moc"
