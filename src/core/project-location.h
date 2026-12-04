#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

namespace kai::core {

// Onde está o projeto de um diretório: um kai.yml solto ou uma PASTA DE PROJETO (`nome.kai/` ou `.kai/`, com o
// kai.yml dentro). A pasta de projeto é só um layout sobre o mesmo formato (ver core/project-bundle-read.h).

enum class ProjectStorage { SingleFile, Bundle };

struct ProjectLocation {
    ProjectStorage storage = ProjectStorage::SingleFile;
    QString manifestPath; // .../kai.yml (solto ou dentro da pasta de projeto)
    QString bundleDir;    // vazio em SingleFile
    QString rootDir;      // raiz do projeto (PROJECT_PATH)

    bool isBundle() const { return storage == ProjectStorage::Bundle; }
};

// "x.kai" ou ".kai".
bool isBundleDirName(const QString &name);

// Os projetos definidos em `directory` (ou o próprio, se ele é uma pasta de projeto). Pastas de projeto vencem um
// kai.yml solto; várias convivem (cada uma é um projeto). Lê só o manifesto, pela chave "root".
QVector<ProjectLocation> locateProjects(const QString &directory, QStringList *warnings = nullptr);
std::optional<ProjectLocation> locateProject(const QString &directory, QStringList *warnings = nullptr);

// Nome do projeto quando o manifesto não diz: o da pasta de projeto sem ".kai", ou o do diretório.
QString fallbackProjectName(const ProjectLocation &location);

} // namespace kai::core
