#include "core/run-history.h"

#include <QStandardPaths>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QUuid>

namespace kai::core {

RunHistory::RunHistory(QObject *parent)
    : QObject(parent)
{
}

QString RunHistory::filePath() const
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    QDir().mkpath(dir);
    return QDir(dir).filePath(QStringLiteral("runs.json"));
}

QVector<RunRecord> RunHistory::readAll() const
{
    QVector<RunRecord> records;
    QFile f(filePath());
    if (!f.open(QIODevice::ReadOnly)) {
        return records;
    }
    const QByteArray data = f.readAll();
    f.close();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(data, &err);
    if (err.error != QJsonParseError::NoError || !doc.isArray()) {
        return records; // corrupção -> vazio (seguro)
    }
    const QJsonArray arr = doc.array();
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        RunRecord r;
        r.id = o.value("id").toString();
        r.commandId = o.value("command_id").toString();
        r.commandName = o.value("command_name").toString();
        r.commandType = o.value("command_type").toString();
        r.startedAt = QDateTime::fromString(o.value("started_at").toString(), Qt::ISODate);
        r.durationMs = static_cast<qint64>(o.value("duration_ms").toDouble());
        r.success = o.value("success").toBool();
        r.output = o.value("output").toString();
        r.keep = o.value("keep").toInt();
        records.append(r);
    }
    return records;
}

bool RunHistory::writeAll(const QVector<RunRecord> &records) const
{
    QJsonArray arr;
    for (const RunRecord &r : records) {
        QJsonObject o;
        o["id"] = r.id;
        o["command_id"] = r.commandId;
        o["command_name"] = r.commandName;
        o["command_type"] = r.commandType;
        o["started_at"] = r.startedAt.toString(Qt::ISODate);
        o["duration_ms"] = static_cast<double>(r.durationMs);
        o["success"] = r.success;
        o["output"] = r.output;
        if (r.keep > 0) {
            o["keep"] = r.keep;
        }
        arr.append(o);
    }
    // Escrita atômica (tmp + rename).
    const QString path = filePath();
    QFile tmp(path + QStringLiteral(".tmp"));
    if (!tmp.open(QIODevice::WriteOnly)) {
        return false;
    }
    tmp.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
    tmp.close();
    QFile::remove(path);
    return tmp.rename(path);
}

QVector<RunRecord> RunHistory::load() const
{
    return readAll();
}

void RunHistory::append(const RunRecord &record)
{
    QVector<RunRecord> records = readAll();
    RunRecord r = record;
    if (r.id.isEmpty()) {
        r.id = QUuid::createUuid().toString(QUuid::Id128);
    }
    if (r.output.size() > kMaxOutputChars) {
        r.output = r.output.right(kMaxOutputChars);
    }
    // As medidas são lidas antes de incluir o registro, para a montagem inicial não contá-lo duas vezes.
    QJsonObject stats = readStats(records);
    QJsonArray own = stats.value(r.commandId).toArray();
    own.prepend(QJsonArray{r.startedAt.toString(Qt::ISODate), static_cast<double>(r.durationMs), r.success});
    while (own.size() > kMaxStats) {
        own.removeLast();
    }
    stats.insert(r.commandId, own);
    QFile statsFile(statsFilePath());
    if (statsFile.open(QIODevice::WriteOnly)) {
        statsFile.write(QJsonDocument(stats).toJson(QJsonDocument::Compact));
        statsFile.close();
    }

    r.keep = qBound(0, r.keep, kMaxOwnRecords);
    records.prepend(r); // mais recente primeiro

    // Quem tem histórico próprio conta só nele; os demais dividem o limite geral. A preferência de agora vale para
    // todos os registros do comando (desligar devolve os antigos ao limite geral).
    QVector<RunRecord> kept;
    QHash<QString, int> ownCount;
    int shared = 0;
    for (RunRecord &item : records) {
        if (item.commandId == r.commandId) {
            item.keep = r.keep;
        }
        const bool fits = item.keep > 0 ? ++ownCount[item.commandId] <= item.keep : ++shared <= kMaxRecords;
        if (fits) {
            kept.append(item);
        }
    }
    writeAll(kept);
}

QString RunHistory::statsFilePath() const
{
    return QFileInfo(filePath()).dir().filePath(QStringLiteral("run-stats.json"));
}

QJsonObject RunHistory::readStats(const QVector<RunRecord> &records) const
{
    QFile f(statsFilePath());
    if (f.open(QIODevice::ReadOnly)) {
        return QJsonDocument::fromJson(f.readAll()).object(); // corrupção -> vazio (seguro)
    }
    QHash<QString, QJsonArray> byCommand;
    for (const RunRecord &r : records) {
        byCommand[r.commandId].append(
            QJsonArray{r.startedAt.toString(Qt::ISODate), static_cast<double>(r.durationMs), r.success});
    }
    QJsonObject stats;
    for (auto it = byCommand.cbegin(); it != byCommand.cend(); ++it) {
        stats.insert(it.key(), it.value());
    }
    return stats;
}

QVector<RunStat> RunHistory::stats(const QString &commandId) const
{
    QVector<RunStat> result;
    // O histórico só é lido quando as medidas ainda não existem (primeira vez).
    const QVector<RunRecord> records = QFile::exists(statsFilePath()) ? QVector<RunRecord>() : readAll();
    const QJsonArray entries = readStats(records).value(commandId).toArray();
    for (const QJsonValue &value : entries) {
        const QJsonArray entry = value.toArray();
        result.append({QDateTime::fromString(entry.at(0).toString(), Qt::ISODate),
                       static_cast<qint64>(entry.at(1).toDouble()), entry.at(2).toBool()});
    }
    return result;
}

void RunHistory::clear()
{
    writeAll({});
    QFile::remove(statsFilePath());
}

} // namespace kai::core
