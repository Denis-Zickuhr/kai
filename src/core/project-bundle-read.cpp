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

    QDir m_bundle;
    BundleReadResult m_result;
    QJsonArray m_commands;
    QJsonArray m_folders;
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
