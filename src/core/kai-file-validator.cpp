#include "core/asset-ref.h"
#include "core/project-bundle-read.h"
#include "core/kai-file-validator.h"

#include "core/models.h"
#include "core/pipeline-model.h"
#include "core/cli-reserved-verbs.h"
#include "core/yaml-bridge.h"
#include "utils/cron-expression.h"
#include "utils/translation-manager.h"

#include <QFile>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QMap>
#include <QRegularExpression>
#include <QSet>

namespace kai::core {

bool ValidationResult::hasErrors() const
{
    for (const ValidationIssue &issue : issues) {
        if (issue.severity == ValidationSeverity::Error) {
            return true;
        }
    }
    return false;
}

int ValidationResult::errorCount() const
{
    int n = 0;
    for (const ValidationIssue &issue : issues) {
        if (issue.severity == ValidationSeverity::Error) {
            ++n;
        }
    }
    return n;
}

int ValidationResult::warningCount() const
{
    int n = 0;
    for (const ValidationIssue &issue : issues) {
        if (issue.severity == ValidationSeverity::Warning) {
            ++n;
        }
    }
    return n;
}

namespace {

void addError(ValidationResult &result, const QString &path, const QString &message)
{
    result.issues.append({ValidationSeverity::Error, path, message});
}

void addWarning(ValidationResult &result, const QString &path, const QString &message)
{
    result.issues.append({ValidationSeverity::Warning, path, message});
}

// Confere que `obj` só usa chaves de `known`; outra vira warning (provável typo), não erro, pois o
// app importa mesmo assim ignorando a chave.
void warnUnknownKeys(ValidationResult &result, const QJsonObject &obj, const QString &path,
                     const QSet<QString> &known)
{
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (!known.contains(it.key())) {
            addWarning(result, path,
                utils::tr(QStringLiteral("validate.warning.unknown_key")).arg(it.key()));
        }
    }
}

bool requireString(ValidationResult &result, const QJsonObject &obj, const QString &path,
                    const QString &field, bool required, QString *out = nullptr)
{
    const QJsonValue v = obj.value(field);
    if (v.isUndefined() || v.isNull()) {
        if (required) {
            addError(result, path,
                utils::tr(QStringLiteral("validate.error.missing_field")).arg(field));
            return false;
        }
        return true;
    }
    if (!v.isString()) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(field, QStringLiteral("string")));
        return false;
    }
    if (out) {
        *out = v.toString();
    }
    if (required && v.toString().trimmed().isEmpty()) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.missing_field")).arg(field));
        return false;
    }
    return true;
}

// working_dir: texto = diretório próprio, null = nenhum (corta a herança),
// ausente = herda. Qualquer outro tipo seria lido como "herdar" em silêncio.
void requireWorkingDir(ValidationResult &result, const QJsonObject &obj, const QString &path)
{
    const QJsonValue v = obj.value(QStringLiteral("working_dir"));
    if (!v.isUndefined() && !v.isNull() && !v.isString()) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("working_dir"), QStringLiteral("string / null")));
    }
}

void requireEnum(ValidationResult &result, const QJsonObject &obj, const QString &path,
                  const QString &field, const QStringList &allowed)
{
    const QJsonValue v = obj.value(field);
    if (v.isUndefined() || v.isNull() || !v.isString()) {
        return; // ausência/tipo já reportados por requireString, se aplicável
    }
    if (!allowed.contains(v.toString())) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.invalid_enum"))
                .arg(field, v.toString(), allowed.join(QStringLiteral(", "))));
    }
}

const QSet<QString> &parameterKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("label"), QStringLiteral("type"),
        QStringLiteral("default"), QStringLiteral("options"), QStringLiteral("multi_select"),
        QStringLiteral("options_script"),
        QStringLiteral("collection"), QStringLiteral("collection_display_field"),
        QStringLiteral("initial_dir") /* antigo: aceito e ignorado */, QStringLiteral("pick_mode"),
        QStringLiteral("file_path_format"), QStringLiteral("optional"), QStringLiteral("required"),
        QStringLiteral("description"),
        QStringLiteral("date_mode"), QStringLiteral("date_range"),
        QStringLiteral("date_format"), QStringLiteral("date_format_custom"),
        QStringLiteral("group"), QStringLiteral("step"),
        QStringLiteral("columns"), QStringLiteral("row_template"), QStringLiteral("row_separator"),
    };
    return keys;
}

const QSet<QString> &gridColumnKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("label"), QStringLiteral("type"), QStringLiteral("default"),
        QStringLiteral("options"), QStringLiteral("date_mode"),
    };
    return keys;
}

// Onde o Kai lê TEXTO (env_vars, default/options de parâmetro, valor de header, valor de entrada de
// coleção), um número ou true/false sem aspas é lido como texto VAZIO — erro silencioso típico de YAML.
void requireTextValue(ValidationResult &result, const QString &path, const QString &field, const QJsonValue &value)
{
    if (value.isUndefined() || value.isNull() || value.isString()) {
        return;
    }
    addError(result, path,
        utils::tr(QStringLiteral("validate.error.not_text")).arg(field));
}

void requireBool(ValidationResult &result, const QJsonObject &obj, const QString &path, const QString &field)
{
    const QJsonValue v = obj.value(field);
    if (!v.isUndefined() && !v.isNull() && !v.isBool()) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(field, QStringLiteral("boolean (true/false, no quotes)")));
    }
}

void requireNumber(ValidationResult &result, const QJsonObject &obj, const QString &path, const QString &field)
{
    const QJsonValue v = obj.value(field);
    if (!v.isUndefined() && !v.isNull() && !v.isDouble()) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(field, QStringLiteral("number (no quotes)")));
    }
}

void validateParameter(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("(item)"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    warnUnknownKeys(result, obj, path, parameterKeys());
    requireString(result, obj, path, QStringLiteral("name"), true);
    requireString(result, obj, path, QStringLiteral("type"), true);
    requireEnum(result, obj, path, QStringLiteral("type"),
        {QStringLiteral("text"), QStringLiteral("number"), QStringLiteral("bool"),
         QStringLiteral("select"), QStringLiteral("file"), QStringLiteral("textarea"),
         QStringLiteral("json"), QStringLiteral("date"), QStringLiteral("time"), QStringLiteral("grid")});
    requireEnum(result, obj, path, QStringLiteral("pick_mode"),
        {QStringLiteral("file"), QStringLiteral("folder"), QStringLiteral("both")});
    requireEnum(result, obj, path, QStringLiteral("file_path_format"),
        {QStringLiteral("native"), QStringLiteral("posix"), QStringLiteral("windows")});
    requireEnum(result, obj, path, QStringLiteral("date_mode"),
        {QStringLiteral("date"), QStringLiteral("time"), QStringLiteral("datetime")});
    requireEnum(result, obj, path, QStringLiteral("date_format"),
        {QStringLiteral("iso_date"), QStringLiteral("iso_datetime"), QStringLiteral("br_date"),
         QStringLiteral("us_date"), QStringLiteral("time_24h"), QStringLiteral("time_24h_short"),
         QStringLiteral("unix_seconds"), QStringLiteral("unix_millis"), QStringLiteral("custom")});

    // O valor padrão aceita texto ou true/false (parâmetro bool); as opções são sempre texto.
    const QJsonValue def = obj.value(QStringLiteral("default"));
    if (!def.isUndefined() && !def.isNull() && !def.isString() && !def.isBool()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.not_text")).arg(QStringLiteral("default")));
    }
    requireTextValue(result, path, QStringLiteral("options_script"), obj.value(QStringLiteral("options_script")));
    const QJsonValue options = obj.value(QStringLiteral("options"));
    if (options.isArray()) {
        for (const QJsonValue &option : options.toArray()) {
            if (!option.isString()) {
                addError(result, path, utils::tr(QStringLiteral("validate.error.not_text")).arg(QStringLiteral("options")));
                break;
            }
        }
    }
    for (const QString &flag : {QStringLiteral("multi_select"), QStringLiteral("optional"), QStringLiteral("required"),
                                QStringLiteral("date_range")}) {
        requireBool(result, obj, path, flag);
    }
    requireTextValue(result, path, QStringLiteral("row_template"), obj.value(QStringLiteral("row_template")));
    requireTextValue(result, path, QStringLiteral("row_separator"), obj.value(QStringLiteral("row_separator")));

    const QJsonValue columns = obj.value(QStringLiteral("columns"));
    if (obj.value(QStringLiteral("type")).toString() == QStringLiteral("grid")
        && (!columns.isArray() || columns.toArray().isEmpty())) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.grid_columns")));
    }
    if (columns.isArray()) {
        int index = 0;
        for (const QJsonValue &column : columns.toArray()) {
            const QString columnPath = QStringLiteral("%1.columns[%2]").arg(path).arg(index++);
            if (!column.isObject()) {
                addError(result, columnPath, utils::tr(QStringLiteral("validate.error.wrong_type"))
                    .arg(QStringLiteral("(item)"), QStringLiteral("object")));
                continue;
            }
            const QJsonObject columnObj = column.toObject();
            warnUnknownKeys(result, columnObj, columnPath, gridColumnKeys());
            requireString(result, columnObj, columnPath, QStringLiteral("name"), true);
            requireEnum(result, columnObj, columnPath, QStringLiteral("type"),
                {QStringLiteral("text"), QStringLiteral("number"), QStringLiteral("bool"),
                 QStringLiteral("select"), QStringLiteral("date"), QStringLiteral("time")});
            requireEnum(result, columnObj, columnPath, QStringLiteral("date_mode"),
                {QStringLiteral("date"), QStringLiteral("time"), QStringLiteral("datetime")});
        }
    }
}

const QSet<QString> &commandKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("type"), QStringLiteral("description"),
        QStringLiteral("icon"), QStringLiteral("command"), QStringLiteral("http_config"),
        QStringLiteral("working_dir"), QStringLiteral("folder"), QStringLiteral("is_background"),
        QStringLiteral("hidden"), QStringLiteral("hide_on_run"), QStringLiteral("capture_env"),
        QStringLiteral("declared_env_vars"), QStringLiteral("open_last_link"), QStringLiteral("instance_name"),
        QStringLiteral("interactive_terminal"), QStringLiteral("formatted_output"),
        QStringLiteral("terminal_actions"),
        QStringLiteral("kip"), QStringLiteral("kip_window"),
        QStringLiteral("kip_auto_close"), QStringLiteral("kip_auto_close_delay_sec"),
        QStringLiteral("terminal_target"), QStringLiteral("compact_output"),
        QStringLiteral("ignore_exit_code"), QStringLiteral("auto_run"),
        QStringLiteral("auto_run_delay_sec"), QStringLiteral("order"), QStringLiteral("params"),
        QStringLiteral("history_limit"),
        QStringLiteral("responders"), QStringLiteral("execution_conditions"),
        QStringLiteral("condition_combinator"), QStringLiteral("condition_skip_behavior"),
        QStringLiteral("hooks"), QStringLiteral("inherit_folder_hooks"), QStringLiteral("id"), QStringLiteral("cli_path"),
        QStringLiteral("cli_working_dir"),
        QStringLiteral("language"), QStringLiteral("interpreter"),
        QStringLiteral("cron_expression"), QStringLiteral("cron_notify_on_run"),
        QStringLiteral("steps"),
    };
    return keys;
}

const QSet<QString> &pipelineStepKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("id"), QStringLiteral("label"), QStringLiteral("run"), QStringLiteral("check"),
        QStringLiteral("confirm"), QStringLiteral("ask"), QStringLiteral("params"), QStringLiteral("when"),
        QStringLiteral("when_combinator"), QStringLiteral("on_fail"), QStringLiteral("retry"),
        QStringLiteral("wait_until"), QStringLiteral("capture"),
    };
    return keys;
}

// Passos de uma pipeline (spec 13): estrutura do arquivo + as regras de core::validatePipelineSteps.
void validatePipelineCommand(ValidationResult &result, const QJsonObject &obj, const QString &path)
{
    const QJsonValue stepsValue = obj.value(QStringLiteral("steps"));
    if (!stepsValue.isArray()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.missing_field")).arg(QStringLiteral("steps")));
        return;
    }
    const QJsonArray stepsArr = stepsValue.toArray();
    for (int i = 0; i < stepsArr.size(); ++i) {
        const QString stepPath = path + QStringLiteral(".steps[%1]").arg(i);
        if (!stepsArr.at(i).isObject()) {
            addError(result, stepPath, utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("(item)"), QStringLiteral("object")));
            continue;
        }
        warnUnknownKeys(result, stepsArr.at(i).toObject(), stepPath, pipelineStepKeys());
    }
    const QVector<core::PipelineStep> steps = core::pipelineStepsFromJson(stepsArr);
    // Chaves literais (e não "validate.error.pipeline_" + code): o teste de chaves órfãs só enxerga literais.
    static const QMap<QString, QString> messageKeyByCode = {
        {QStringLiteral("invalid_id"), QStringLiteral("validate.error.pipeline_invalid_id")},
        {QStringLiteral("duplicate_id"), QStringLiteral("validate.error.pipeline_duplicate_id")},
        {QStringLiteral("missing_run"), QStringLiteral("validate.error.pipeline_missing_run")},
        {QStringLiteral("bad_on_fail"), QStringLiteral("validate.error.pipeline_bad_on_fail")},
        {QStringLiteral("goto_unknown"), QStringLiteral("validate.error.pipeline_goto_unknown")},
        {QStringLiteral("goto_backward"), QStringLiteral("validate.error.pipeline_goto_backward")},
        {QStringLiteral("bad_capture"), QStringLiteral("validate.error.pipeline_bad_capture")},
        {QStringLiteral("bad_ask"), QStringLiteral("validate.error.pipeline_bad_ask")},
    };
    for (const core::PipelineIssue &issue : core::validatePipelineSteps(steps)) {
        addError(result, path + QStringLiteral(".steps[%1]").arg(issue.stepIndex),
            utils::tr(messageKeyByCode.value(issue.code)).arg(issue.arg));
    }
    // Pipeline interativa (pergunta ou passo de confirmação) não roda sozinha.
    bool interactive = false;
    for (const core::PipelineStep &s : steps) {
        interactive = interactive || !s.ask.isEmpty() || !s.confirm.isEmpty() || s.onFail == QLatin1String("ask");
    }
    if (interactive && (!obj.value(QStringLiteral("cron_expression")).toString().trimmed().isEmpty()
                        || obj.value(QStringLiteral("auto_run")).toBool(false))) {
        addWarning(result, path, utils::tr(QStringLiteral("validate.warning.pipeline_interactive_schedule")));
    }
}

// "shell" é o nome anterior de "command" e continua válido.
bool isCommandType(const QString &type)
{
    return type == QStringLiteral("command") || type == QStringLiteral("shell");
}

// Recursos que competem com a sessão KIP (spec 11 §15): com "kip": true eles
// são ignorados em runtime — o validador avisa quem escreveu o arquivo à mão.
void validateKipCompatibility(ValidationResult &result, const QJsonObject &obj, const QString &path,
                              const QString &type)
{
    if (!obj.value(QStringLiteral("kip")).toBool(false)) {
        if (obj.value(QStringLiteral("kip_window")).toBool(false)) {
            addWarning(result, path, utils::tr(QStringLiteral("validate.warning.kip_window_without_kip")));
        }
        if (obj.value(QStringLiteral("kip_auto_close")).toBool(false)) {
            addWarning(result, path, utils::tr(QStringLiteral("validate.warning.kip_auto_close_without_kip")));
        }
        return;
    }
    if (!type.isEmpty() && !isCommandType(type)) {
        addWarning(result, path, utils::tr(QStringLiteral("validate.warning.kip_shell_only")));
        return;
    }
    static const QStringList incompatibleFlags = {
        QStringLiteral("interactive_terminal"), QStringLiteral("formatted_output"),
        QStringLiteral("compact_output"),
        QStringLiteral("open_last_link"), QStringLiteral("instance_name"), QStringLiteral("capture_env"),
        QStringLiteral("is_background"), QStringLiteral("auto_run"),
    };
    for (const QString &key : incompatibleFlags) {
        if (obj.value(key).toBool(false)) {
            addWarning(result, path, utils::tr(QStringLiteral("validate.warning.kip_incompatible")).arg(key));
        }
    }
    if (!obj.value(QStringLiteral("cron_expression")).toString().trimmed().isEmpty()) {
        addWarning(result, path,
            utils::tr(QStringLiteral("validate.warning.kip_incompatible")).arg(QStringLiteral("cron_expression")));
    }
    if (!obj.value(QStringLiteral("responders")).toArray().isEmpty()) {
        addWarning(result, path,
            utils::tr(QStringLiteral("validate.warning.kip_incompatible")).arg(QStringLiteral("responders")));
    }
}

// Um comando KIP não pode ser hook de outro (o pipeline recusa): avisa na
// referência por nome, que é como o kai.yml declara hooks.
void validateKipHookReferences(ValidationResult &result, const QJsonArray &commands)
{
    QSet<QString> kipNames;
    for (const QJsonValue &v : commands) {
        const QJsonObject c = v.toObject();
        if (c.value(QStringLiteral("kip")).toBool(false)
            && isCommandType(c.value(QStringLiteral("type")).toString())) {
            kipNames.insert(c.value(QStringLiteral("name")).toString());
        }
    }
    if (kipNames.isEmpty()) {
        return;
    }
    for (int i = 0; i < commands.size(); ++i) {
        const QJsonObject hooks = commands.at(i).toObject().value(QStringLiteral("hooks")).toObject();
        for (const QString &stage : {QStringLiteral("pre"), QStringLiteral("post"), QStringLiteral("cleanup")}) {
            for (const QJsonValue &name : hooks.value(stage).toArray()) {
                if (kipNames.contains(name.toString())) {
                    addWarning(result, QStringLiteral("commands[%1].hooks.%2").arg(i).arg(stage),
                        utils::tr(QStringLiteral("validate.warning.kip_as_hook")).arg(name.toString()));
                }
            }
        }
    }
}

// `language` e o que só faz sentido com ele (command types apenas).
void validateLanguage(ValidationResult &result, const QJsonObject &obj, const QString &path)
{
    // "bash", "sh" e "pwsh" já foram linguagens: hoje são o próprio Native (o shell). Seguem aceitos, com aviso.
    const QString language = obj.value(QStringLiteral("language")).toString(QStringLiteral("native"));
    const bool legacyShell = language == QStringLiteral("bash") || language == QStringLiteral("sh")
        || language == QStringLiteral("pwsh");
    if (legacyShell) {
        addWarning(result, path, utils::tr(QStringLiteral("validate.warning.language_legacy_shell")).arg(language));
    } else {
        requireEnum(result, obj, path, QStringLiteral("language"),
            {QStringLiteral("native"), QStringLiteral("python"), QStringLiteral("node"), QStringLiteral("php")});
    }
    if (language == QStringLiteral("native") || legacyShell) {
        if (!obj.value(QStringLiteral("interpreter")).toString().trimmed().isEmpty()) {
            addWarning(result, path, utils::tr(QStringLiteral("validate.warning.interpreter_without_language")));
        }
        return;
    }
    if (obj.value(QStringLiteral("capture_env")).toBool(false)) {
        addWarning(result, path, utils::tr(QStringLiteral("validate.warning.language_capture_env")));
    }
}

// Valores de autenticação escritos direto no arquivo (e não como {{VAR}}) acabam no controle de versão.
void warnLiteralSecret(ValidationResult &result, const QString &path, const QString &field, const QString &value)
{
    if (!value.trimmed().isEmpty() && !value.contains(QStringLiteral("{{"))) {
        addWarning(result, path, utils::tr(QStringLiteral("validate.warning.literal_secret")).arg(field));
    }
}

// Lista de pares {name, value, enabled?} — ou, no formato antigo, um mapa Nome: valor.
void validateHttpEntries(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (value.isUndefined() || value.isNull()) {
        return;
    }
    if (value.isObject()) {
        const QJsonObject obj = value.toObject();
        for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
            requireTextValue(result, path + QStringLiteral(".%1").arg(it.key()), it.key(), it.value());
        }
        return;
    }
    if (!value.isArray()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(path.section(QLatin1Char('.'), -1), QStringLiteral("list")));
        return;
    }
    int index = 0;
    for (const QJsonValue &entry : value.toArray()) {
        const QString entryPath = path + QStringLiteral("[%1]").arg(index++);
        if (!entry.isObject()) {
            addError(result, entryPath, utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("(item)"), QStringLiteral("object")));
            continue;
        }
        const QJsonObject obj = entry.toObject();
        static const QSet<QString> known = {QStringLiteral("name"), QStringLiteral("value"),
                                            QStringLiteral("enabled"), QStringLiteral("file")};
        warnUnknownKeys(result, obj, entryPath, known);
        requireString(result, obj, entryPath, QStringLiteral("name"), true);
        requireTextValue(result, entryPath, QStringLiteral("value"), obj.value(QStringLiteral("value")));
        requireBool(result, obj, entryPath, QStringLiteral("enabled"));
        requireBool(result, obj, entryPath, QStringLiteral("file"));
    }
}

void validateHttpAuth(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (value.isUndefined() || value.isNull()) {
        return;
    }
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("auth"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    static const QSet<QString> known = {QStringLiteral("type"), QStringLiteral("username"), QStringLiteral("password"),
                                        QStringLiteral("token"), QStringLiteral("key_name"), QStringLiteral("key_value"),
                                        QStringLiteral("key_in")};
    warnUnknownKeys(result, obj, path, known);
    requireEnum(result, obj, path, QStringLiteral("type"),
        {QStringLiteral("inherit"), QStringLiteral("none"), QStringLiteral("basic"), QStringLiteral("bearer"),
         QStringLiteral("api_key")});
    requireEnum(result, obj, path, QStringLiteral("key_in"), {QStringLiteral("header"), QStringLiteral("query")});
    for (const QString &field : {QStringLiteral("username"), QStringLiteral("password"), QStringLiteral("token"),
                                 QStringLiteral("key_name"), QStringLiteral("key_value")}) {
        requireTextValue(result, path, field, obj.value(field));
    }
    warnLiteralSecret(result, path, QStringLiteral("password"), obj.value(QStringLiteral("password")).toString());
    warnLiteralSecret(result, path, QStringLiteral("token"), obj.value(QStringLiteral("token")).toString());
    warnLiteralSecret(result, path, QStringLiteral("key_value"), obj.value(QStringLiteral("key_value")).toString());
}

void validateHttpOptions(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (value.isUndefined() || value.isNull()) {
        return;
    }
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("options"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    static const QSet<QString> known = {QStringLiteral("follow_redirects"), QStringLiteral("max_redirects"),
                                        QStringLiteral("verify_tls"), QStringLiteral("proxy"),
                                        QStringLiteral("timeout_sec"), QStringLiteral("use_cookies")};
    warnUnknownKeys(result, obj, path, known);
    for (const QString &field : {QStringLiteral("follow_redirects"), QStringLiteral("verify_tls"), QStringLiteral("use_cookies")}) {
        requireBool(result, obj, path, field);
    }
    requireNumber(result, obj, path, QStringLiteral("max_redirects"));
    requireNumber(result, obj, path, QStringLiteral("timeout_sec"));
    requireTextValue(result, path, QStringLiteral("proxy"), obj.value(QStringLiteral("proxy")));
}

void validateHttpConfig(ValidationResult &result, const QJsonObject &httpObj, const QString &httpPath)
{
    static const QSet<QString> known = {
        QStringLiteral("method"), QStringLiteral("url"), QStringLiteral("headers"), QStringLiteral("query_params"),
        QStringLiteral("auth"), QStringLiteral("body_type"), QStringLiteral("body"), QStringLiteral("graphql_variables"),
        QStringLiteral("form_fields"), QStringLiteral("body_file"), QStringLiteral("options"),
        QStringLiteral("response_file"), QStringLiteral("env_extractors"), QStringLiteral("assertions"),
        QStringLiteral("ask_first"),
    };
    warnUnknownKeys(result, httpObj, httpPath, known);
    requireString(result, httpObj, httpPath, QStringLiteral("url"), true);
    // Qualquer verbo é aceito (PROPFIND...); só os conhecidos são conferidos.
    const QString method = httpObj.value(QStringLiteral("method")).toString();
    if (httpObj.contains(QStringLiteral("method")) && !httpObj.value(QStringLiteral("method")).isString()) {
        addError(result, httpPath, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("method"), QStringLiteral("text")));
    } else if (static const QRegularExpression verbPattern(QStringLiteral("^[A-Za-z][A-Za-z0-9_-]*$"));
               !method.isEmpty() && !verbPattern.match(method).hasMatch()) {
        addError(result, httpPath, utils::tr(QStringLiteral("validate.error.invalid_enum"))
            .arg(QStringLiteral("method"), method, QStringLiteral("GET, POST, PUT, PATCH, DELETE, QUERY, HEAD, OPTIONS")));
    }
    validateHttpEntries(result, httpObj.value(QStringLiteral("headers")), httpPath + QStringLiteral(".headers"));
    validateHttpEntries(result, httpObj.value(QStringLiteral("query_params")), httpPath + QStringLiteral(".query_params"));
    validateHttpEntries(result, httpObj.value(QStringLiteral("form_fields")), httpPath + QStringLiteral(".form_fields"));
    validateHttpAuth(result, httpObj.value(QStringLiteral("auth")), httpPath + QStringLiteral(".auth"));
    validateHttpOptions(result, httpObj.value(QStringLiteral("options")), httpPath + QStringLiteral(".options"));
    requireEnum(result, httpObj, httpPath, QStringLiteral("body_type"),
        {QStringLiteral("raw"), QStringLiteral("none"), QStringLiteral("json"), QStringLiteral("xml"),
         QStringLiteral("form"), QStringLiteral("multipart"), QStringLiteral("file"), QStringLiteral("graphql")});
    for (const QString &field : {QStringLiteral("body"), QStringLiteral("graphql_variables"),
                                 QStringLiteral("body_file"), QStringLiteral("response_file")}) {
        requireTextValue(result, httpPath, field, httpObj.value(field));
    }
}

// Padrões HTTP de uma pasta (headers, autenticação e opções herdados pelos comandos).
void validateHttpDefaults(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (value.isUndefined() || value.isNull()) {
        return;
    }
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("http_defaults"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    static const QSet<QString> known = {QStringLiteral("headers"), QStringLiteral("auth"), QStringLiteral("options")};
    warnUnknownKeys(result, obj, path, known);
    validateHttpEntries(result, obj.value(QStringLiteral("headers")), path + QStringLiteral(".headers"));
    validateHttpAuth(result, obj.value(QStringLiteral("auth")), path + QStringLiteral(".auth"));
    validateHttpOptions(result, obj.value(QStringLiteral("options")), path + QStringLiteral(".options"));
}

void validateCommand(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("(item)"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    warnUnknownKeys(result, obj, path, commandKeys());
    requireString(result, obj, path, QStringLiteral("name"), true);
    QString type;
    requireString(result, obj, path, QStringLiteral("type"), true, &type);
    requireEnum(result, obj, path, QStringLiteral("type"),
        {QStringLiteral("command"), QStringLiteral("shell"), QStringLiteral("http"), QStringLiteral("pipeline")});
    requireWorkingDir(result, obj, path);
    // Flags e números do comando: entre aspas ("true", "5") o Kai ignora o valor e fica no padrão.
    for (const QString &flag : {QStringLiteral("is_background"), QStringLiteral("hidden"), QStringLiteral("hide_on_run"),
                                QStringLiteral("compact_output"), QStringLiteral("ignore_exit_code"),
                                QStringLiteral("capture_env"), QStringLiteral("open_last_link"), QStringLiteral("instance_name"),
                                QStringLiteral("interactive_terminal"), QStringLiteral("formatted_output"),
                                QStringLiteral("terminal_actions"),
                                QStringLiteral("kip"), QStringLiteral("kip_window"),
                                QStringLiteral("kip_auto_close"), QStringLiteral("auto_run"),
                                QStringLiteral("cron_notify_on_run")}) {
        requireBool(result, obj, path, flag);
    }
    for (const QString &number : {QStringLiteral("order"), QStringLiteral("auto_run_delay_sec"),
                                  QStringLiteral("kip_auto_close_delay_sec"), QStringLiteral("history_limit")}) {
        requireNumber(result, obj, path, number);
    }
    requireEnum(result, obj, path, QStringLiteral("cli_working_dir"),
        {QStringLiteral("default"), QStringLiteral("invocation")});

    if (isCommandType(type)) {
        requireString(result, obj, path, QStringLiteral("command"), true);
        validateLanguage(result, obj, path);
    } else if (type == QStringLiteral("pipeline")) {
        validatePipelineCommand(result, obj, path);
    } else if (type == QStringLiteral("http")) {
        const QJsonValue httpConfig = obj.value(QStringLiteral("http_config"));
        if (!httpConfig.isObject()) {
            addError(result, path,
                utils::tr(QStringLiteral("validate.error.missing_field")).arg(QStringLiteral("http_config")));
        } else {
            validateHttpConfig(result, httpConfig.toObject(), path + QStringLiteral(".http_config"));
        }
    }

    validateKipCompatibility(result, obj, path, type);

    // Um cron inválido nunca dispara: avisa em vez de falhar em silêncio.
    const QString cron = obj.value(QStringLiteral("cron_expression")).toString().trimmed();
    if (!cron.isEmpty()) {
        const utils::CronExpression parsed = utils::CronExpression::parse(cron);
        if (!parsed.valid) {
            addWarning(result, path, utils::tr(QStringLiteral("validate.warning.invalid_cron")).arg(parsed.error));
        }
    }

    requireEnum(result, obj, path, QStringLiteral("condition_combinator"),
        {QStringLiteral("and"), QStringLiteral("or")});
    requireEnum(result, obj, path, QStringLiteral("condition_skip_behavior"),
        {QStringLiteral("success"), QStringLiteral("failure")});

    const QJsonValue params = obj.value(QStringLiteral("params"));
    if (!params.isUndefined() && !params.isNull()) {
        if (!params.isArray()) {
            addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("params"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = params.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                validateParameter(result, arr.at(i), path + QStringLiteral(".params[%1]").arg(i));
            }
        }
    }
}

const QSet<QString> &folderKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("path"), QStringLiteral("name"), QStringLiteral("icon"),
        QStringLiteral("hidden"), QStringLiteral("is_project"), QStringLiteral("order"),
        QStringLiteral("terminal_target"), QStringLiteral("env_vars"), QStringLiteral("id"),
        QStringLiteral("parent_id"), QStringLiteral("cli_path"), QStringLiteral("cli_description"),
        QStringLiteral("working_dir"), QStringLiteral("actions"), QStringLiteral("http_defaults"),
        QStringLiteral("hooks"), QStringLiteral("inherit_hooks"),
    };
    return keys;
}

void validateFolder(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("(item)"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    warnUnknownKeys(result, obj, path, folderKeys());
    requireWorkingDir(result, obj, path);
    validateHttpDefaults(result, obj.value(QStringLiteral("http_defaults")), path + QStringLiteral(".http_defaults"));
    // actions: lista de nomes (ou ids) de comandos; outro tipo seria ignorado em silêncio.
    const QJsonValue actions = obj.value(QStringLiteral("actions"));
    if (!actions.isUndefined() && !actions.isNull()) {
        bool ok = actions.isArray();
        if (ok) {
            for (const QJsonValue &a : actions.toArray()) {
                ok = ok && a.isString();
            }
        }
        if (!ok) {
            addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("actions"), QStringLiteral("array of strings")));
        }
    }
    // Uma entrada de "folders" vale com "path" OU "name"; nenhum é "required" no schema isolado, mas
    // faltar os dois não identifica nenhuma pasta.
    if (!obj.contains(QStringLiteral("path")) && !obj.contains(QStringLiteral("name"))) {
        addError(result, path,
            utils::tr(QStringLiteral("validate.error.folder_needs_path_or_name")));
    }
}

const QSet<QString> &collectionFieldKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("label"), QStringLiteral("type"),
        QStringLiteral("visible"), QStringLiteral("secret"),
    };
    return keys;
}

const QSet<QString> &collectionKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("icon"), QStringLiteral("folder"),
        QStringLiteral("hidden"), QStringLiteral("schema"), QStringLiteral("entries"),
        QStringLiteral("id"), QStringLiteral("order"), QStringLiteral("local"), QStringLiteral("entries_file"),
    };
    return keys;
}

const QSet<QString> &noteKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("name"), QStringLiteral("content"), QStringLiteral("type"), QStringLiteral("icon"),
        QStringLiteral("folder"), QStringLiteral("order"), QStringLiteral("hidden"), QStringLiteral("id"),
        QStringLiteral("folder_id"), QStringLiteral("local"),
    };
    return keys;
}

void validateNote(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("(item)"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    warnUnknownKeys(result, obj, path, noteKeys());
    requireString(result, obj, path, QStringLiteral("name"), true);
    requireString(result, obj, path, QStringLiteral("content"), false);
    requireEnum(result, obj, path, QStringLiteral("type"), kai::core::Note::types());
}

void validateCollection(ValidationResult &result, const QJsonValue &value, const QString &path)
{
    if (!value.isObject()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("(item)"), QStringLiteral("object")));
        return;
    }
    const QJsonObject obj = value.toObject();
    warnUnknownKeys(result, obj, path, collectionKeys());
    requireString(result, obj, path, QStringLiteral("name"), true);

    const QJsonValue schema = obj.value(QStringLiteral("schema"));
    if (!schema.isUndefined() && !schema.isNull()) {
        if (!schema.isArray()) {
            addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("schema"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = schema.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                const QString fieldPath = path + QStringLiteral(".schema[%1]").arg(i);
                if (!arr.at(i).isObject()) {
                    addError(result, fieldPath, utils::tr(QStringLiteral("validate.error.wrong_type"))
                        .arg(QStringLiteral("(item)"), QStringLiteral("object")));
                    continue;
                }
                const QJsonObject fieldObj = arr.at(i).toObject();
                warnUnknownKeys(result, fieldObj, fieldPath, collectionFieldKeys());
                requireString(result, fieldObj, fieldPath, QStringLiteral("name"), true);
                requireEnum(result, fieldObj, fieldPath, QStringLiteral("type"),
                    {QStringLiteral("text"), QStringLiteral("key"), QStringLiteral("value"),
                     QStringLiteral("email"), QStringLiteral("number"), QStringLiteral("url"),
                     QStringLiteral("bool")});
            }
        }
    }

    const QJsonValue entries = obj.value(QStringLiteral("entries"));
    if (!entries.isUndefined() && !entries.isNull() && !entries.isArray()) {
        addError(result, path, utils::tr(QStringLiteral("validate.error.wrong_type"))
            .arg(QStringLiteral("entries"), QStringLiteral("array")));
    } else if (entries.isArray()) {
        const QJsonArray arr = entries.toArray();
        for (int i = 0; i < arr.size(); ++i) {
            const QJsonObject entry = arr.at(i).toObject();
            const QString entryPath = path + QStringLiteral(".entries[%1]").arg(i);
            const QJsonObject values = entry.value(QStringLiteral("values")).toObject();
            for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
                requireTextValue(result, entryPath + QStringLiteral(".values.%1").arg(it.key()), it.key(), it.value());
            }
            requireBool(result, entry, entryPath, QStringLiteral("favorite"));
        }
    }
}

const QSet<QString> &topLevelKeys()
{
    static const QSet<QString> keys = {
        QStringLiteral("$schema"), QStringLiteral("project_name"), QStringLiteral("icon"),
        QStringLiteral("env_vars"), QStringLiteral("kai_export"), QStringLiteral("root_folder"),
        QStringLiteral("settings"), QStringLiteral("folders"), QStringLiteral("commands"),
        QStringLiteral("collections"), QStringLiteral("notes"), QStringLiteral("terminal_profiles"),
        QStringLiteral("shortcuts"), QStringLiteral("dynamic_vars"), QStringLiteral("id"),
        QStringLiteral("name"), QStringLiteral("cli_path"), QStringLiteral("cli_description"),
        QStringLiteral("http_defaults"), QStringLiteral("hooks"), QStringLiteral("inherit_hooks"),
        // Pasta de projeto (.kai): layout do manifesto.
        QStringLiteral("format"), QStringLiteral("root"), QStringLiteral("layout"), QStringLiteral("logo"),
    };
    return keys;
}

// Quebra um path de pasta ("A/B/C") em segmentos, tolerando barras/espaços extras (como
// FolderPathResolver, mas sem gerar id).
QStringList splitFolderPath(const QString &path)
{
    QStringList segments = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (QString &s : segments) {
        s = s.trimmed();
    }
    segments.removeAll(QString());
    return segments;
}

// Mapa "path da pasta" -> cli_path das entradas de folders[] que têm os dois (formato de convenção de
// projeto). Não cobre o formato completo de Export/Import Config (id/parent_id, sem "path"): colisão
// ali fica pro app checar ao editar.
QMap<QString, QString> collectFolderCliPathByPath(const QJsonArray &foldersArr)
{
    QMap<QString, QString> map;
    for (const QJsonValue &v : foldersArr) {
        const QJsonObject f = v.toObject();
        const QString path = f.value(QStringLiteral("path")).toString();
        const QString cli = f.value(QStringLiteral("cli_path")).toString();
        if (!path.isEmpty() && !cli.isEmpty()) {
            map.insert(splitFolderPath(path).join(QLatin1Char('/')), cli);
        }
    }
    return map;
}

// Cadeia de cli_path JÁ COLAPSADA (pulando ancestrais sem cli_path) que leva ATÉ, sem incluir, o path
// dado: o "grupo de colisão" de uma pasta (ancestrais da MÃE) ou de um comando (cadeia INTEIRA da pasta dele).
QStringList resolveAncestorCliChain(const QStringList &pathSegments,
                                    const QMap<QString, QString> &folderCliPathByPath)
{
    QStringList chain;
    QStringList prefix;
    for (const QString &seg : pathSegments) {
        prefix << seg;
        const QString cli = folderCliPathByPath.value(prefix.join(QLatin1Char('/')));
        if (!cli.isEmpty()) {
            chain << cli;
        }
    }
    return chain;
}

// Checa (1) cli_path duplicado entre itens ALCANÇADOS PELO MESMO CAMINHO (irmãos no namespace de CLI
// já colapsado, não no JSON) e (2) cli_path igual a verbo/flag reservado do CLI.
void validateCliPaths(ValidationResult &result, const QJsonObject &root)
{
    const QJsonArray foldersArr = root.value(QStringLiteral("folders")).toArray();
    const QJsonArray commandsArr = root.value(QStringLiteral("commands")).toArray();
    const QMap<QString, QString> folderCliPathByPath = collectFolderCliPathByPath(foldersArr);

    // scopeKey ("" = raiz, senão a cadeia resolvida junta por " > ") -> cli_path já vistos no escopo.
    QMap<QString, QSet<QString>> seenByScope;

    auto checkOne = [&](const QString &cliPath, const QStringList &scopeChain, const QString &itemPath) {
        if (cliPath.isEmpty()) {
            return;
        }
        // Só colide com verbo reservado quando ALCANÇÁVEL COMO 1º TOKEN (scopeChain vazia): o parser só
        // olha run/list/env/etc. na posição 0 do argv.
        if (scopeChain.isEmpty() && reservedCliVerbs().contains(cliPath)) {
            addError(result, itemPath,
                utils::tr(QStringLiteral("validate.error.reserved_cli_path")).arg(cliPath));
        }
        const QString scopeKey = scopeChain.join(QStringLiteral(" > "));
        QSet<QString> &seen = seenByScope[scopeKey];
        if (seen.contains(cliPath)) {
            addError(result, itemPath,
                utils::tr(QStringLiteral("validate.error.duplicate_cli_path")).arg(cliPath));
        } else {
            seen.insert(cliPath);
        }
    };

    for (int i = 0; i < foldersArr.size(); ++i) {
        const QJsonObject f = foldersArr.at(i).toObject();
        const QString cli = f.value(QStringLiteral("cli_path")).toString();
        if (cli.isEmpty()) {
            continue;
        }
        const QStringList segments = splitFolderPath(f.value(QStringLiteral("path")).toString());
        // Escopo de uma PASTA vem dos ancestrais da MÃE; o último segmento é a própria pasta.
        const QStringList parentSegments = segments.isEmpty() ? segments : segments.mid(0, segments.size() - 1);
        checkOne(cli, resolveAncestorCliChain(parentSegments, folderCliPathByPath),
            QStringLiteral("folders[%1]").arg(i));
    }

    for (int i = 0; i < commandsArr.size(); ++i) {
        const QJsonObject c = commandsArr.at(i).toObject();
        const QString cli = c.value(QStringLiteral("cli_path")).toString();
        if (cli.isEmpty()) {
            continue;
        }
        const QStringList folderSegments = splitFolderPath(c.value(QStringLiteral("folder")).toString());
        checkOne(cli, resolveAncestorCliChain(folderSegments, folderCliPathByPath),
            QStringLiteral("commands[%1]").arg(i));
    }
}

// "asset:" em qualquer lugar do documento: fora de assets/ é erro, arquivo ausente é aviso; num kai.yml solto não
// há assets/.
void checkAssets(ValidationResult &result, const QJsonValue &value, const QString &path, const QString &bundleDir)
{
    if (value.isObject()) {
        const QJsonObject object = value.toObject();
        for (auto it = object.constBegin(); it != object.constEnd(); ++it) {
            checkAssets(result, it.value(), path.isEmpty() ? it.key() : path + QLatin1Char('.') + it.key(), bundleDir);
        }
    } else if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (int i = 0; i < array.size(); ++i) {
            checkAssets(result, array.at(i), QStringLiteral("%1[%2]").arg(path).arg(i), bundleDir);
        }
    } else if (value.isString() && isAssetRef(value.toString())) {
        const QString ref = value.toString();
        const AssetResolution asset = resolveAsset(bundleDir, ref);
        if (asset.status == AssetResolution::Status::Outside) {
            addError(result, path, utils::tr(QStringLiteral("asset.error.refused")).arg(ref));
        } else if (asset.status == AssetResolution::Status::Missing) {
            result.issues << ValidationIssue{ValidationSeverity::Warning, path,
                                             utils::tr(QStringLiteral("asset.warning.missing")).arg(ref)};
        } else if (asset.status == AssetResolution::Status::NoBundle) {
            result.issues << ValidationIssue{ValidationSeverity::Warning, path,
                                             utils::tr(QStringLiteral("asset.warning.no_bundle")).arg(ref)};
        }
    }
}

// As regras sobre o documento já lido (kai.yml ou o objeto juntado de uma pasta de projeto).
void validateRoot(ValidationResult &result, const QJsonObject &root)
{
    warnUnknownKeys(result, root, QStringLiteral("(root)"), topLevelKeys());

    if (root.contains(QStringLiteral("project_name"))) {
        requireString(result, root, QStringLiteral("(root)"), QStringLiteral("project_name"), false);
    }
    if (root.contains(QStringLiteral("icon"))) {
        requireString(result, root, QStringLiteral("(root)"), QStringLiteral("icon"), false);
    }
    if (root.contains(QStringLiteral("cli_path"))) {
        requireString(result, root, QStringLiteral("(root)"), QStringLiteral("cli_path"), false);
    }

    validateHttpDefaults(result, root.value(QStringLiteral("http_defaults")), QStringLiteral("http_defaults"));
    if (root.contains(QStringLiteral("env_vars"))) {
        const QJsonValue envVars = root.value(QStringLiteral("env_vars"));
        if (!envVars.isObject()) {
            addError(result, QStringLiteral("(root)"), utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("env_vars"), QStringLiteral("object")));
        } else {
            const QJsonObject envObj = envVars.toObject();
            for (auto it = envObj.constBegin(); it != envObj.constEnd(); ++it) {
                requireTextValue(result, QStringLiteral("env_vars.%1").arg(it.key()), it.key(), it.value());
            }
        }
    }

    const QJsonValue commands = root.value(QStringLiteral("commands"));
    if (!commands.isUndefined() && !commands.isNull()) {
        if (!commands.isArray()) {
            addError(result, QStringLiteral("(root)"), utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("commands"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = commands.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                validateCommand(result, arr.at(i), QStringLiteral("commands[%1]").arg(i));
            }
            validateKipHookReferences(result, arr);
        }
    }

    const QJsonValue folders = root.value(QStringLiteral("folders"));
    if (!folders.isUndefined() && !folders.isNull()) {
        if (!folders.isArray()) {
            addError(result, QStringLiteral("(root)"), utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("folders"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = folders.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                validateFolder(result, arr.at(i), QStringLiteral("folders[%1]").arg(i));
            }
        }
    }

    const QJsonValue collections = root.value(QStringLiteral("collections"));
    if (!collections.isUndefined() && !collections.isNull()) {
        if (!collections.isArray()) {
            addError(result, QStringLiteral("(root)"), utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("collections"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = collections.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                validateCollection(result, arr.at(i), QStringLiteral("collections[%1]").arg(i));
            }
        }
    }

    const QJsonValue notes = root.value(QStringLiteral("notes"));
    if (!notes.isUndefined() && !notes.isNull()) {
        if (!notes.isArray()) {
            addError(result, QStringLiteral("(root)"), utils::tr(QStringLiteral("validate.error.wrong_type"))
                .arg(QStringLiteral("notes"), QStringLiteral("array")));
        } else {
            const QJsonArray arr = notes.toArray();
            for (int i = 0; i < arr.size(); ++i) {
                validateNote(result, arr.at(i), QStringLiteral("notes[%1]").arg(i));
            }
        }
    }

    validateCliPaths(result, root);
}

} // namespace

ValidationResult validateKaiFileText(const QString &text)
{
    ValidationResult result;

    bool ok = false;
    QString err;
    const QString jsonText = yamlTextToJsonText(text, &ok, &err);
    if (!ok) {
        addError(result, QStringLiteral("(root)"),
            utils::tr(QStringLiteral("validate.error.parse")).arg(err));
        return result;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        addError(result, QStringLiteral("(root)"),
            utils::tr(QStringLiteral("validate.error.parse")).arg(parseError.errorString()));
        return result;
    }
    if (!doc.isObject()) {
        addError(result, QStringLiteral("(root)"),
            utils::tr(QStringLiteral("validate.error.root_not_object")));
        return result;
    }

    validateRoot(result, doc.object());
    checkAssets(result, doc.object(), QString(), QString());

    return result;
}

ValidationResult validateProjectBundle(const ProjectLocation &location)
{
    ValidationResult result;
    const BundleReadResult read = readBundle(location);
    for (const BundleIssue &issue : read.issues) {
        addError(result, issue.file, issue.message);
    }
    if (read.root.isEmpty()) {
        return result;
    }
    ValidationResult merged;
    validateRoot(merged, read.root);
    checkAssets(merged, read.root, QString(), location.bundleDir);

    // "commands[i]..." passa a dizer o arquivo (e a linha do "name" do comando) de onde o item veio.
    static const QRegularExpression commandPath(QStringLiteral(R"(^commands\[(\d+)\])"));
    const QJsonArray commands = read.root.value(QStringLiteral("commands")).toArray();
    const QDir bundle(location.bundleDir);
    for (ValidationIssue issue : std::as_const(merged.issues)) {
        const QRegularExpressionMatch match = commandPath.match(issue.path);
        const int index = match.hasMatch() ? match.captured(1).toInt() : -1;
        if (index >= 0 && index < read.commandFiles.size()) {
            const QString file = read.commandFiles.at(index);
            const QString name = commands.at(index).toObject().value(QStringLiteral("name")).toString();
            int line = 0;
            QFile source(bundle.absoluteFilePath(file));
            if (!name.isEmpty() && source.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QStringList lines = QString::fromUtf8(source.readAll()).split(QLatin1Char('\n'));
                for (int i = 0; i < lines.size(); ++i) {
                    if (lines.at(i).contains(QStringLiteral("name:")) && lines.at(i).contains(name)) {
                        line = i + 1;
                        break;
                    }
                }
            }
            QString field = issue.path.mid(match.capturedLength()); // ".type", ".params[0].name"...
            if (field.startsWith(QLatin1Char('.'))) field.remove(0, 1);
            const QString where = line > 0 ? QStringLiteral("%1:%2").arg(file).arg(line) : file;
            issue.path = field.isEmpty() ? where : where + QLatin1Char(' ') + field;
        } else {
            issue.path = QStringLiteral("kai.yml ") + issue.path;
        }
        result.issues << issue;
    }
    return result;
}


} // namespace kai::core
