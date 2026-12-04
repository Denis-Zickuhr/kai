#pragma once

#include <QString>

namespace kai::core {

// Como este Kai está instalado; decide o que "instalar uma atualização" significa.
enum class InstallKind { WindowsInstaller, WindowsPortable, AppImage, Unmanaged };

// O que a detecção olha, separado para os testes não dependerem da máquina.
struct InstallProbe {
    bool windows = false;
    QString appDir;             // pasta do executável
    QString registryInstallDir; // HKCU\Software\Kai\InstallDir (gravado pelo instalador)
    QString appImagePath;       // $APPIMAGE
    QString appImageMountDir;   // $APPDIR
};

InstallKind classifyInstall(const InstallProbe &probe);
InstallKind detectInstallKind(const QString &appDir);

} // namespace kai::core
