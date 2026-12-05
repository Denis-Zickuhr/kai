#pragma once

#include <QString>
#include <QStringList>

namespace kai::cli {

// `kai convert --bundle [dir] [--keep]`: transforma o kai.yml de `dir` numa pasta `<dir>.kai/`; o kai.yml vira
// kai.yml.bak (com --keep ele fica).
int runConvertVerb(const QStringList &args);

// `kai init [--force] [--bundle]`: cria um kai.yml na pasta atual a partir da detecção do import de projeto
// (package.json, docker-compose.yml, Makefile...); sem nada detectado, um exemplo mínimo.
int runInitVerb(const QStringList &args);

struct InitManifest {
    QString text;           // conteúdo do arquivo
    int commandCount = 0;
    QStringList ecosystems; // grupos detectados (vazio = exemplo mínimo)
};

// Puro sobre o disco: não grava nada.
InitManifest buildInitManifest(const QString &directory);

// "Subir tudo (docker compose up)" -> "subir-tudo-docker-compose-up".
QString cliSlug(const QString &text);

} // namespace kai::cli
