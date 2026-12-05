#include "core/project-location.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

#include "core/yaml-bridge.h"
#include "utils/translation-manager.h"

namespace kai::core {

namespace {

const QString kManifest = QStringLiteral("kai.yml");
constexpr qint64 kMaxManifestBytes = 2 * 1024 * 1024;

// Chave "root" do manifesto: relativa à pasta de projeto, default o pai dela. Caminho absoluto é recusado.
QString rootDirOf(const QString &bundleDir, const QString &manifestPath, QStringList *warnings)
{
    QString root = QStringLiteral("..");
    QFile file(manifestPath);
    if (file.open(QIODevice::ReadOnly)) {
        bool ok = false;
        const QString json = yamlTextToJsonText(QString::fromUtf8(file.read(kMaxManifestBytes)), &ok, nullptr);
        const QString declared =
            ok ? QJsonDocument::fromJson(json.toUtf8()).object().value(QStringLiteral("root")).toString().trimmed()
               : QString();
        if (!declared.isEmpty()) {
            if (QDir::isAbsolutePath(declared)) {
                if (warnings) *warnings << utils::tr(QStringLiteral("project_bundle.warning.absolute_root")).arg(declared);
            } else {
                root = declared;
            }
        }
    }
    return QDir::cleanPath(QDir(bundleDir).absoluteFilePath(root));
}

std::optional<ProjectLocation> bundleAt(const QString &bundleDir, QStringList *warnings)
{
    const QString manifest = QDir(bundleDir).absoluteFilePath(kManifest);
    if (!QFileInfo(manifest).isFile()) {
        return std::nullopt;
    }
    ProjectLocation location;
    location.storage = ProjectStorage::Bundle;
    location.bundleDir = QDir::cleanPath(QDir(bundleDir).absolutePath());
    location.manifestPath = manifest;
    location.rootDir = rootDirOf(location.bundleDir, manifest, warnings);
    return location;
}

} // namespace

bool isBundleDirName(const QString &name)
{
    return name.endsWith(QLatin1String(".kai"), Qt::CaseInsensitive);
}

QVector<ProjectLocation> locateProjects(const QString &directory, QStringList *warnings)
{
    QVector<ProjectLocation> found;
    const QDir dir(directory);
    if (directory.isEmpty() || !dir.exists()) {
        return found;
    }
    if (isBundleDirName(QDir(dir.absolutePath()).dirName())) {
        if (const auto own = bundleAt(dir.absolutePath(), warnings)) {
            found << *own;
            return found;
        }
    }
    const QFileInfoList children = dir.entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                                     QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &child : children) {
        if (!isBundleDirName(child.fileName())) {
            continue;
        }
        if (const auto bundle = bundleAt(child.absoluteFilePath(), warnings)) {
            found << *bundle;
        }
    }
    const QString loose = dir.absoluteFilePath(kManifest);
    if (QFileInfo(loose).isFile()) {
        if (found.isEmpty()) {
            ProjectLocation location;
            location.manifestPath = loose;
            location.rootDir = QDir::cleanPath(dir.absolutePath());
            found << location;
        } else if (warnings) {
            *warnings << utils::tr(QStringLiteral("project_bundle.warning.two_definitions")).arg(dir.absolutePath());
        }
    }
    return found;
}

std::optional<ProjectLocation> locateProject(const QString &directory, QStringList *warnings)
{
    const QVector<ProjectLocation> found = locateProjects(directory, warnings);
    if (found.isEmpty()) {
        return std::nullopt;
    }
    return found.first();
}

QString fallbackProjectName(const ProjectLocation &location)
{
    if (location.isBundle()) {
        const QString name = QDir(location.bundleDir).dirName();
        if (name.size() > 4) {
            return name.left(name.size() - 4);
        }
        return QFileInfo(QFileInfo(location.bundleDir).absolutePath()).fileName(); // ".kai": o diretório que a contém
    }
    return QFileInfo(location.rootDir).fileName();
}

} // namespace kai::core
