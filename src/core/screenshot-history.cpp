#include "core/screenshot-history.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>

namespace kai::core {

QJsonObject ScreenshotRecord::toJson() const
{
    return QJsonObject{{QStringLiteral("path"), path}, {QStringLiteral("when"), when.toString(Qt::ISODate)},
                       {QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()},
                       {QStringLiteral("mode"), mode}};
}

QString screenshotHistoryPath(const QString &configDir)
{
    return configDir + QStringLiteral("/screenshot-history.json");
}

QVector<ScreenshotRecord> loadScreenshotHistory(const QString &file)
{
    QVector<ScreenshotRecord> out;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) return out;
    for (const QJsonValue &v : QJsonDocument::fromJson(f.readAll()).array()) {
        const QJsonObject o = v.toObject();
        ScreenshotRecord r;
        r.path = o.value(QStringLiteral("path")).toString();
        r.when = QDateTime::fromString(o.value(QStringLiteral("when")).toString(), Qt::ISODate);
        r.size = QSize(o.value(QStringLiteral("width")).toInt(), o.value(QStringLiteral("height")).toInt());
        r.mode = o.value(QStringLiteral("mode")).toString();
        if (!r.path.isEmpty()) out << r;
    }
    return out;
}

bool addScreenshotRecord(const QString &file, const ScreenshotRecord &record, int limit)
{
    QVector<ScreenshotRecord> records = loadScreenshotHistory(file);
    records.prepend(record);
    while (records.size() > qMax(0, limit)) records.removeLast();
    QJsonArray array;
    for (const ScreenshotRecord &r : std::as_const(records)) array.append(r.toJson());
    QDir().mkpath(QFileInfo(file).absolutePath());
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(array).toJson());
    return f.commit();
}

} // namespace kai::core
