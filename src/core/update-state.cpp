#include "core/update-state.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace kai::core {

QString updateStatePath(const QString &configDir)
{
    return configDir + QStringLiteral("/update-state.json");
}

QString updateCachePath(const QString &configDir)
{
    return configDir + QStringLiteral("/update-cache.json");
}

UpdateState loadUpdateState(const QString &path)
{
    UpdateState state;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return state;
    const QJsonObject o = QJsonDocument::fromJson(file.readAll()).object();
    state.skippedVersion = o.value(QStringLiteral("skipped_version")).toString();
    state.lastCheck = QDateTime::fromString(o.value(QStringLiteral("last_check")).toString(), Qt::ISODate);
    state.lastResult = o.value(QStringLiteral("last_result")).toString();
    return state;
}

bool saveUpdateState(const QString &path, const UpdateState &state)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    const QJsonObject o{{QStringLiteral("skipped_version"), state.skippedVersion},
                        {QStringLiteral("last_check"), state.lastCheck.toString(Qt::ISODate)},
                        {QStringLiteral("last_result"), state.lastResult}};
    file.write(QJsonDocument(o).toJson());
    return file.commit();
}

} // namespace kai::core
