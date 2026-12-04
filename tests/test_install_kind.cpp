#include <QtTest>

#include "core/install-kind.h"

using namespace kai::core;

class TestInstallKind : public QObject {
    Q_OBJECT

private slots:
    void windowsInstalledVersusPortable()
    {
        InstallProbe probe;
        probe.windows = true;
        probe.appDir = QStringLiteral("C:/Users/a/AppData/Local/Programs/Kai");
        probe.registryInstallDir = QStringLiteral("c:\\users\\a\\appdata\\local\\programs\\Kai\\");
#if !defined(Q_OS_WIN)
        // Fora do Windows o separador '\' não é convertido por QDir.
        probe.registryInstallDir = QStringLiteral("c:/users/a/appdata/local/programs/Kai/");
#endif
        QCOMPARE(classifyInstall(probe), InstallKind::WindowsInstaller);
        probe.appDir = QStringLiteral("D:/portable/kai");
        QCOMPARE(classifyInstall(probe), InstallKind::WindowsPortable);
        probe.registryInstallDir.clear();
        QCOMPARE(classifyInstall(probe), InstallKind::WindowsPortable);
    }

    void appImageNeedsTheExecutableInsideTheMount()
    {
        InstallProbe probe;
        probe.appDir = QStringLiteral("/tmp/.mount_KaiAbc/usr/bin");
        probe.appImagePath = QStringLiteral("/home/a/Kai.AppImage");
        probe.appImageMountDir = QStringLiteral("/tmp/.mount_KaiAbc");
        QCOMPARE(classifyInstall(probe), InstallKind::AppImage);
        // Variáveis herdadas de outra AppImage (ex.: um terminal): este Kai não é dela.
        probe.appDir = QStringLiteral("/home/a/kai/build/bin");
        QCOMPARE(classifyInstall(probe), InstallKind::Unmanaged);
        probe.appImagePath.clear();
        QCOMPARE(classifyInstall(probe), InstallKind::Unmanaged);
    }
};

QTEST_GUILESS_MAIN(TestInstallKind)
#include "test_install_kind.moc"
