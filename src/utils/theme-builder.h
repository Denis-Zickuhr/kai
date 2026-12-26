#pragma once

#include <QColor>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

namespace kai::utils {

// O que o usuário escolhe ao criar um tema; o resto da aparência do app é derivado.
struct ThemeColors {
    QVector<QColor> ansi; // 16
    QColor foreground;
    QColor background; // do app
    QColor output;     // da Saída e do terminal (terminal_bg)
    QColor cursor;
    QColor selection;
    QColor accent;
};

// As cores de um tema (variáveis já resolvidas), com os padrões do terminal no que faltar.
ThemeColors themeColorsFrom(const QMap<QString, QString> &variables);

// Novo tema a partir de `base` (JSON do tema de origem). Se fundo, texto e destaque não mudaram, o app mantém a
// aparência da origem e só o terminal muda; senão os tons do app são derivados dos três.
QJsonObject buildTheme(const QJsonObject &base, const QString &name, const ThemeColors &original, const ThemeColors &colors);

} // namespace kai::utils
