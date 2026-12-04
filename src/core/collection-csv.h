#pragma once

#include <QChar>
#include <QString>
#include <QStringList>
#include <QVector>

namespace kai::core {

// Linhas delimitadas (CSV/TSV) com aspas no estilo RFC 4180: célula entre aspas pode ter o delimitador, aspas
// dobradas e quebras de linha. Linhas totalmente vazias são omitidas. Usado pelo "importar entries" das coleções e
// pelos CSV de `collections/` numa pasta de projeto.
QVector<QStringList> parseDelimited(const QString &text, QChar delimiter);

// O inverso: aspas só onde precisa, linhas com "\n".
QString writeDelimited(const QVector<QStringList> &rows, QChar delimiter = QLatin1Char(','));

} // namespace kai::core
