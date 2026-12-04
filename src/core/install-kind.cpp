#include "core/install-kind.h"

#include <QDir>
#include <QProcessEnvironment>
#include <QSettings>

namespace kai::core {

namespace {

QString normalized(const QString &path)
{
    return path.isEmpty() ? QString() : QDir::cleanPath(QDir::fromNativeSeparators(path));
}

} // namespace

InstallKind classifyInstall(const InstallProbe &probe)
{
    const QString appDir = normalized(probe.appDir);
    if (probe.windows) {
        const QString installed = normalized(probe.registryInstallDir);
        const bool sameDir = !installed.isEmpty() && appDir.compare(installed, Qt::CaseInsensitive) == 0;
        return sameDir ? InstallKind::WindowsInstaller : InstallKind::WindowsPortable;
    }
    // $APPIMAGE é herdada por processos filhos: só vale se o executável estiver mesmo dentro da montagem ($APPDIR),
    // senão um Kai aberto de dentro de OUTRA AppImage trocaria o arquivo dela ao se atualizar.
    const QString mount = normalized(probe.appImageMountDir);
    if (!probe.appImagePath.isEmpty() && !mount.isEmpty() && appDir.startsWith(mount + QLatin1Char('/'))) {
        return InstallKind::AppImage;
    }
    return InstallKind::Unmanaged;
}

InstallKind detectInstallKind(const QString &appDir)
{
    InstallProbe probe;
    probe.appDir = appDir;
#if defined(Q_OS_WIN)
    probe.windows = true;
    probe.registryInstallDir = QSettings(QStringLiteral("HKEY_CURRENT_USER\\Software\\Kai"), QSettings::NativeFormat)
                                   .value(QStringLiteral("InstallDir"))
                                   .toString();
#else
    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    probe.appImagePath = env.value(QStringLiteral("APPIMAGE"));
    probe.appImageMountDir = env.value(QStringLiteral("APPDIR"));
#endif
    return classifyInstall(probe);
}

} // namespace kai::core
