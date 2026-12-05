#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QSize>
#include <QString>
#include <QVector>

namespace kai::core {

// As últimas capturas SALVAS (<config>/screenshot-history.json), a mais nova primeiro. Local: nunca sai daqui.
struct ScreenshotRecord {
    QString path;
    QDateTime when;
    QSize size;
    QString mode;

    QJsonObject toJson() const;
};

QString screenshotHistoryPath(const QString &configDir);
// Ausente ou corrompido = lista vazia.
QVector<ScreenshotRecord> loadScreenshotHistory(const QString &file);
// Põe `record` no começo e corta em `limit` (0 apaga o histórico). Bloqueia em I/O: use num worker.
bool addScreenshotRecord(const QString &file, const ScreenshotRecord &record, int limit);

} // namespace kai::core
