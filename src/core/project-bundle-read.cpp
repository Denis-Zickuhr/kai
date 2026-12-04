#include "core/models.h"
#include "core/collection-csv.h"
#include "core/project-bundle-read.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include "core/yaml-bridge.h"
#include "utils/translation-manager.h"

namespace kai::core {

namespace {

constexpr qint64 kMaxYamlBytes = 2 * 1024 * 1024;
constexpr int kMaxDepth = 16;
const QString kFolderFile = QStringLiteral("_folder.yml");

class BundleReader {
public:
    explicit BundleReader(const QString &bundleDir) : m_bundle(bundleDir) {}

    BundleReadResult read();

private:
    void problem(const QString &file, const QString &key, const QString &arg = QString())
    {
        QString message = utils::tr(key);
        if (!arg.isNull()) message = message.arg(arg);
        m_result.issues << BundleIssue{file, message};
    }
    bool readYaml(const QString &relative, QJsonObject &out);
    void addCommand(QJsonObject command, const QString &file);
    // Lê o arquivo irmão de `command_file`/`body_file`, relativo ao .yml; só dentro da pasta de projeto.
    bool readSibling(const QString &yml, const QString &declared, QString &relative, QString &content);
    void scan(const QString &relativeDir, const QString &folderPath, int depth);
    void scanCollections(const QString &relativeDir, const QString &folderPath, int depth);
    void scanNotes(const QString &relativeDir, const QString &folderPath, int depth);
    bool readText(const QString &relative, QString &content);
    // Lê o CSV das entries de uma coleção; `schema` vazio é inferido do cabeçalho (key, value, text...).
    bool readCsv(const QString &relative, QJsonObject &collection);
    QStringList subDirectories(const QString &relativeDir) const;

    QDir m_bundle;
    BundleReadResult m_result;
    QJsonArray m_commands;
    QJsonArray m_folders;
    QJsonArray m_collections;
    QJsonArray m_notes;
    QHash<QString, QString> m_commandFileByKey; // "pasta\x1fnome" -> arquivo
    QSet<QString> m_manifestFolders;
};

bool BundleReader::readYaml(const QString &relative, QJsonObject &out)
{
    QFile file(m_bundle.absoluteFilePath(relative));
    if (!file.open(QIODevice::ReadOnly)) {
        problem(relative, QStringLiteral("project_bundle.error.unreadable"));
        return false;
    }
    if (file.size() > kMaxYamlBytes) {
        problem(relative, QStringLiteral("project_bundle.error.too_large"));
        return false;
    }
    bool ok = false;
    QString error;
    const QString json = yamlTextToJsonText(QString::fromUtf8(file.readAll()), &ok, &error);
    const QJsonDocument doc = ok ? QJsonDocument::fromJson(json.toUtf8()) : QJsonDocument();
    if (!ok || !doc.isObject()) {
        problem(relative, QStringLiteral("project_bundle.error.parse"), error.isNull() ? QStringLiteral("") : error);
        return false;
    }
    out = doc.object();
    m_result.files << relative;
    return true;
}

bool BundleReader::readSibling(const QString &yml, const QString &declared, QString &relative, QString &content)
{
    const QString base = QFileInfo(yml).path();
    relative = QDir::cleanPath(base == QLatin1String(".") ? declared : base + QLatin1Char('/') + declared);
    const QString bundleReal = QFileInfo(m_bundle.absolutePath()).canonicalFilePath();
    const QFileInfo info(m_bundle.absoluteFilePath(relative));
    if (QDir::isAbsolutePath(declared) || relative.startsWith(QLatin1String("..")) || info.isSymLink()
        || (info.exists() && !info.canonicalFilePath().startsWith(bundleReal + QLatin1Char('/')))) {
        problem(yml, QStringLiteral("project_bundle.error.sibling_outside"), declared);
        return false;
    }
    QFile file(info.filePath());
    if (!info.isFile() || file.size() > kMaxYamlBytes || !file.open(QIODevice::ReadOnly)) {
        problem(yml, QStringLiteral("project_bundle.error.sibling_unreadable"), declared);
        return false;
    }
    content = QString::fromUtf8(file.readAll());
    content.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    if (!m_result.files.contains(relative)) m_result.files << relative;
    return true;
}

void BundleReader::addCommand(QJsonObject command, const QString &file)
{
    const QString name = command.value(QStringLiteral("name")).toString();
    const QString key = command.value(QStringLiteral("folder")).toString() + QChar(0x1f) + name;
    const auto previous = m_commandFileByKey.constFind(key);
    // Dentro do mesmo arquivo quem acusa nome repetido é o validador, como no kai.yml solto.
    if (!name.isEmpty() && previous != m_commandFileByKey.constEnd() && previous.value() != file) {
        problem(file, QStringLiteral("project_bundle.error.duplicate_command"),
                QStringLiteral("%1 (%2)").arg(name, previous.value()));
        return;
    }
    const QString commandFile = command.take(QStringLiteral("command_file")).toString();
    if (!commandFile.isEmpty()) {
        QString relative, content;
        if (command.contains(QStringLiteral("command"))) {
            problem(file, QStringLiteral("project_bundle.error.both_command"), name);
            return;
        }
        if (!readSibling(file, commandFile, relative, content)) return;
        command.insert(QStringLiteral("command"), content);
        m_result.commandFileSiblings.insert(key, relative);
    }
    QJsonObject http = command.value(QStringLiteral("http_config")).toObject();
    // No corpo do tipo "file", body_file já é o arquivo que vai como bytes: fica como está.
    if (!http.value(QStringLiteral("body_file")).toString().isEmpty()
        && http.value(QStringLiteral("body_type")).toString() != QLatin1String("file")) {
        QString relative, content;
        if (http.contains(QStringLiteral("body"))) {
            problem(file, QStringLiteral("project_bundle.error.both_body"), name);
            return;
        }
        if (!readSibling(file, http.take(QStringLiteral("body_file")).toString(), relative, content)) return;
        http.insert(QStringLiteral("body"), content);
        command.insert(QStringLiteral("http_config"), http);
        m_result.bodyFileSiblings.insert(key, relative);
    }
    m_commandFileByKey.insert(key, file);
    m_commands.append(command);
    m_result.commandFiles << file;
}

void BundleReader::scan(const QString &relativeDir, const QString &folderPath, int depth)
{
    const QDir dir(m_bundle.absoluteFilePath(relativeDir));
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &info : files) {
        if (!info.fileName().endsWith(QLatin1String(".yml"), Qt::CaseInsensitive)
            || info.fileName().startsWith(QLatin1Char('.'))) {
            continue; // scripts, dados e arquivos ocultos não são comandos
        }
        const QString relative = relativeDir + QLatin1Char('/') + info.fileName();
        QJsonObject doc;
        if (!readYaml(relative, doc)) {
            continue;
        }
        if (info.fileName() == kFolderFile) {
            if (folderPath.isEmpty()) {
                problem(relative, QStringLiteral("project_bundle.error.folder_file_at_root"));
                continue;
            }
            if (m_manifestFolders.contains(folderPath)) {
                problem(relative, QStringLiteral("project_bundle.error.folder_twice"), folderPath);
                continue;
            }
            doc.insert(QStringLiteral("path"), folderPath);
            m_folders.append(doc);
            continue;
        }
        QJsonArray commands;
        if (doc.value(QStringLiteral("commands")).isArray()) {
            commands = doc.value(QStringLiteral("commands")).toArray();
        } else if (doc.contains(QStringLiteral("name"))) {
            commands.append(doc);
        } else {
            problem(relative, QStringLiteral("project_bundle.error.not_a_command"));
            continue;
        }
        for (const QJsonValue &value : std::as_const(commands)) {
            QJsonObject command = value.toObject();
            if (command.contains(QStringLiteral("folder"))) {
                problem(relative, QStringLiteral("project_bundle.error.folder_key"));
                continue;
            }
            if (!folderPath.isEmpty()) {
                command.insert(QStringLiteral("folder"), folderPath);
            }
            addCommand(command, relative);
        }
    }
    if (depth >= kMaxDepth) {
        return;
    }
    const QFileInfoList dirs =
        dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &child : dirs) {
        if (child.fileName().startsWith(QLatin1Char('.'))) {
            continue;
        }
        scan(relativeDir + QLatin1Char('/') + child.fileName(),
             folderPath.isEmpty() ? child.fileName() : folderPath + QLatin1Char('/') + child.fileName(), depth + 1);
    }
}

QStringList BundleReader::subDirectories(const QString &relativeDir) const
{
    QStringList out;
    const QFileInfoList dirs = QDir(m_bundle.absoluteFilePath(relativeDir))
                                   .entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks,
                                                  QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &child : dirs) {
        if (!child.fileName().startsWith(QLatin1Char('.'))) out << child.fileName();
    }
    return out;
}

bool BundleReader::readText(const QString &relative, QString &content)
{
    QFile file(m_bundle.absoluteFilePath(relative));
    if (file.size() > kMaxYamlBytes || !file.open(QIODevice::ReadOnly)) {
        problem(relative, QStringLiteral("project_bundle.error.unreadable"));
        return false;
    }
    content = QString::fromUtf8(file.readAll());
    content.replace(QLatin1String("\r\n"), QLatin1String("\n"));
    if (!m_result.files.contains(relative)) m_result.files << relative;
    return true;
}

bool BundleReader::readCsv(const QString &relative, QJsonObject &collection)
{
    QString text;
    if (!readText(relative, text)) return false;
    if (text.startsWith(QChar(0xFEFF))) text.remove(0, 1);
    QVector<QStringList> rows = parseDelimited(text, QLatin1Char(','));
    const QStringList header = rows.isEmpty() ? QStringList() : rows.takeFirst();
    QJsonArray schema = collection.value(QStringLiteral("schema")).toArray();
    if (schema.isEmpty()) {
        for (int i = 0; i < header.size(); ++i) {
            const QString type = i == 0 ? QStringLiteral("key") : i == 1 ? QStringLiteral("value") : QStringLiteral("text");
            schema.append(QJsonObject{{QStringLiteral("name"), header.at(i).trimmed()}, {QStringLiteral("type"), type}});
        }
        collection.insert(QStringLiteral("schema"), schema);
    }
    QStringList names;
    for (const QString &column : header) {
        QString name = column.trimmed();
        for (const QJsonValue &field : std::as_const(schema)) {
            const QJsonObject f = field.toObject();
            if (name.compare(f.value(QStringLiteral("label")).toString(), Qt::CaseInsensitive) == 0) {
                name = f.value(QStringLiteral("name")).toString();
            }
        }
        names << name;
    }
    QJsonArray entries;
    for (const QStringList &row : std::as_const(rows)) {
        QJsonObject values;
        for (int i = 0; i < row.size() && i < names.size(); ++i) {
            if (!row.at(i).isEmpty()) values.insert(names.at(i), row.at(i));
        }
        entries.append(QJsonObject{{QStringLiteral("values"), values}});
    }
    collection.insert(QStringLiteral("entries"), entries);
    return true;
}

void BundleReader::scanCollections(const QString &relativeDir, const QString &folderPath, int depth)
{
    const QDir dir(m_bundle.absoluteFilePath(relativeDir));
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    QSet<QString> usedCsv;
    const auto add = [this, &folderPath](QJsonObject collection, const QString &file, const QString &csv) {
        collection.insert(QStringLiteral("local"), false);
        if (!folderPath.isEmpty()) collection.insert(QStringLiteral("folder"), folderPath);
        const QString key = folderPath + QChar(0x1f) + collection.value(QStringLiteral("name")).toString();
        if (m_result.collectionFiles.contains(key)) {
            problem(file, QStringLiteral("project_bundle.error.duplicate_command"),
                    collection.value(QStringLiteral("name")).toString());
            return;
        }
        m_result.collectionFiles.insert(key, file);
        if (!csv.isEmpty()) m_result.collectionCsvFiles.insert(key, csv);
        m_collections.append(collection);
    };
    for (const QFileInfo &info : files) {
        if (!info.fileName().endsWith(QLatin1String(".yml"), Qt::CaseInsensitive)) continue;
        const QString relative = relativeDir + QLatin1Char('/') + info.fileName();
        QJsonObject collection;
        if (!readYaml(relative, collection)) continue;
        if (!collection.contains(QStringLiteral("name"))) {
            collection.insert(QStringLiteral("name"), info.completeBaseName());
        }
        QString csv = collection.take(QStringLiteral("entries_file")).toString();
        if (!csv.isEmpty()) {
            const QString sibling = QDir::cleanPath(relativeDir + QLatin1Char('/') + csv);
            if (!sibling.startsWith(QStringLiteral("collections/")) || QFileInfo(m_bundle.absoluteFilePath(sibling)).isSymLink()) {
                problem(relative, QStringLiteral("project_bundle.error.sibling_outside"), csv);
                continue;
            }
            if (!readCsv(sibling, collection)) continue;
            usedCsv.insert(sibling);
            csv = sibling;
        }
        add(collection, relative, csv);
    }
    for (const QFileInfo &info : files) {
        const QString relative = relativeDir + QLatin1Char('/') + info.fileName();
        if (!info.fileName().endsWith(QLatin1String(".csv"), Qt::CaseInsensitive) || usedCsv.contains(relative)) continue;
        QJsonObject collection{{QStringLiteral("name"), info.completeBaseName()}};
        if (readCsv(relative, collection)) add(collection, relative, relative);
    }
    if (depth >= kMaxDepth) return;
    for (const QString &child : subDirectories(relativeDir)) {
        scanCollections(relativeDir + QLatin1Char('/') + child,
                        folderPath.isEmpty() ? child : folderPath + QLatin1Char('/') + child, depth + 1);
    }
}

void BundleReader::scanNotes(const QString &relativeDir, const QString &folderPath, int depth)
{
    const QDir dir(m_bundle.absoluteFilePath(relativeDir));
    QJsonObject meta; // _notes.yml: {"nome.md": {icon, order, hidden}}
    const QString metaFile = relativeDir + QStringLiteral("/_notes.yml");
    if (QFileInfo::exists(m_bundle.absoluteFilePath(metaFile))) readYaml(metaFile, meta);
    static const QStringList extensions{QStringLiteral("md"), QStringLiteral("txt"), QStringLiteral("json"),
                                        QStringLiteral("yml"), QStringLiteral("xml")};
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::NoSymLinks, QDir::Name | QDir::IgnoreCase);
    for (const QFileInfo &info : files) {
        if (info.fileName() == QLatin1String("_notes.yml") || info.fileName().startsWith(QLatin1Char('.'))
            || !extensions.contains(info.suffix().toLower())) {
            continue;
        }
        const QString relative = relativeDir + QLatin1Char('/') + info.fileName();
        QString content;
        if (!readText(relative, content)) continue;
        QJsonObject note{{QStringLiteral("name"), info.completeBaseName()},
                         {QStringLiteral("type"), Note::typeForExtension(info.suffix().toLower())},
                         {QStringLiteral("content"), content},
                         {QStringLiteral("local"), false}};
        const QJsonObject extra = meta.value(info.fileName()).toObject();
        for (const char *key : {"icon", "order", "hidden"}) {
            if (extra.contains(QLatin1String(key))) note.insert(QLatin1String(key), extra.value(QLatin1String(key)));
        }
        if (!folderPath.isEmpty()) note.insert(QStringLiteral("folder"), folderPath);
        const QString key = folderPath + QChar(0x1f) + info.completeBaseName();
        if (m_result.noteFiles.contains(key)) {
            problem(relative, QStringLiteral("project_bundle.error.duplicate_command"), info.completeBaseName());
            continue;
        }
        m_result.noteFiles.insert(key, relative);
        m_notes.append(note);
    }
    if (depth >= kMaxDepth) return;
    for (const QString &child : subDirectories(relativeDir)) {
        scanNotes(relativeDir + QLatin1Char('/') + child,
                  folderPath.isEmpty() ? child : folderPath + QLatin1Char('/') + child, depth + 1);
    }
}

BundleReadResult BundleReader::read()
{
    const QString manifest = QStringLiteral("kai.yml");
    QJsonObject root;
    if (!readYaml(manifest, root)) {
        return m_result;
    }
    for (const QJsonValue &value : root.value(QStringLiteral("folders")).toArray()) {
        const QJsonObject folder = value.toObject();
        m_manifestFolders.insert(folder.value(QStringLiteral("path")).toString());
        m_folders.append(folder);
    }
    for (const QJsonValue &value : root.value(QStringLiteral("commands")).toArray()) {
        addCommand(value.toObject(), manifest);
    }
    if (QFileInfo(m_bundle.absoluteFilePath(QStringLiteral("commands"))).isDir()
        && !QFileInfo(m_bundle.absoluteFilePath(QStringLiteral("commands"))).isSymLink()) {
        scan(QStringLiteral("commands"), QString(), 0);
    }
    // Coleções do manifesto também são do projeto.
    for (const QJsonValue &value : root.value(QStringLiteral("collections")).toArray()) {
        QJsonObject collection = value.toObject();
        collection.insert(QStringLiteral("local"), false);
        m_collections.append(collection);
    }
    for (const QJsonValue &value : root.value(QStringLiteral("notes")).toArray()) {
        m_notes.append(value);
    }
    const auto realDir = [this](const char *name) {
        const QFileInfo info(m_bundle.absoluteFilePath(QLatin1String(name)));
        return info.isDir() && !info.isSymLink();
    };
    if (realDir("collections")) scanCollections(QStringLiteral("collections"), QString(), 0);
    if (realDir("notes")) scanNotes(QStringLiteral("notes"), QString(), 0);
    if (!m_collections.isEmpty()) {
        root.insert(QStringLiteral("collections"), m_collections);
    }
    if (!m_notes.isEmpty()) {
        root.insert(QStringLiteral("notes"), m_notes);
    }
    if (!m_commands.isEmpty()) {
        root.insert(QStringLiteral("commands"), m_commands);
    }
    if (!m_folders.isEmpty()) {
        root.insert(QStringLiteral("folders"), m_folders);
    }
    // Chaves que descrevem o LAYOUT, não o projeto.
    for (const char *key : {"format", "root", "layout"}) {
        root.remove(QLatin1String(key));
    }
    m_result.root = root;
    m_result.ok = m_result.issues.isEmpty();
    return m_result;
}

} // namespace

QString BundleReadResult::errorText() const
{
    QStringList lines;
    for (const BundleIssue &issue : issues) {
        lines << QStringLiteral("%1: %2").arg(issue.file, issue.message);
    }
    return lines.join(QLatin1Char('\n'));
}

BundleReadResult readBundle(const ProjectLocation &location)
{
    return BundleReader(location.bundleDir).read();
}

} // namespace kai::core
