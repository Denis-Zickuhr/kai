#include "ui/features/updates/update-auto-check.h"

#include "core/semver.h"
#include "core/update-model.h"

namespace kai::ui {

namespace {
constexpr qint64 kPeriodSecs = 24 * 60 * 60;
}

UpdateAutoCheck::UpdateAutoCheck(const Context &context, QObject *parent) : QObject(parent), m_context(context)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &UpdateAutoCheck::tick);
}

void UpdateAutoCheck::start(int firstDelayMs, int pollMs)
{
    m_pollMs = pollMs;
    m_timer.start(firstDelayMs);
}

void UpdateAutoCheck::setCheckerOptions(const engine::UpdateChecker::Options &options)
{
    delete m_checker;
    m_checker = nullptr;
    m_context.checker = options;
}

void UpdateAutoCheck::refresh()
{
    QString version;
    if (m_context.settings().autoCheck) {
        const core::UpdateState state = core::loadUpdateState(m_context.stateFile);
        const QString prefix = QStringLiteral("available:");
        if (state.lastResult.startsWith(prefix)) {
            const QString found = state.lastResult.mid(prefix.size());
            const bool newer = core::compareVersions(found, m_context.currentVersion) > 0;
            const bool skipped = !state.skippedVersion.isEmpty()
                && core::compareVersions(found, state.skippedVersion) <= 0;
            if (newer && !skipped) version = found;
        }
    }
    emit availableChanged(version);
}

void UpdateAutoCheck::tick()
{
    m_timer.start(m_pollMs);
    const core::UpdateSettings settings = m_context.settings();
    // Uma busca em andamento (rede lenta) não é cancelada para começar outra.
    if (!settings.autoCheck || (m_checker && m_checker->isBusy())) {
        return;
    }
    const core::UpdateState state = core::loadUpdateState(m_context.stateFile);
    if (state.lastCheck.isValid()) {
        const qint64 age = state.lastCheck.secsTo(QDateTime::currentDateTimeUtc());
        // Relógio que andou para trás não trava a busca para sempre.
        if (age >= 0 && age < kPeriodSecs) {
            return;
        }
    }
    if (!m_checker) {
        m_checker = new engine::UpdateChecker(m_context.checker, this);
        const auto record = [this](const QString &result) {
            core::UpdateState now = core::loadUpdateState(m_context.stateFile);
            now.lastCheck = QDateTime::currentDateTimeUtc();
            now.lastResult = result;
            core::saveUpdateState(m_context.stateFile, now);
        };
        connect(m_checker, &engine::UpdateChecker::finished, this, [this, record](const engine::UpdateCheckResult &r) {
            record(r.available ? QStringLiteral("available:") + r.release.version : QStringLiteral("up_to_date"));
            refresh();
        });
        // Falha em segundo plano é silenciosa; a data fica gravada para não insistir antes de 24 h.
        connect(m_checker, &engine::UpdateChecker::failed, this,
                [record](const QString &code) { record(QStringLiteral("error:") + code); });
    }
    engine::UpdateCheckRequest request;
    request.currentVersion = m_context.currentVersion;
    request.includeBetas = settings.includeBetas.value_or(core::defaultIncludeBetas(m_context.currentVersion));
    request.skippedVersion = state.skippedVersion;
    m_checker->check(request);
}

} // namespace kai::ui
