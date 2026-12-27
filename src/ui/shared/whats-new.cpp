#include "ui/shared/whats-new.h"

namespace kai::ui {

const QVector<ReleaseNotes> &releaseNotes()
{
    static const QVector<ReleaseNotes> notes = {
        {QStringLiteral("1.1.0"), {
            {QStringLiteral("camera"), QStringLiteral("whatsnew.screenshot.title"),
             QStringLiteral("whatsnew.screenshot.body"), QStringLiteral("screenshot")},
            {QStringLiteral("folder-git-2"), QStringLiteral("whatsnew.project_folders.title"),
             QStringLiteral("whatsnew.project_folders.body"), QStringLiteral("kai_json")},
            {QStringLiteral("download"), QStringLiteral("whatsnew.updates.title"),
             QStringLiteral("whatsnew.updates.body"), QStringLiteral("updates")},
            {QStringLiteral("message-square"), QStringLiteral("whatsnew.replies.title"),
             QStringLiteral("whatsnew.replies.body"), QStringLiteral("responders")},
            {QStringLiteral("hook"), QStringLiteral("whatsnew.hooks.title"),
             QStringLiteral("whatsnew.hooks.body"), QStringLiteral("hooks")},
            {QStringLiteral("settings"), QStringLiteral("whatsnew.settings.title"),
             QStringLiteral("whatsnew.settings.body"), QStringLiteral("settings")},
        }},
        {QStringLiteral("1.0.0"), {
            {QStringLiteral("globe"), QStringLiteral("whatsnew.http.title"),
             QStringLiteral("whatsnew.http.body"), QStringLiteral("commands_http")},
            {QStringLiteral("list-ordered"), QStringLiteral("whatsnew.pipelines.title"),
             QStringLiteral("whatsnew.pipelines.body"), QStringLiteral("pipelines")},
            {QStringLiteral("square-code"), QStringLiteral("whatsnew.kip.title"),
             QStringLiteral("whatsnew.kip.body"), QStringLiteral("kip")},
            {QStringLiteral("layout-grid"), QStringLiteral("whatsnew.layout.title"),
             QStringLiteral("whatsnew.layout.body"), QStringLiteral("layout")},
            {QStringLiteral("package"), QStringLiteral("whatsnew.store.title"),
             QStringLiteral("whatsnew.store.body"), QStringLiteral("store"), true},
            {QStringLiteral("sparkles"), QStringLiteral("whatsnew.ai.title"),
             QStringLiteral("whatsnew.ai.body"), QStringLiteral("ai")},
        }},
    };
    return notes;
}

} // namespace kai::ui
