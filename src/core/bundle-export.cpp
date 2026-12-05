#include "core/bundle-export.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSet>

#include "core/asset-ref.h"
#include "core/project-bundle-write.h"
#include "core/yaml-bridge.h"

namespace kai::core {

namespace {

class Bringer {
public:
    Bringer(const QString &baseDir, BundleBringPlan &plan) : m_base(baseDir), m_plan(plan) {}

    QJsonValue walk(const QJsonValue &value)
    {
        if (value.isArray()) {
            QJsonArray out;
            for (const QJsonValue &item : value.toArray()) out.append(walk(item));
            return out;
        }
        if (!value.isObject()) return value;
        QJsonObject object = value.toObject();
        for (const QString &key : object.keys()) {
            object.insert(key, walk(object.value(key)));
        }
        const QString icon = object.value(QStringLiteral("icon")).toString();
        if (icon.startsWith(QStringLiteral("file:"))) {
            object.insert(QStringLiteral("icon"), bring(icon.mid(5), QStringLiteral("icons"), icon));
        }
        // Corpo binário.
        if (object.value(QStringLiteral("body_type")).toString() == QLatin1String("file")) {
            const QString path = object.value(QStringLiteral("body_file")).toString();
            if (!path.isEmpty()) {
                object.insert(QStringLiteral("body_file"), bring(path, QStringLiteral("files"), path));
            }
        }
        // Campo de arquivo de um multipart.
        if (object.value(QStringLiteral("file")).toBool(false) && object.value(QStringLiteral("value")).isString()) {
            const QString path = object.value(QStringLiteral("value")).toString();
            object.insert(QStringLiteral("value"), bring(path, QStringLiteral("files"), path));
        }
        return object;
    }

private:
    QString bring(const QString &path, const QString &folder, const QString &original)
    {
        if (path.isEmpty() || isAssetRef(path) || path.contains(QStringLiteral("{{"))) return original;
        const QString absolute = QDir::cleanPath(QDir(m_base).absoluteFilePath(path));
        const auto known = m_bySource.constFind(absolute);
        if (known != m_bySource.constEnd()) return QStringLiteral("asset:") + known.value();
        const QFileInfo info(absolute);
        if (!info.isFile()) {
            if (!m_plan.missing.contains(path)) m_plan.missing << path;
            return original;
        }
        const QString suffix = info.suffix().isEmpty() ? QString() : QLatin1Char('.') + info.suffix();
        QString asset = folder + QLatin1Char('/') + info.fileName();
        for (int n = 2; m_taken.contains(asset.toLower()); ++n) {
            asset = QStringLiteral("%1/%2-%3%4").arg(folder, info.completeBaseName()).arg(n).arg(suffix);
        }
        m_taken.insert(asset.toLower());
        m_bySource.insert(absolute, asset);
        m_plan.copies << BundleFileCopy{absolute, asset};
        return QStringLiteral("asset:") + asset;
    }

    QString m_base;
    BundleBringPlan &m_plan;
    QHash<QString, QString> m_bySource;
    QSet<QString> m_taken;
};

} // namespace

QJsonObject rewriteExternalFiles(const QJsonObject &root, const QString &baseDir, BundleBringPlan &plan)
{
    return Bringer(baseDir, plan).walk(root).toObject();
}

bool copyBundleAssets(const BundleBringPlan &plan, const QString &bundleDir, QString *failed)
{
    for (const BundleFileCopy &copy : plan.copies) {
        QString target = bundleDir + QStringLiteral("/assets/") + copy.asset;
        if (!QDir().mkpath(QFileInfo(target).absolutePath())) {
            if (failed) *failed = copy.asset;
            return false;
        }
        // Um arquivo que já está lá (de uma vez anterior) fica como está.
        if (!QFileInfo::exists(target) && !QFile::copy(copy.source, target)) {
            if (failed) *failed = copy.source;
            return false;
        }
    }
    return true;
}

bool createBundle(const QString &bundleDir, const QJsonObject &root, const QString &rootValue, bool scriptsInFiles,
                  QString *error)
{
    const auto fail = [error](const QString &text) {
        if (error) *error = text;
        return false;
    };
    if (QFileInfo::exists(bundleDir)) return fail(bundleDir);
    if (!QDir().mkpath(bundleDir)) return fail(bundleDir);
    const auto broken = [&bundleDir, &fail](const QString &text) {
        QDir(bundleDir).removeRecursively(); // criado agora: nada do usuário aqui
        return fail(text);
    };

    // Manifesto mínimo; o escritor do sync preenche o resto.
    QJsonObject seed{{QStringLiteral("format"), 2}, {QStringLiteral("root"), rootValue}};
    if (!scriptsInFiles) {
        seed.insert(QStringLiteral("layout"), QJsonObject{{QStringLiteral("scripts"), QStringLiteral("inline")}});
    }
    QSaveFile manifest(bundleDir + QStringLiteral("/kai.yml"));
    if (!manifest.open(QIODevice::WriteOnly)) return broken(manifest.fileName());
    manifest.write(jsonTextToYamlText(QString::fromUtf8(QJsonDocument(seed).toJson())).toUtf8());
    if (!manifest.commit()) return broken(manifest.fileName());

    ProjectLocation location;
    location.storage = ProjectStorage::Bundle;
    location.bundleDir = bundleDir;
    location.manifestPath = bundleDir + QStringLiteral("/kai.yml");
    QJsonObject content = root;
    for (const char *key : {"format", "root", "layout"}) content.remove(QLatin1String(key));
    const BundleWritePlan plan = planBundleWrite(location, content, QJsonObject(), {});
    if (!plan.ok) return broken(plan.error);
    QString failed;
    if (!applyBundleWrite(bundleDir, plan.actions, &failed)) return broken(failed);
    return true;
}

} // namespace kai::core
