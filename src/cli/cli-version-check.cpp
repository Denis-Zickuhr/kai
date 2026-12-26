#include "cli/cli-version-check.h"

#include <QEventLoop>
#include <QJsonDocument>
#include <QJsonObject>

#include <cstdio>

#include "core/config-manager.h"
#include "core/update-model.h"
#include "core/update-state.h"
#include "utils/translation-manager.h"
#include "kai-build-version.h"

namespace kai::cli {

int checkAndPrintVersion(const engine::UpdateChecker::Options &options, const engine::UpdateCheckRequest &request,
                         bool json, QString *out)
{
    engine::UpdateChecker checker(options);
    QEventLoop loop;
    engine::UpdateCheckResult result;
    QString error;
    QObject::connect(&checker, &engine::UpdateChecker::finished, &loop, [&](const engine::UpdateCheckResult &r) {
        result = r;
        loop.quit();
    });
    QObject::connect(&checker, &engine::UpdateChecker::failed, &loop, [&](const QString &code) {
        error = code;
        loop.quit();
    });
    checker.check(request);
    loop.exec();

    if (json) {
        QJsonObject o{{QStringLiteral("current"), request.currentVersion}};
        if (!error.isEmpty()) {
            o.insert(QStringLiteral("error"), error);
        } else {
            o.insert(QStringLiteral("update_available"), result.available);
            if (result.available) {
                o.insert(QStringLiteral("latest"), result.release.version);
                o.insert(QStringLiteral("url"), result.release.pageUrl.toString());
            }
        }
        *out = QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
    } else if (!error.isEmpty()) {
        *out = utils::tr(QStringLiteral("updates.error.") + error);
    } else if (result.available) {
        *out = utils::tr(QStringLiteral("cli.version_check.available"))
                   .arg(result.release.version, request.currentVersion, result.release.pageUrl.toString());
    } else {
        *out = utils::tr(QStringLiteral("updates.up_to_date")).arg(request.currentVersion);
    }
    if (!error.isEmpty()) return kVersionCheckError;
    return result.available ? kVersionAvailable : kVersionUpToDate;
}

int runVersionCheck(const QStringList &args)
{
    bool check = false;
    bool json = false;
    bool unknown = false;
    for (const QString &arg : args.mid(2)) {
        if (arg == QLatin1String("--check")) check = true;
        else if (arg == QLatin1String("--json")) json = true;
        else unknown = true;
    }
    if (!check || unknown) {
        std::fprintf(stderr, "%s\n", qUtf8Printable(utils::tr(QStringLiteral("cli.version_check.usage"))));
        return kVersionCheckError;
    }
    core::ConfigManager config;
    const QString version = QStringLiteral(KAI_VERSION_STRING);
    engine::UpdateCheckRequest request;
    request.currentVersion = version;
    request.includeBetas = config.loadSettings().updates.includeBetas.value_or(core::defaultIncludeBetas(version));
    // Sem "pular esta versão": num script, a resposta é sempre a verdade sobre o que está publicado.
    QString out;
    const int code = checkAndPrintVersion(
        engine::UpdateChecker::defaultOptions(core::updateCachePath(config.configDirPath()), version), request, json,
        &out);
    std::fprintf(code == kVersionCheckError && !json ? stderr : stdout, "%s\n", qUtf8Printable(out));
    return code;
}

} // namespace kai::cli
