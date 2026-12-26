#include "core/pinned-terminals.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace kai::core {

QString pinnedTerminalsPath(const QString &configDir)
{
    return configDir + QStringLiteral("/pinned-terminals.json");
}

QVector<PinnedTerminal> loadPinnedTerminals(const QString &path)
{
    QVector<PinnedTerminal> result;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return result;
    const QJsonArray array = QJsonDocument::fromJson(file.readAll()).array();
    for (const QJsonValue &value : array) {
        const QJsonObject o = value.toObject();
        const QString profile = o.value(QStringLiteral("profile")).toString();
        if (!profile.isEmpty()) {
            result.append({profile, o.value(QStringLiteral("cwd")).toString(),
                           o.value(QStringLiteral("name")).toString()});
        }
    }
    return result;
}

bool savePinnedTerminals(const QString &path, const QVector<PinnedTerminal> &terminals)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return false;
    QJsonArray array;
    for (const PinnedTerminal &t : terminals) {
        array.append(QJsonObject{{QStringLiteral("profile"), t.profile}, {QStringLiteral("cwd"), t.cwd},
                                 {QStringLiteral("name"), t.name}});
    }
    file.write(QJsonDocument(array).toJson());
    return file.commit();
}

} // namespace kai::core
