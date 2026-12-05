#include "core/yaml-bridge.h"
#include "core/bundle-export.h"
#include "cli/cli-init.h"
#include "utils/console-context.h"

#include "core/project-location.h"
#include "core/cli-reserved-verbs.h"
#include "core/models.h"
#include "ui/features/collections/project-detection-strategy.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>

namespace kai::cli {

namespace {

constexpr int kMaxSlugLength = 32;

QString yamlQuoted(const QString &value)
{
    const QByteArray arr = QJsonDocument(QJsonArray{value}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(arr.mid(1, arr.size() - 2));
}

struct InitCommand {
    QString name;
    QString cliPath;
    QString command;
    bool background = false;
};

struct InitGroup {
    QString name;
    QString cliPath;
    QVector<InitCommand> commands;
};

// Único entre os irmãos e nunca um verbo reservado do kai na raiz.
QString uniqueSlug(const QString &base, QSet<QString> &taken, bool atRoot)
{
    QString slug = base.isEmpty() ? QStringLiteral("cmd") : base;
    if (atRoot && core::reservedCliVerbs().contains(slug)) {
        slug += QStringLiteral("-cmd");
    }
    QString candidate = slug;
    for (int n = 2; taken.contains(candidate); ++n) {
        candidate = QStringLiteral("%1-%2").arg(slug).arg(n);
    }
    taken.insert(candidate);
    return candidate;
}

QVector<InitGroup> detectGroups(const QDir &dir)
{
    QVector<InitGroup> groups;
    QSet<QString> rootSlugs;
    for (const auto &strategy : ui::allDetectionStrategies()) {
        if (!strategy->appliesTo(dir)) {
            continue;
        }
        const QVector<ui::DetectedCommand> detected = strategy->detect(dir);
        if (detected.isEmpty()) {
            continue;
        }
        InitGroup group;
        group.name = strategy->name();
        group.cliPath = uniqueSlug(cliSlug(group.name), rootSlugs, /*atRoot=*/true);
        QSet<QString> commandSlugs;
        for (const ui::DetectedCommand &d : detected) {
            group.commands << InitCommand{d.command.name,
                                          uniqueSlug(cliSlug(d.command.name), commandSlugs, false),
                                          d.command.command, d.command.isBackground};
        }
        groups << group;
    }
    return groups;
}

QString yamlManifest(const QString &projectName, const QVector<InitGroup> &groups)
{
    QString out = QStringLiteral("project_name: %1\n").arg(yamlQuoted(projectName));
    if (groups.isEmpty()) {
        out += QStringLiteral(
            "\ncommands:\n"
            "  - name: Hello\n"
            "    cli_path: hello\n"
            "    description: Example command - edit or replace it.\n"
            "    type: command\n"
            "    command: echo \"Hello from Kai\"\n");
        return out;
    }
    out += QStringLiteral("\nfolders:\n");
    for (const InitGroup &g : groups) {
        out += QStringLiteral("  - path: %1\n    cli_path: %2\n    cli_description: %3\n")
                   .arg(yamlQuoted(g.name), g.cliPath, yamlQuoted(g.name));
    }
    out += QStringLiteral("\ncommands:\n");
    for (const InitGroup &g : groups) {
        out += QStringLiteral("  # --- %1 ---\n").arg(g.name);
        for (const InitCommand &c : g.commands) {
            out += QStringLiteral("  - name: %1\n    folder: %2\n    cli_path: %3\n    type: command\n    command: %4\n")
                       .arg(yamlQuoted(c.name), yamlQuoted(g.name), c.cliPath, yamlQuoted(c.command));
            if (c.background) {
                out += QStringLiteral("    is_background: true\n");
            }
        }
    }
    return out;
}

} // namespace

QString cliSlug(const QString &text)
{
    // Sem acentos: decompõe (NFD) e descarta as marcas combinantes.
    QString ascii;
    for (const QChar c : text.normalized(QString::NormalizationForm_D)) {
        if (c.category() != QChar::Mark_NonSpacing) {
            ascii += c;
        }
    }
    static const QRegularExpression nonAlnum(QStringLiteral("[^a-z0-9]+"));
    QString slug = ascii.toLower().replace(nonAlnum, QStringLiteral("-"));
    slug = slug.mid(0, kMaxSlugLength);
    while (slug.startsWith(QLatin1Char('-'))) {
        slug.remove(0, 1);
    }
    while (slug.endsWith(QLatin1Char('-'))) {
        slug.chop(1);
    }
    return slug;
}

InitManifest buildInitManifest(const QString &directory)
{
    const QDir dir(directory);
    const QVector<InitGroup> groups = detectGroups(dir);
    const QString projectName = QFileInfo(dir.absolutePath()).fileName();
    InitManifest manifest;
    manifest.text = yamlManifest(projectName, groups);
    for (const InitGroup &g : groups) {
        manifest.ecosystems << g.name;
        manifest.commandCount += g.commands.size();
    }
    if (groups.isEmpty()) {
        manifest.commandCount = 1;
    }
    return manifest;
}

int runConvertVerb(const QStringList &args)
{
    QTextStream &out = kai::utils::cliOut();
    QTextStream &err = kai::utils::cliErr();
    QStringList positional = args.mid(2);
    const bool bundle = positional.removeAll(QStringLiteral("--bundle")) > 0;
    const bool keep = positional.removeAll(QStringLiteral("--keep")) > 0;
    if (!bundle || positional.size() > 1 || (!positional.isEmpty() && positional.first().startsWith(QLatin1Char('-')))) {
        err << utils::tr(QStringLiteral("cli.usage.convert")).trimmed() << "\n";
        err.flush();
        return 2;
    }
    const QDir dir(QDir::current().absoluteFilePath(positional.isEmpty() ? QStringLiteral(".") : positional.first()));
    const QString manifest = dir.absoluteFilePath(QStringLiteral("kai.yml"));
    QFile file(manifest);
    bool ok = false;
    QJsonObject root;
    if (file.open(QIODevice::ReadOnly)) {
        const QString json = core::yamlTextToJsonText(QString::fromUtf8(file.readAll()), &ok, nullptr);
        root = QJsonDocument::fromJson(json.toUtf8()).object();
        file.close();
    }
    if (!ok || root.isEmpty()) {
        err << utils::tr(QStringLiteral("bundle.convert.no_file")).arg(dir.absolutePath()) << "\n";
        err.flush();
        return 1;
    }
    const QString name = dir.dirName() + QStringLiteral(".kai");
    QString error;
    if (!core::createBundle(dir.absoluteFilePath(name), root, QStringLiteral(".."), true, &error)) {
        err << utils::tr(QStringLiteral("bundle.failed")).arg(error) << "\n";
        err.flush();
        return 1;
    }
    if (!keep) {
        QFile::remove(manifest + QStringLiteral(".bak"));
        QFile::rename(manifest, manifest + QStringLiteral(".bak"));
    }
    out << utils::tr(QStringLiteral("bundle.done")).arg(name) << "\n";
    out.flush();
    return 0;
}

int runInitVerb(const QStringList &args)
{
    QTextStream &out = kai::utils::cliOut();
    QTextStream &err = kai::utils::cliErr();
    const bool force = args.contains(QStringLiteral("--force"));
    const QDir dir(QDir::currentPath());

    if (!force) {
        if (const auto existing = core::locateProject(dir.absolutePath()); existing && existing->isBundle()) {
            err << utils::tr(QStringLiteral("cli.init.exists")).arg(QDir(existing->bundleDir).dirName()) << "\n";
            return 1;
        }
        if (dir.exists(QStringLiteral("kai.yml"))) {
            err << utils::tr(QStringLiteral("cli.init.exists")).arg(QStringLiteral("kai.yml")) << "\n";
            return 1;
        }
    }

    const InitManifest manifest = buildInitManifest(dir.absolutePath());
    // --bundle: a mesma coisa dentro de uma pasta de projeto, com a raiz no diretório atual (root "..").
    const bool bundle = args.contains(QStringLiteral("--bundle"));
    const QString bundleName = dir.dirName() + QStringLiteral(".kai");
    if (bundle && !dir.mkpath(bundleName)) {
        err << utils::tr(QStringLiteral("cli.init.write_failed")).arg(bundleName, QString()) << "\n";
        return 1;
    }
    const QString fileName = bundle ? bundleName + QStringLiteral("/kai.yml") : QStringLiteral("kai.yml");
    QFile file(dir.filePath(fileName));
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        err << utils::tr(QStringLiteral("cli.init.write_failed")).arg(fileName, file.errorString()) << "\n";
        return 1;
    }
    file.write((bundle ? QStringLiteral("format: 2\nroot: \"..\"\n") + manifest.text : manifest.text).toUtf8());
    file.close();

    if (manifest.ecosystems.isEmpty()) {
        out << utils::tr(QStringLiteral("cli.init.created_example")).arg(fileName) << "\n";
    } else {
        out << utils::tr(QStringLiteral("cli.init.created"))
                   .arg(fileName).arg(manifest.commandCount).arg(manifest.ecosystems.join(QStringLiteral(", ")))
            << "\n";
    }
    return 0;
}

} // namespace kai::cli
