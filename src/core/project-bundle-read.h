#pragma once

#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "core/project-location.h"

namespace kai::core {

// Lê uma pasta de projeto e JUNTA os arquivos num único objeto no formato do kai.yml: os comandos de `commands/`
// ganham "folder" pelo subdiretório e os `_folder.yml` viram entradas de "folders". Daí em diante vale o caminho de
// sempre (convertProjectFormat, validador, sync). Bloqueia em I/O: fora da thread da UI quando o bundle é grande.

struct BundleIssue {
    QString file;    // relativo à pasta de projeto
    QString message; // traduzida
};

struct BundleReadResult {
    bool ok = false; // false = algum arquivo não pôde entrar: nada é importado pela metade
    QJsonObject root;
    QVector<BundleIssue> issues;
    QStringList commandFiles; // arquivo de origem de cada item de root["commands"], na mesma ordem
    QStringList files;        // todos os lidos, relativos à pasta de projeto
    // Arquivos irmãos (command_file / body_file), por "pasta\x1fnome" do comando: caminho relativo à pasta de projeto.
    QHash<QString, QString> commandFileSiblings;
    QHash<QString, QString> bodyFileSiblings;
    // collections/ e notes/, por "pasta\x1fnome": o arquivo do item (.yml/.csv da coleção, arquivo da nota) e o CSV.
    QHash<QString, QString> collectionFiles;
    QHash<QString, QString> collectionCsvFiles;
    QHash<QString, QString> noteFiles;

    QString errorText() const; // "arquivo: mensagem", uma por linha
};

BundleReadResult readBundle(const ProjectLocation &location);

} // namespace kai::core
