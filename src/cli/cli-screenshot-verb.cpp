#include "cli/cli-screenshot-verb.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

#if defined(Q_OS_WIN)
#include <fcntl.h>
#include <io.h>
#endif

#include "cli/app-delegate.h"
#include "core/config-manager.h"
#include "core/screenshot-history.h"
#include "utils/console-context.h"
#include "utils/translation-manager.h"

namespace kai::cli {

ScreenshotArgs parseScreenshotArgs(const QStringList &args)
{
    ScreenshotArgs out;
    const auto bad = [&out](const char *key) {
        out.error = QLatin1String(key);
        return out;
    };
    int i = 0;
    if (!args.isEmpty() && !args.first().startsWith(QLatin1Char('-'))) {
        out.kind = args.first();
        if (out.kind != QLatin1String("gui") && out.kind != QLatin1String("screen") && out.kind != QLatin1String("full")
            && out.kind != QLatin1String("last")) {
            return bad("cli.screenshot.usage");
        }
        i = 1;
    }
    const bool gui = out.kind == QLatin1String("gui");
    const bool last = out.kind == QLatin1String("last");
    for (; i < args.size(); ++i) {
        QString arg = args.at(i);
        QString inlineValue;
        const int eq = arg.indexOf(QLatin1Char('='));
        if (arg.startsWith(QStringLiteral("--")) && eq > 0) {
            inlineValue = arg.mid(eq + 1);
            arg.truncate(eq);
        }
        const auto value = [&]() -> QString {
            if (!inlineValue.isEmpty()) return inlineValue;
            return i + 1 < args.size() ? args.at(++i) : QString();
        };
        if (last) {
            if (arg != QLatin1String("--json")) return bad("cli.screenshot.usage");
            out.json = true;
        } else if (gui && (arg == QLatin1String("--current") || arg == QLatin1String("--all"))) {
            const QString mode = arg.mid(2);
            if (!out.mode.isEmpty() && out.mode != mode) return bad("cli.screenshot.usage");
            out.mode = mode;
        } else if (out.kind == QLatin1String("screen") && arg == QLatin1String("--screen")) {
            out.screen = value();
            if (out.screen.isEmpty()) return bad("cli.screenshot.usage");
        } else if (arg == QLatin1String("--delay")) {
            bool ok = false;
            out.delaySec = value().toInt(&ok);
            if (!ok || out.delaySec < 0 || out.delaySec > 300) return bad("cli.screenshot.usage");
        } else if (arg == QLatin1String("--path")) {
            out.path = value();
            if (out.path.isEmpty()) return bad("cli.screenshot.usage");
        } else if (arg == QLatin1String("-c") || arg == QLatin1String("--clipboard")) {
            out.clipboard = true;
        } else if (arg == QLatin1String("--raw")) {
            out.raw = true;
        } else if (arg == QLatin1String("--format")) {
            out.format = value().toLower();
            if (out.format != QLatin1String("png") && out.format != QLatin1String("jpg")) {
                return bad("cli.screenshot.usage");
            }
        } else {
            return bad("cli.screenshot.usage");
        }
    }
    // O stdout é o PNG: não há arquivo para o formato escolher.
    if (out.raw && out.format == QLatin1String("jpg")) return bad("cli.screenshot.usage");
    return out;
}

int runScreenshotVerb(const QStringList &args)
{
    QTextStream &out = kai::utils::cliOut();
    QTextStream &err = kai::utils::cliErr();
    const ScreenshotArgs parsed = parseScreenshotArgs(args.mid(2));
    if (!parsed.error.isEmpty()) {
        err << utils::tr(parsed.error) << "\n";
        err.flush();
        return 2;
    }
    if (parsed.kind == QLatin1String("last")) {
        const core::ConfigManager config;
        const QVector<core::ScreenshotRecord> records =
            core::loadScreenshotHistory(core::screenshotHistoryPath(config.configDirPath()));
        if (records.isEmpty()) {
            err << utils::tr(QStringLiteral("cli.screenshot.no_history")) << "\n";
            err.flush();
            return 1;
        }
        const core::ScreenshotRecord &record = records.first();
        if (parsed.json) {
            out << QString::fromUtf8(QJsonDocument(record.toJson()).toJson(QJsonDocument::Compact)) << "\n";
        } else {
            out << record.path << "\n";
        }
        out.flush();
        return 0;
    }

    QJsonObject request{{QStringLiteral("kind"), parsed.kind}, {QStringLiteral("mode"), parsed.mode},
                        {QStringLiteral("screen"), parsed.screen}, {QStringLiteral("delay"), parsed.delaySec},
                        {QStringLiteral("clipboard"), parsed.clipboard}, {QStringLiteral("raw"), parsed.raw},
                        {QStringLiteral("format"), parsed.format}};
    // O caminho é relativo ao terminal, não ao app.
    request.insert(QStringLiteral("path"),
                   parsed.path.isEmpty() ? QString() : QDir::current().absoluteFilePath(parsed.path));
    const QJsonObject message{{QStringLiteral("cmd"), QStringLiteral("screenshot")},
                              {QStringLiteral("request"), request}};
    // O interativo espera o usuário terminar.
    const int timeout = parsed.kind == QLatin1String("gui") ? 10 * 60 * 1000
                                                            : 90 * 1000 + qMax(0, parsed.delaySec) * 1000;
    const std::optional<QJsonObject> reply = requestApp(message, timeout);
    if (!reply) {
        err << utils::tr(QStringLiteral("cli.error.not_running")) << "\n";
        err.flush();
        return 3;
    }
    const int code = reply->value(QStringLiteral("code")).toInt(3);
    const QString rawPath = reply->value(QStringLiteral("raw_path")).toString();
    if (!rawPath.isEmpty()) {
        QFile file(rawPath);
        if (file.open(QIODevice::ReadOnly)) {
            const QByteArray png = file.readAll();
#if defined(Q_OS_WIN)
            _setmode(_fileno(stdout), _O_BINARY);
#endif
            std::fwrite(png.constData(), 1, static_cast<size_t>(png.size()), stdout);
            std::fflush(stdout);
            file.close();
        }
        QFile::remove(rawPath);
        return code;
    }
    (code == 0 ? out : err) << reply->value(QStringLiteral("message")).toString() << "\n";
    out.flush();
    err.flush();
    return code;
}

} // namespace kai::cli
