#include "core/boot-state.h"

#include "core/semver.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace kai::core {

QString bootStatePath(const QString &configDir)
{
    return configDir + QStringLiteral("/boot-state.json");
}

BootState loadBootState(const QString &path)
{
    BootState state;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return state;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    state.lastBootVersion = o.value(QStringLiteral("last_boot_version")).toString();
    return state;
}

bool saveBootState(const QString &path, const BootState &state)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QJsonObject o{{QStringLiteral("last_boot_version"), state.lastBootVersion}};
    file.write(QJsonDocument(o).toJson());
    return file.commit();
}

bool hasVersionBump(const BootState &state, const QString &current, bool hasUserData)
{
    if (state.lastBootVersion.isEmpty()) return hasUserData;
    return compareVersions(current, state.lastBootVersion) > 0;
}

} // namespace kai::core
