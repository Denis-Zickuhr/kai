#include "core/kai-file-validator.h"
#include "core/project-location.h"
#include "core/project-bundle-read.h"
#include "engine/store-installer.h"

#include <algorithm>
#include <QDirIterator>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUuid>

#include "core/yaml-bridge.h"

namespace kai::engine {

StoreInstaller::StoreInstaller(StoreClient *client, QObject *parent) : QObject(parent), m_client(client) {}

QString StoreInstaller::sha256Hex(const QByteArray &data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex());
}

bool StoreInstaller::refLooksPinned(const QString &ref)
{
    static const QRegularExpression tag(QStringLiteral(R"(^v?\d+\.\d+(\.\d+)?([-+][0-9A-Za-z.-]+)?$)"));
    static const QRegularExpression sha(QStringLiteral("^[0-9a-fA-F]{7,64}$"));
    return tag.match(ref).hasMatch() || sha.match(ref).hasMatch();
}

void StoreInstaller::discard(const StoreStagedPackage &staged)
{
    if (!staged.dir.isEmpty()) {
        QDir(staged.dir).removeRecursively();
    }
}

QString StoreInstaller::payloadRoot(const QString &kaiFilePath)
{
    const QFileInfo manifest(kaiFilePath);
    const QDir dir = manifest.dir();
    return core::isBundleDirName(dir.dirName()) ? QFileInfo(dir.absolutePath()).absolutePath() : dir.absolutePath();
}

bool StoreInstaller::payloadHasFiles(const QString &payloadRoot)
{
    const QFileInfoList entries =
        QDir(payloadRoot).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot);
    return std::any_of(entries.cbegin(), entries.cend(), [](const QFileInfo &e) {
        return e.fileName() != QLatin1String("kai.yml") && e.fileName() != QLatin1String("package.yml");
    });
}

QString StoreInstaller::keepPayload(const QString &payload, const QString &installedRoot, const QString &stagingRoot,
                                    const QString &packageId)
{
    static const QRegularExpression segment(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    const QStringList parts = packageId.split(QLatin1Char('/'));
    if (parts.size() != 2 || !segment.match(parts[0]).hasMatch() || !segment.match(parts[1]).hasMatch()) {
        return {};
    }
    const QString publisherDir = installedRoot + QLatin1Char('/') + parts[0];
    if (!QDir().mkpath(publisherDir)) return {};
    // Uma cópia (ou a atualização, antes de a antiga sair) não pisa no que já está instalado.
    QString target = publisherDir + QLatin1Char('/') + parts[1];
    for (int n = 2; QFileInfo::exists(target); ++n) {
        target = publisherDir + QLatin1Char('/') + parts[1] + QStringLiteral("-%1").arg(n);
    }
    const QString staging = QDir::cleanPath(stagingRoot) + QLatin1Char('/');
    if (QDir::cleanPath(payload).startsWith(staging) && QDir().rename(payload, target)) {
        return target;
    }
    QDirIterator it(payload, QDir::Files | QDir::Hidden | QDir::NoSymLinks, QDirIterator::Subdirectories);
    const QDir from(payload);
    while (it.hasNext()) {
        const QString source = it.next();
        const QString copy = target + QLatin1Char('/') + from.relativeFilePath(source);
        if (!QDir().mkpath(QFileInfo(copy).absolutePath()) || !QFile::copy(source, copy)) {
            QDir(target).removeRecursively();
            return {};
        }
        QFile::setPermissions(copy, QFile::permissions(source) | QFile::WriteOwner);
    }
    return QDir(target).exists() ? target : QString();
}

void StoreInstaller::cancel()
{
    m_cancelled = true;
    if (m_client) m_client->cancel();
    if (m_git) m_git->cancel();
}

void StoreInstaller::finishWith(const QString &error, const QString &detail)
{
    if (m_done) {
        return;
    }
    m_done = true;
    StoreStagedPackage staged;
    staged.manifest = m_manifest;
    staged.error = error;
    staged.errorDetail = detail;
    staged.dir = m_dir;
    auto callback = std::move(m_callback);
    m_callback = nullptr;
    if (!error.isEmpty()) {
        discard(staged);
        staged.dir.clear();
    }
    if (callback) {
        callback(staged);
    }
}

void StoreInstaller::stage(const core::StoreManifest &manifest, const QString &manifestPath, const QString &stagingRoot,
                           std::function<void(const StoreStagedPackage &)> done)
{
    m_manifest = manifest;
    m_manifestDir = StoreClient::manifestDir(manifestPath);
    m_callback = std::move(done);
    m_cancelled = false;
    m_done = false;
    m_index = 0;
    m_totalBytes = 0;
    m_dir = QDir(stagingRoot).filePath(QUuid::createUuid().toString(QUuid::Id128).left(12));

    // Quem chega aqui já passou por validateStoreManifest, mas o instalador não confia: refaz as checagens que
    // protegem o disco.
    if (core::hasStoreErrors(core::validateStoreManifest(manifest))) {
        QMetaObject::invokeMethod(this, [this]() { finishWith(QStringLiteral("invalid_manifest")); }, Qt::QueuedConnection);
        return;
    }
    if (manifest.files.size() > store_limits::kMaxFiles) {
        QMetaObject::invokeMethod(this, [this]() { finishWith(QStringLiteral("too_many_files")); }, Qt::QueuedConnection);
        return;
    }
    if (!QDir().mkpath(m_dir)) {
        QMetaObject::invokeMethod(this, [this]() { finishWith(QStringLiteral("disk")); }, Qt::QueuedConnection);
        return;
    }
    if (manifest.clone) {
        stageClone();
    } else {
        fetchNext();
    }
}

void StoreInstaller::fetchNext()
{
    if (m_cancelled) {
        finishWith(QStringLiteral("cancelled"));
        return;
    }
    if (m_index >= m_manifest.files.size()) {
        finishBundled();
        return;
    }
    const core::StoreFile file = m_manifest.files[m_index];
    emit progress(m_index, m_manifest.files.size());
    const QString path = m_manifestDir.isEmpty() ? file.path : m_manifestDir + QLatin1Char('/') + file.path;
    if (!m_client) {
        finishWith(QStringLiteral("cancelled"));
        return;
    }
    m_client->fetch(path, store_limits::kFileBytes, [this, file](const StoreFetchResult &r) {
        if (m_done) {
            return;
        }
        if (m_cancelled) {
            finishWith(QStringLiteral("cancelled"));
            return;
        }
        if (!r.ok) {
            finishWith(r.error, file.path);
            return;
        }
        m_totalBytes += r.data.size();
        if (m_totalBytes > store_limits::kPackageBytes) {
            finishWith(QStringLiteral("too_large"), file.path);
            return;
        }
        if (sha256Hex(r.data) != file.sha256.toLower()) {
            finishWith(QStringLiteral("hash_mismatch"), file.path);
            return;
        }
        // O destino é sempre sob `m_dir`: o caminho já passou por isSafeStorePath, e ainda assim confere.
        const QString target = QDir::cleanPath(QDir(m_dir).filePath(file.path));
        if (!target.startsWith(QDir::cleanPath(m_dir) + QLatin1Char('/'))) {
            finishWith(QStringLiteral("unsafe_path"), file.path);
            return;
        }
        auto ok = std::make_shared<bool>(false);
        storeRunAsync(
            this,
            [ok, target, data = r.data]() {
                QDir().mkpath(QFileInfo(target).absolutePath());
                QSaveFile out(target);
                *ok = out.open(QIODevice::WriteOnly) && out.write(data) == data.size() && out.commit();
            },
            [this, ok, file]() {
                if (m_done) return;
                if (!*ok) {
                    finishWith(QStringLiteral("disk"), file.path);
                    return;
                }
                ++m_index;
                fetchNext();
            });
    });
}

void StoreInstaller::finishBundled()
{
    emit progress(m_manifest.files.size(), m_manifest.files.size());
    StoreStagedPackage staged;
    staged.manifest = m_manifest;
    staged.dir = m_dir;
    // O projeto do pacote é um kai.yml na raiz ou uma pasta .kai.
    const auto location = core::locateProject(m_dir);
    staged.kaiFilePath = location ? location->manifestPath : QDir(m_dir).filePath(QStringLiteral("kai.yml"));
    analyse(staged);
}

void StoreInstaller::stageClone()
{
    const core::StoreCloneSource clone = *m_manifest.clone;
    if (!m_git) m_git = new StoreGitCheckout(this);
    m_git->checkout(clone.url, clone.ref, QDir(m_dir).filePath(QStringLiteral("repo")), [this, clone](const QString &error) {
        if (m_done) return;
        if (!error.isEmpty()) {
            finishWith(error.section(QLatin1Char(':'), 0, 0), error.section(QLatin1Char(':'), 1));
            return;
        }
        StoreStagedPackage staged;
        staged.manifest = m_manifest;
        staged.dir = m_dir;
        staged.kaiFilePath = QDir(m_dir).filePath(QStringLiteral("repo/") + clone.path);
        staged.refMoves = !refLooksPinned(clone.ref);
        // A pasta do projeto é a do kai.yml dentro do checkout; o clone não leva a pasta .git junto na importação.
        const QString canonicalRepo = QFileInfo(QDir(m_dir).filePath(QStringLiteral("repo"))).canonicalFilePath();
        const QString canonicalFile = QFileInfo(staged.kaiFilePath).canonicalFilePath();
        if (canonicalFile.isEmpty() || !canonicalFile.startsWith(canonicalRepo + QLatin1Char('/'))) {
            finishWith(QStringLiteral("missing_kai_yml"), clone.path);
            return;
        }
        staged.kaiFilePath = canonicalFile;
        // `clone.path` também pode apontar para uma pasta .kai.
        if (QFileInfo(canonicalFile).isDir()) {
            staged.kaiFilePath = canonicalFile + QStringLiteral("/kai.yml");
        }
        analyse(staged);
    });
}

void StoreInstaller::analyse(StoreStagedPackage &staged)
{
    // Lê, valida e monta a prévia. É leitura de um arquivo pequeno que acabamos de gravar, na thread de trabalho.
    auto result = std::make_shared<StoreStagedPackage>(staged);
    storeRunAsync(
        this,
        [result]() {
            const QDir projectDir = QFileInfo(result->kaiFilePath).dir();
            if (core::isBundleDirName(projectDir.dirName()) && QFileInfo(result->kaiFilePath).isFile()) {
                // Pasta de projeto: validação e prévia sobre todos os arquivos dela.
                core::ProjectLocation location;
                location.storage = core::ProjectStorage::Bundle;
                location.bundleDir = projectDir.absolutePath();
                location.manifestPath = result->kaiFilePath;
                result->validation = core::validateProjectBundle(location);
                const core::BundleReadResult read = core::readBundle(location);
                result->preview = core::buildStorePreview(read.root);
                QDirIterator assets(location.bundleDir + QStringLiteral("/assets"), QDir::Files | QDir::Hidden,
                                    QDirIterator::Subdirectories);
                while (assets.hasNext()) {
                    assets.next();
                    ++result->preview.assetFiles;
                    result->preview.assetBytes += assets.fileInfo().size();
                    const QString suffix = assets.fileInfo().suffix().toLower();
                    if (QStringList{"sh", "bat", "cmd", "ps1", "exe", "py", "js"}.contains(suffix)
                        || assets.fileInfo().isExecutable()) {
                        result->preview.executableAssets << projectDir.relativeFilePath(assets.filePath());
                    }
                }
                if (!read.ok || result->validation.hasErrors()) {
                    result->error = QStringLiteral("invalid_kai_yml");
                    return;
                }
                result->ok = true;
                return;
            }
            QFile file(result->kaiFilePath);
            if (!file.open(QIODevice::ReadOnly) || file.size() > store_limits::kFileBytes) {
                result->error = QStringLiteral("missing_kai_yml");
                return;
            }
            const QString text = QString::fromUtf8(file.readAll());
            result->validation = core::validateKaiFileText(text);
            bool ok = false;
            const QString json = core::yamlTextToJsonText(text, &ok, nullptr);
            if (!ok) {
                result->error = QStringLiteral("invalid_kai_yml");
                return;
            }
            result->preview = core::buildStorePreview(QJsonDocument::fromJson(json.toUtf8()).object());
            if (result->validation.hasErrors()) {
                result->error = QStringLiteral("invalid_kai_yml");
                return;
            }
            result->ok = true;
        },
        [this, result]() {
            if (m_done) return;
            m_done = true;
            if (!result->error.isEmpty()) {
                // Mantém a lista de problemas da validação; só o conteúdo em disco é descartado.
                discard(*result);
                result->dir.clear();
                result->ok = false;
            }
            auto callback = std::move(m_callback);
            m_callback = nullptr;
            if (callback) callback(*result);
        });
}

} // namespace kai::engine
