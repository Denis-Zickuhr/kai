#include "core/asset-ref.h"

#include <QDir>
#include <QFileInfo>

#include "core/working-dir.h"

namespace kai::core {

namespace {
const QString kPrefix = QStringLiteral("asset:");
constexpr qint64 kMaxIconBytes = 512 * 1024;
} // namespace

bool isAssetRef(const QString &value)
{
    return value.startsWith(kPrefix);
}

AssetResolution resolveAsset(const QString &bundleDir, const QString &ref)
{
    AssetResolution out;
    if (bundleDir.isEmpty()) {
        return out;
    }
    out.status = AssetResolution::Status::Outside;
    if (!isAssetRef(ref)) {
        return out;
    }
    const QString relative = QDir::fromNativeSeparators(ref.mid(kPrefix.size()));
    // "C:..." e "/..." são absolutos em algum sistema: recusados em todos.
    if (relative.isEmpty() || relative.startsWith(QLatin1Char('/')) || relative.contains(QLatin1Char(':'))) {
        return out;
    }
    const QString assets = QDir::cleanPath(QDir(bundleDir).absoluteFilePath(QStringLiteral("assets")));
    const QString path = QDir::cleanPath(assets + QLatin1Char('/') + relative);
    if (!path.startsWith(assets + QLatin1Char('/'))) {
        return out;
    }
    const QFileInfo info(path);
    if (!info.isFile()) {
        out.status = AssetResolution::Status::Missing;
        return out;
    }
    // Um link (no arquivo ou em qualquer diretório do caminho, inclusive o próprio assets/) não pode sair do bundle.
    const QString realBundle = QFileInfo(bundleDir).canonicalFilePath();
    const QString real = info.canonicalFilePath();
    if (realBundle.isEmpty() || !real.startsWith(realBundle + QStringLiteral("/assets/"))) {
        return out;
    }
    out.status = AssetResolution::Status::Ok;
    out.path = path;
    return out;
}

QString bundleDirForFolder(const QString &folderId, const QVector<Folder> &folders)
{
    const ProjectRoot root = projectRootFor(folderId, folders);
    if (root.directory.isEmpty()) {
        return {};
    }
    for (const Folder &folder : folders) {
        if (folder.id == root.projectFolderId && !folder.projectBundle.isEmpty()) {
            return QDir::cleanPath(root.directory + QLatin1Char('/') + folder.projectBundle);
        }
    }
    return {};
}

QString displayIconName(const QString &icon, const QString &folderId, const QVector<Folder> &folders)
{
    if (!isAssetRef(icon)) {
        return icon;
    }
    const AssetResolution asset = resolveAsset(bundleDirForFolder(folderId, folders), icon);
    if (asset.status != AssetResolution::Status::Ok || QFileInfo(asset.path).size() > kMaxIconBytes) {
        return {};
    }
    return QStringLiteral("file:") + asset.path;
}

} // namespace kai::core
