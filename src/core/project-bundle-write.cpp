#include "core/collection-csv.h"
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
    QSet<QString> manifestNotes;
    QSet<QString> manifestCollections;
    QHash<QString, QString> collectionFile;
    QHash<QString, QString> collectionCsv;
    QHash<QString, QString> noteFile;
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
    void planNotes();
    void planCollections();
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
    QJsonArray m_manifestNotes;       // o que não vira arquivo (nome que não serve) ou já morava no manifesto
    QJsonArray m_manifestCollections;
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

// "notes/<pasta>" ou "collections/<pasta>"; vazio se o nome da pasta não serve de diretório.
QString itemDir(const char *top, const QString &folderPath)
{
    QString dir = QLatin1String(top);
    if (folderPath.isEmpty()) return dir;
    for (const QString &segment : folderPath.split(QLatin1Char('/'))) {
        if (!usableDirName(segment)) return QString();
    }
    return dir + QLatin1Char('/') + folderPath;
}

QHash<QString, QJsonObject> itemsByKey(const QJsonObject &root, const char *key)
{
    QHash<QString, QJsonObject> out;
    for (const QJsonValue &value : root.value(QLatin1String(key)).toArray()) {
        out.insert(keyOf(value.toObject()), value.toObject());
    }
    return out;
}

void Planner::planNotes()
{
    const QHash<QString, QJsonObject> baseline = itemsByKey(m_baseline, "notes");
    QMap<QString, QJsonObject> meta; // diretório -> _notes.yml
    QSet<QString> metaChanged;
    for (const QJsonValue &value : m_export.value(QStringLiteral("notes")).toArray()) {
        const QJsonObject note = value.toObject();
        const QString key = keyOf(note);
        QString file = m_disk.noteFile.value(key);
        Note probe = Note::fromJson(note);
        if (file.isEmpty()) {
            const QString dir = itemDir("notes", note.value(QStringLiteral("folder")).toString());
            // Só vira arquivo se o nome do arquivo voltar a dar o mesmo nome de nota.
            const QString fileName = noteFileName(probe);
            if (dir.isEmpty() || QFileInfo(fileName).completeBaseName() != probe.name
                || m_disk.manifestNotes.contains(key)
                || m_disk.lowerPaths.contains((dir + QLatin1Char('/') + fileName).toLower())) {
                m_manifestNotes.append(note);
                continue;
            }
            file = dir + QLatin1Char('/') + fileName;
            m_disk.lowerPaths.insert(file.toLower());
        }
        putText(file, probe.content);
        const QString dir = QFileInfo(file).path();
        QJsonObject entry;
        for (const char *name : {"icon", "order", "hidden"}) {
            if (note.contains(QLatin1String(name))) entry.insert(QLatin1String(name), note.value(QLatin1String(name)));
        }
        if (!entry.isEmpty()) meta[dir].insert(QFileInfo(file).fileName(), entry);
        const QJsonObject before = baseline.value(key);
        for (const char *name : {"icon", "order", "hidden"}) {
            if (before.value(QLatin1String(name)) != note.value(QLatin1String(name))) metaChanged.insert(dir);
        }
    }
    for (const QString &dir : std::as_const(metaChanged)) {
        if (meta.value(dir).isEmpty()) continue;
        put(dir + QStringLiteral("/_notes.yml"), meta.value(dir), false);
    }
    for (auto it = meta.constBegin(); it != meta.constEnd(); ++it) {
        const QString file = it.key() + QStringLiteral("/_notes.yml");
        if (QFileInfo::exists(m_bundle.absoluteFilePath(file))) m_kept.insert(file);
        m_plan.files << file;
    }
}

void Planner::planCollections()
{
    const QHash<QString, QJsonObject> baseline = itemsByKey(m_baseline, "collections");
    for (const QJsonValue &value : m_export.value(QStringLiteral("collections")).toArray()) {
        QJsonObject collection = value.toObject();
        const QString key = keyOf(collection);
        if (m_disk.manifestCollections.contains(key)) {
            m_manifestCollections.append(collection);
            continue;
        }
        QString file = m_disk.collectionFile.value(key);
        QString csv = m_disk.collectionCsv.value(key);
        if (file.isEmpty()) {
            const QString dir = itemDir("collections", collection.value(QStringLiteral("folder")).toString());
            if (dir.isEmpty()) {
                m_manifestCollections.append(collection);
                continue;
            }
            file = freeFile(dir, fileSlug(collection.value(QStringLiteral("name")).toString()));
        }
        const bool unchanged = baseline.contains(key) && baseline.value(key) == collection;
        m_plan.files << file;
        m_kept.insert(file);
        if (!csv.isEmpty()) {
            m_kept.insert(csv);
            if (!m_plan.files.contains(csv)) m_plan.files << csv;
        }
        if (unchanged) continue;
        collection.remove(QStringLiteral("folder"));
        collection.remove(QStringLiteral("local"));
        if (!csv.isEmpty()) {
            // Um CSV sozinho que mudou ganha o .yml com o schema ao lado.
            if (file == csv) {
                file = csv.left(csv.size() - 4) + QStringLiteral(".yml");
                m_plan.files << file;
                m_kept.insert(file);
            }
            QStringList names;
            for (const QJsonValue &field : collection.value(QStringLiteral("schema")).toArray()) {
                names << field.toObject().value(QStringLiteral("name")).toString();
            }
            QVector<QStringList> rows{names};
            for (const QJsonValue &entry : collection.value(QStringLiteral("entries")).toArray()) {
                const QJsonObject values = entry.toObject().value(QStringLiteral("values")).toObject();
                QStringList row;
                for (const QString &name : std::as_const(names)) row << values.value(name).toString();
                rows << row;
            }
            putText(csv, writeDelimited(rows));
            collection.remove(QStringLiteral("entries"));
            collection.insert(QStringLiteral("entries_file"),
                              QDir(m_bundle.absoluteFilePath(QFileInfo(file).path()))
                                  .relativeFilePath(m_bundle.absoluteFilePath(csv)));
        }
        put(file, collection, false);
    }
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
    m_disk.collectionFile = read.collectionFiles;
    m_disk.collectionCsv = read.collectionCsvFiles;
    m_disk.noteFile = read.noteFiles;
    for (const QJsonValue &v : m_disk.manifest.value(QStringLiteral("notes")).toArray()) {
        m_disk.manifestNotes.insert(keyOf(v.toObject()));
    }
    for (const QJsonValue &v : m_disk.manifest.value(QStringLiteral("collections")).toArray()) {
        m_disk.manifestCollections.insert(keyOf(v.toObject()));
    }
    m_disk.bodySibling = read.bodyFileSiblings;
    for (const char *top : {"commands", "collections", "notes"}) {
        QDirIterator it(m_bundle.absoluteFilePath(QLatin1String(top)), QDir::Files | QDir::Hidden,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            m_disk.lowerPaths.insert(m_bundle.relativeFilePath(it.next()).toLower());
        }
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

    for (const char *kind : {"notes", "collections"}) {
        for (const QJsonValue &value : m_export.value(QLatin1String(kind)).toArray()) {
            QString folder = value.toObject().value(QStringLiteral("folder")).toString();
            while (!folder.isEmpty()) {
                foldersWithCommands.insert(folder);
                folder = folder.left(qMax(0, folder.lastIndexOf(QLatin1Char('/'))));
            }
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

    planNotes();
    planCollections();

    // --- manifesto ---
    QJsonObject manifest = m_export;
    manifest.remove(QStringLiteral("commands"));
    manifest.remove(QStringLiteral("folders"));
    manifest.remove(QStringLiteral("notes"));
    manifest.remove(QStringLiteral("collections"));
    if (!m_manifestNotes.isEmpty()) manifest.insert(QStringLiteral("notes"), m_manifestNotes);
    if (!m_manifestCollections.isEmpty()) manifest.insert(QStringLiteral("collections"), m_manifestCollections);
    for (const char *key : {"format", "root", "layout", "logo", "$schema"}) {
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
                                "notes", "$schema"}) {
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
    // Notas e coleções que moram no manifesto também contam.
    const auto sameInManifest = [this](const QJsonArray &items, const char *kind, const QSet<QString> &onDisk) {
        const QHash<QString, QJsonObject> before = itemsByKey(m_baseline, kind);
        bool same = items.size() == onDisk.size();
        for (const QJsonValue &v : items) {
            same = same && before.value(keyOf(v.toObject())) == v.toObject();
        }
        return same;
    };
    put(kManifest, manifest,
        sameFolders && manifestPart(m_export, now) == manifestPart(m_baseline, before)
            && sameInManifest(m_manifestNotes, "notes", m_disk.manifestNotes)
            && sameInManifest(m_manifestCollections, "collections", m_disk.manifestCollections));

    // --- órfãos: só o que o Kai leu como item e já não tem item ---
    for (const QString &file : std::as_const(m_managed)) {
        const bool itemArea = file.startsWith(kCommands + QLatin1Char('/')) || file.startsWith(QStringLiteral("notes/"))
            || file.startsWith(QStringLiteral("collections/"));
        if (m_kept.contains(file) || !itemArea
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
    for (const char *top : {"commands", "collections", "notes"}) {
        QDirIterator it(bundle.absoluteFilePath(QLatin1String(top)), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            add(it.fileInfo());
        }
    }
    entries.sort();
    return QString::fromLatin1(
        QCryptographicHash::hash(entries.join(QLatin1Char('\n')).toUtf8(), QCryptographicHash::Sha1).toHex());
}

} // namespace kai::core
