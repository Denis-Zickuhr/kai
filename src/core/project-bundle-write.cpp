#include "core/project-bundle-write.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMap>
#include <QSaveFile>
#include <QSet>

#include <algorithm>

#include "core/models.h"
#include "core/note-files.h"
#include "core/project-bundle-read.h"
#include "core/yaml-bridge.h"

namespace kai::core {

namespace {

const QString kManifest = QStringLiteral("kai.yml");
const QString kCommands = QStringLiteral("commands");
const QString kFolderFile = QStringLiteral("_folder.yml");

QString yamlOf(const QJsonObject &object)
{
    return jsonTextToYamlText(QString::fromUtf8(QJsonDocument(object).toJson()));
}

QJsonObject readYamlObject(const QString &path, bool *ok = nullptr)
{
    QFile file(path);
    bool parsed = false;
    QJsonObject object;
    if (file.open(QIODevice::ReadOnly)) {
        const QString json = yamlTextToJsonText(QString::fromUtf8(file.readAll()), &parsed, nullptr);
        if (parsed) object = QJsonDocument::fromJson(json.toUtf8()).object();
    }
    if (ok) *ok = parsed;
    return object;
}

// Os valores lembrados de execuções não são mudança no projeto.
QJsonObject comparable(QJsonObject command)
{
    command.remove(QStringLiteral("last_param_values"));
    command.remove(QStringLiteral("kip_last_values"));
    command.remove(QStringLiteral("param_usage_history"));
    return command;
}

// "folders" do export por caminho, sem as chaves que o caminho já diz.
QHash<QString, QJsonObject> foldersByPath(const QJsonObject &exportRoot)
{
    QHash<QString, QJsonObject> out;
    for (const QJsonValue &value : exportRoot.value(QStringLiteral("folders")).toArray()) {
        QJsonObject meta = value.toObject();
        const QString path = meta.take(QStringLiteral("path")).toString();
        meta.remove(QStringLiteral("name"));
        out.insert(path, meta);
    }
    return out;
}

// Uma pasta do Kai vira diretório só se o nome servir em qualquer sistema.
bool usableDirName(const QString &segment)
{
    Note probe;
    probe.name = segment;
    probe.type = QStringLiteral("text");
    return !segment.startsWith(QLatin1Char('.')) && noteFileName(probe) == segment + QStringLiteral(".txt");
}

QString fileSlug(const QString &name)
{
    Note probe;
    probe.name = name.trimmed().toLower().replace(QLatin1Char(' '), QLatin1Char('-'));
    while (probe.name.startsWith(QLatin1Char('.')) || probe.name.startsWith(QLatin1Char('_'))) {
        probe.name.remove(0, 1);
    }
    if (probe.name.isEmpty()) probe.name = QStringLiteral("command");
    probe.type = QStringLiteral("text");
    QString file = noteFileName(probe);
    file.chop(4); // ".txt"
    return file;
}

struct Disk {
    QJsonObject manifest;
    QHash<QString, QString> commandSibling; // chave do comando -> arquivo irmão do código
    QHash<QString, QString> bodySibling;
    QHash<QString, QString> commandFile; // chave do comando -> arquivo
    QHash<QString, QStringList> fileKeys; // arquivo -> chaves, na ordem do arquivo
    QHash<QString, QJsonObject> fileCommands; // chave -> comando como está no disco (sem "folder")
    QSet<QString> lowerPaths;             // todos os arquivos existentes, em minúsculas
};

QString keyOf(const QJsonObject &command)
{
    return command.value(QStringLiteral("folder")).toString() + QChar(0x1f)
        + command.value(QStringLiteral("name")).toString();
}

class Planner {
public:
    Planner(const ProjectLocation &location, const QJsonObject &exportRoot, const QJsonObject &diskExport,
            const QStringList &managed)
        : m_bundle(location.bundleDir), m_location(location), m_export(exportRoot), m_baseline(diskExport),
          m_managed(managed)
    {
    }
    BundleWritePlan plan();

private:
    void put(const QString &relative, const QJsonObject &object, bool unchanged);
    QString folderDir(const QString &folderPath) const; // "" = não vira diretório (fica no manifesto)
    QString freeFile(const QString &dir, const QString &slug, const QString &extension = QStringLiteral("yml"));
    // Grava um arquivo irmão se o conteúdo mudou.
    void putText(const QString &relative, const QString &content);
    // Tira do comando o que vive num arquivo irmão (gravando-o) e deixa a referência, relativa ao .yml.
    QJsonObject withSiblings(const QString &key, const QString &yml, QJsonObject command);

    QDir m_bundle;
    ProjectLocation m_location;
    QJsonObject m_export;
    QJsonObject m_baseline;
    QStringList m_managed;
    Disk m_disk;
    BundleWritePlan m_plan;
    QSet<QString> m_kept; // arquivos que continuam valendo
    QHash<QString, QString> m_dirs; // pasta do Kai (minúsculas) -> caminho que ficou com o diretório
};

void Planner::put(const QString &relative, const QJsonObject &object, bool unchanged)
{
    m_kept.insert(relative);
    if (unchanged) return;
    BundleWriteAction action;
    action.kind = QFileInfo::exists(m_bundle.absoluteFilePath(relative)) ? BundleWriteAction::Kind::Update
                                                                          : BundleWriteAction::Kind::Create;
    action.file = relative;
    action.content = yamlOf(object);
    m_plan.actions << action;
}

QString Planner::folderDir(const QString &folderPath) const
{
    if (folderPath.isEmpty()) return kCommands;
    const QStringList segments = folderPath.split(QLatin1Char('/'));
    for (const QString &segment : segments) {
        if (!usableDirName(segment)) return QString();
    }
    // "Dev" e "dev" seriam o mesmo diretório no Windows e no macOS: a segunda fica no manifesto.
    QString prefix;
    for (const QString &segment : segments) {
        prefix = prefix.isEmpty() ? segment : prefix + QLatin1Char('/') + segment;
        const auto owner = m_dirs.constFind(prefix.toLower());
        if (owner != m_dirs.constEnd() && owner.value() != prefix) return QString();
    }
    return kCommands + QLatin1Char('/') + folderPath;
}

void Planner::putText(const QString &relative, const QString &content)
{
    m_kept.insert(relative);
    if (!m_plan.files.contains(relative)) m_plan.files << relative;
    QFile file(m_bundle.absoluteFilePath(relative));
    const bool exists = file.exists();
    if (exists && file.open(QIODevice::ReadOnly)) {
        QString current = QString::fromUtf8(file.readAll());
        current.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        if (current == content) return;
    }
    m_plan.actions << BundleWriteAction{exists ? BundleWriteAction::Kind::Update : BundleWriteAction::Kind::Create,
                                        relative, content};
}

QJsonObject Planner::withSiblings(const QString &key, const QString &yml, QJsonObject command)
{
    const QDir base(m_bundle.absoluteFilePath(QFileInfo(yml).path()));
    const auto reference = [this, &base](const QString &sibling) {
        return base.relativeFilePath(m_bundle.absoluteFilePath(sibling));
    };
    QString code = m_disk.commandSibling.value(key);
    // Código de linguagem NOVO vai para um arquivo de verdade (shell fica no YAML), salvo layout.scripts: inline.
    if (code.isEmpty() && !m_disk.commandFile.contains(key)
        && m_disk.manifest.value(QStringLiteral("layout")).toObject().value(QStringLiteral("scripts")).toString()
            != QLatin1String("inline")) {
        const QString language = command.value(QStringLiteral("language")).toString();
        const QString extension = language == QLatin1String("python") ? QStringLiteral("py")
            : language == QLatin1String("node")                      ? QStringLiteral("js")
            : language == QLatin1String("php")                       ? QStringLiteral("php")
                                                                     : QString();
        if (!extension.isEmpty()) {
            code = freeFile(QFileInfo(yml).path(), fileSlug(command.value(QStringLiteral("name")).toString()), extension);
        }
    }
    if (!code.isEmpty() && command.contains(QStringLiteral("command"))) {
        putText(code, command.take(QStringLiteral("command")).toString());
        command.insert(QStringLiteral("command_file"), reference(code));
    }
    const QString body = m_disk.bodySibling.value(key);
    QJsonObject http = command.value(QStringLiteral("http_config")).toObject();
    if (!body.isEmpty() && http.value(QStringLiteral("body_type")).toString() != QLatin1String("file")
        && http.contains(QStringLiteral("body"))) {
        putText(body, http.take(QStringLiteral("body")).toString());
        http.insert(QStringLiteral("body_file"), reference(body));
        command.insert(QStringLiteral("http_config"), http);
    }
    return command;
}

QString Planner::freeFile(const QString &dir, const QString &slug, const QString &extension)
{
    for (int n = 1;; ++n) {
        const QString candidate = dir + QLatin1Char('/') + slug + (n == 1 ? QString() : QStringLiteral("-%1").arg(n))
            + QLatin1Char('.') + extension;
        if (!m_disk.lowerPaths.contains(candidate.toLower())) {
            m_disk.lowerPaths.insert(candidate.toLower());
            return candidate;
        }
    }
}

BundleWritePlan Planner::plan()
{
    const BundleReadResult read = readBundle(m_location);
    if (!read.ok) {
        m_plan.error = read.errorText();
        return m_plan;
    }
    m_disk.manifest = readYamlObject(m_location.manifestPath);
    const QJsonArray diskCommands = read.root.value(QStringLiteral("commands")).toArray();
    for (int i = 0; i < diskCommands.size(); ++i) {
        QJsonObject command = diskCommands.at(i).toObject();
        const QString key = keyOf(command);
        const QString file = read.commandFiles.value(i);
        m_disk.commandFile.insert(key, file);
        m_disk.fileKeys[file] << key;
        command.remove(QStringLiteral("folder"));
        m_disk.fileCommands.insert(key, command);
    }
    m_disk.commandSibling = read.commandFileSiblings;
    m_disk.bodySibling = read.bodyFileSiblings;
    QDirIterator it(m_bundle.absoluteFilePath(kCommands), QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        m_disk.lowerPaths.insert(m_bundle.relativeFilePath(it.next()).toLower());
    }
    for (const QString &file : read.files) {
        QString folder = QFileInfo(file).path();
        while (folder.startsWith(kCommands + QLatin1Char('/'))) {
            const QString path = folder.mid(kCommands.size() + 1);
            m_dirs.insert(path.toLower(), path);
            folder = QFileInfo(folder).path();
        }
    }

    QHash<QString, QJsonObject> baseline;
    for (const QJsonValue &value : m_baseline.value(QStringLiteral("commands")).toArray()) {
        baseline.insert(keyOf(value.toObject()), comparable(value.toObject()));
    }

    // --- comandos ---
    QMap<QString, QJsonObject> commandsByKey;
    QStringList order;
    QSet<QString> foldersWithCommands;
    for (const QJsonValue &value : m_export.value(QStringLiteral("commands")).toArray()) {
        const QJsonObject command = value.toObject();
        const QString key = keyOf(command);
        commandsByKey.insert(key, command);
        order << key;
        QString folder = command.value(QStringLiteral("folder")).toString();
        while (!folder.isEmpty()) {
            foldersWithCommands.insert(folder);
            folder = folder.left(qMax(0, folder.lastIndexOf(QLatin1Char('/'))));
        }
    }

    QJsonArray manifestCommands;
    QMap<QString, QStringList> byFile; // arquivo -> chaves a gravar
    for (const QString &key : std::as_const(order)) {
        const QJsonObject command = commandsByKey.value(key);
        const QString existing = m_disk.commandFile.value(key);
        if (existing == kManifest) {
            manifestCommands.append(withSiblings(key, kManifest, command));
        } else if (!existing.isEmpty()) {
            byFile[existing] << key;
        } else {
            const QString folder = command.value(QStringLiteral("folder")).toString();
            const QString dir = folderDir(folder);
            if (dir.isEmpty()) {
                manifestCommands.append(command);
                continue;
            }
            if (!folder.isEmpty()) m_dirs.insert(folder.toLower(), folder);
            byFile[freeFile(dir, fileSlug(command.value(QStringLiteral("name")).toString()))] << key;
        }
    }
    for (auto file = byFile.constBegin(); file != byFile.constEnd(); ++file) {
        QStringList keys = file.value();
        const QStringList onDisk = m_disk.fileKeys.value(file.key());
        // Mantém a ordem que o arquivo já tinha.
        std::stable_sort(keys.begin(), keys.end(), [&onDisk](const QString &a, const QString &b) {
            return onDisk.indexOf(a) < onDisk.indexOf(b);
        });
        bool unchanged = keys.size() == onDisk.size();
        QJsonArray commands;
        for (const QString &key : std::as_const(keys)) {
            QJsonObject command = commandsByKey.value(key);
            QJsonObject now = comparable(command);
            QJsonObject before = baseline.value(key);
            // O que mora num arquivo irmão não muda o .yml.
            if (m_disk.commandSibling.contains(key)) {
                now.remove(QStringLiteral("command"));
                before.remove(QStringLiteral("command"));
            }
            if (m_disk.bodySibling.contains(key)) {
                for (QJsonObject *side : {&now, &before}) {
                    QJsonObject http = side->value(QStringLiteral("http_config")).toObject();
                    http.remove(QStringLiteral("body"));
                    side->insert(QStringLiteral("http_config"), http);
                }
            }
            unchanged = unchanged && onDisk.contains(key) && baseline.contains(key) && now == before;
            command.remove(QStringLiteral("folder"));
            commands.append(withSiblings(key, file.key(), command));
        }
        bool parsed = false;
        const bool wasList = readYamlObject(m_bundle.absoluteFilePath(file.key()), &parsed)
                                 .value(QStringLiteral("commands")).isArray();
        const QJsonObject content = (commands.size() == 1 && !wasList)
            ? commands.first().toObject()
            : QJsonObject{{QStringLiteral("commands"), commands}};
        put(file.key(), content, unchanged);
        m_plan.files << file.key();
    }

    // --- pastas (_folder.yml) ---
    QSet<QString> manifestFolderPaths;
    for (const QJsonValue &value : m_disk.manifest.value(QStringLiteral("folders")).toArray()) {
        manifestFolderPaths.insert(value.toObject().value(QStringLiteral("path")).toString());
    }
    QJsonArray manifestFolders;
    const QHash<QString, QJsonObject> baselineFolders = foldersByPath(m_baseline);
    for (const QJsonValue &value : m_export.value(QStringLiteral("folders")).toArray()) {
        QJsonObject meta = value.toObject();
        const QString path = meta.value(QStringLiteral("path")).toString();
        if (path.isEmpty()) continue;
        const QString dir = manifestFolderPaths.contains(path) ? QString() : folderDir(path);
        if (dir.isEmpty()) {
            manifestFolders.append(meta);
            continue;
        }
        const QString file = dir + QLatin1Char('/') + kFolderFile;
        const bool exists = QFileInfo::exists(m_bundle.absoluteFilePath(file));
        meta.remove(QStringLiteral("path"));
        meta.remove(QStringLiteral("name"));
        const bool unchanged = baselineFolders.contains(path) && baselineFolders.value(path) == meta;
        // O próprio diretório já diz tudo: sem arquivo novo para uma pasta que não mudou ou não tem nada a dizer.
        if (!exists && foldersWithCommands.contains(path)
            && (unchanged || meta.isEmpty() || (meta.size() == 1 && meta.contains(QStringLiteral("order"))
                                                && !baselineFolders.contains(path)))) {
            continue;
        }
        if (meta.isEmpty()) {
            meta.insert(QStringLiteral("name"), path.section(QLatin1Char('/'), -1));
        }
        m_dirs.insert(path.toLower(), path);
        put(file, meta, unchanged && (exists || foldersWithCommands.contains(path)));
        m_plan.files << file;
    }

    // --- manifesto ---
    QJsonObject manifest = m_export;
    manifest.remove(QStringLiteral("commands"));
    manifest.remove(QStringLiteral("folders"));
    for (const char *key : {"format", "root", "layout", "logo", "collections", "$schema"}) {
        const QString name = QLatin1String(key);
        if (m_disk.manifest.contains(name)) manifest.insert(name, m_disk.manifest.value(name));
    }
    if (!manifestCommands.isEmpty()) manifest.insert(QStringLiteral("commands"), manifestCommands);
    if (!manifestFolders.isEmpty()) manifest.insert(QStringLiteral("folders"), manifestFolders);

    // Igual à base = o que o manifesto diz não mudou (o que mora em outros arquivos não conta aqui).
    const auto manifestPart = [this](QJsonObject root, const QSet<QString> &inManifest) {
        QJsonArray commands;
        for (const QJsonValue &v : root.value(QStringLiteral("commands")).toArray()) {
            const QString key = keyOf(v.toObject());
            if (!inManifest.contains(key)) continue;
            QJsonObject c = comparable(v.toObject());
            if (m_disk.commandSibling.contains(key)) c.remove(QStringLiteral("command"));
            commands.append(c);
        }
        for (const char *key : {"commands", "folders", "kai_export", "format", "root", "layout", "logo", "collections",
                                "$schema"}) {
            root.remove(QLatin1String(key));
        }
        root.insert(QStringLiteral("commands"), commands);
        return root;
    };
    QSet<QString> now, before;
    for (const QJsonValue &v : std::as_const(manifestCommands)) now.insert(keyOf(v.toObject()));
    for (auto key = m_disk.commandFile.constBegin(); key != m_disk.commandFile.constEnd(); ++key) {
        if (key.value() == kManifest) before.insert(key.key());
    }
    bool sameFolders = true;
    for (const QJsonValue &v : std::as_const(manifestFolders)) {
        QJsonObject meta = v.toObject();
        const QString path = meta.take(QStringLiteral("path")).toString();
        meta.remove(QStringLiteral("name"));
        sameFolders = sameFolders && baselineFolders.contains(path) && baselineFolders.value(path) == meta;
    }
    put(kManifest, manifest, sameFolders && manifestPart(m_export, now) == manifestPart(m_baseline, before));

    // --- órfãos: só o que o Kai leu como item e já não tem item ---
    for (const QString &file : std::as_const(m_managed)) {
        if (m_kept.contains(file) || !file.startsWith(kCommands + QLatin1Char('/'))
            || file.contains(QStringLiteral("..")) || !QFileInfo(m_bundle.absoluteFilePath(file)).isFile()) {
            continue;
        }
        m_plan.actions << BundleWriteAction{BundleWriteAction::Kind::Delete, file, QString()};
    }
    m_plan.ok = true;
    return m_plan;
}

} // namespace

BundleWritePlan planBundleWrite(const ProjectLocation &location, const QJsonObject &exportRoot,
                                const QJsonObject &diskExport, const QStringList &managedFiles)
{
    return Planner(location, exportRoot, diskExport, managedFiles).plan();
}

bool applyBundleWrite(const QString &bundleDir, const QVector<BundleWriteAction> &actions, QString *failedFile)
{
    const QDir bundle(bundleDir);
    const auto fail = [failedFile](const QString &file) {
        if (failedFile) *failedFile = file;
        return false;
    };
    for (const BundleWriteAction &action : actions) {
        const QString path = bundle.absoluteFilePath(action.file);
        // Nunca escreve fora da pasta de projeto (nem através de um link).
        if (action.file.contains(QStringLiteral("..")) || QDir::isAbsolutePath(action.file)
            || QFileInfo(path).isSymLink()) {
            return fail(action.file);
        }
        if (action.kind == BundleWriteAction::Kind::Delete) {
            if (QFile::exists(path) && !QFile::remove(path)) return fail(action.file);
            // Diretórios que ficaram vazios por causa disto.
            QDir dir = QFileInfo(path).dir();
            while (dir.absolutePath() != bundle.absolutePath() && dir.isEmpty(QDir::AllEntries | QDir::Hidden
                                                                              | QDir::NoDotAndDotDot)) {
                const QString name = dir.dirName();
                dir.cdUp();
                if (!dir.rmdir(name)) break;
            }
            continue;
        }
        if (!QDir().mkpath(QFileInfo(path).absolutePath())) return fail(action.file);
        QSaveFile file(path);
        if (!file.open(QIODevice::WriteOnly)) return fail(action.file);
        file.write(action.content.toUtf8());
        if (!file.commit()) return fail(action.file);
    }
    return true;
}

QString bundleStamp(const QString &bundleDir)
{
    const QDir bundle(bundleDir);
    QStringList entries;
    const auto add = [&entries, &bundle](const QFileInfo &info) {
        entries << QStringLiteral("%1|%2|%3").arg(bundle.relativeFilePath(info.absoluteFilePath()))
                       .arg(info.size()).arg(info.lastModified().toMSecsSinceEpoch());
    };
    add(QFileInfo(bundle.absoluteFilePath(kManifest)));
    QDirIterator it(bundle.absoluteFilePath(kCommands), QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        add(it.fileInfo());
    }
    entries.sort();
    return QString::fromLatin1(
        QCryptographicHash::hash(entries.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1).toHex());
}

} // namespace kai::core
