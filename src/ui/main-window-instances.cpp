#include "ui/main-window-internal.h"

#include "core/folder-actions.h"
#include "ui/features/output/output-tabs-bar.h"
#include "utils/translation-manager.h"

#include <algorithm>

namespace kai::ui {


// App KIP e pipeline são uma tela só.
bool MainWindow::supportsInstances(const QString &commandId) const
{
    const auto it = m_commandsById.constFind(commandId);
    return it != m_commandsById.constEnd() && !core::isVirtualCommandId(commandId) && !core::showsKipView(*it)
        && it->type != core::CommandType::Pipeline;
}

QString MainWindow::canonicalRunId(const QString &id) const
{
    const auto instance = core::parseInstanceCommandId(id);
    return instance && instance->number == 0 ? instance->commandId : id;
}

bool MainWindow::treeRowRunning(const QString &rowId) const
{
    const QString id = canonicalRunId(rowId);
    if (isCommandRunning(id)) {
        return true;
    }
    if (id != rowId) {
        return false;
    }
    const QStringList ids = instanceIds(id);
    return std::any_of(ids.cbegin(), ids.cend(), [this](const QString &instance) { return isCommandRunning(instance); });
}

QString MainWindow::commandOfRow(const QString &rowId) const
{
    const QString id = canonicalRunId(rowId);
    const auto instance = m_instances.constFind(id);
    return instance != m_instances.constEnd() ? instance->baseId : id;
}

void MainWindow::syncRunStarts(const QSet<QString> &runningIds)
{
    for (auto it = m_runSince.begin(); it != m_runSince.end();) {
        it = runningIds.contains(it.key()) ? std::next(it) : m_runSince.erase(it);
    }
    for (const QString &id : runningIds) {
        if (!m_runSince.contains(id)) {
            m_runSince.insert(id, QDateTime::currentDateTime());
        }
    }
}

QStringList MainWindow::instanceIds(const QString &commandId) const
{
    QMap<int, QString> ordered;
    for (auto it = m_instances.cbegin(); it != m_instances.cend(); ++it) {
        if (it->baseId == commandId) {
            ordered.insert(it->number, it.key());
        }
    }
    return ordered.values();
}

bool MainWindow::hasInstances(const QString &commandId) const
{
    return std::any_of(m_instances.cbegin(), m_instances.cend(),
                       [&commandId](const CommandInstance &i) { return i.baseId == commandId; });
}

void MainWindow::runNewInstance(const QString &commandId)
{
    QString baseId = canonicalRunId(commandId);
    if (const auto found = m_instances.constFind(baseId); found != m_instances.constEnd()) {
        baseId = found->baseId;
    }
    const auto it = m_commandsById.constFind(baseId);
    if (it == m_commandsById.constEnd() || core::isVirtualCommandId(baseId)) {
        return;
    }
    // Sem nada rodando nem listado, a "nova instância" é a execução comum.
    if (!supportsInstances(baseId) || (!hasInstances(baseId) && !isCommandRunning(baseId))) {
        handleCommandActivated(baseId);
        return;
    }
    int number = 2;
    while (m_instances.contains(core::instanceCommandId(baseId, number))) {
        ++number;
    }
    core::Command instance = *it;
    instance.id = core::instanceCommandId(baseId, number);
    instance.cliPath.clear();
    instance.cronExpression.clear();
    instance.autoRun = false;
    // Só passa a existir se a execução começar (o formulário de parâmetros pode ser cancelado).
    m_commandsById.insert(instance.id, instance);
    promptParamsAndRun(instance);
    if (!m_instances.contains(instance.id)) {
        m_commandsById.remove(instance.id);
    }
}

core::Command MainWindow::nameRun(const core::Command &command, const QMap<QString, QString> &paramValues)
{
    core::Command named = command;
    const auto instance = core::parseInstanceCommandId(command.id);
    if (!instance && core::isVirtualCommandId(command.id)) {
        return named; // ação de pasta e terminal de perfil têm o próprio nome
    }
    const QString baseId = instance ? instance->commandId : command.id;
    const auto base = m_commandsById.constFind(baseId);
    const QString baseName = base != m_commandsById.constEnd() ? base->name : command.name;

    QString label;
    if (!command.instanceName.trimmed().isEmpty()) {
        core::EnvironmentManager env(m_envManager);
        configureEnvForRun(env, command, paramValues);
        // Só do nome; parâmetro ou variável do usuário com o mesmo nome vence.
        const QDateTime now = QDateTime::currentDateTime();
        env.setBuiltinVar(QStringLiteral("n"), QString::number(instance ? instance->number : 1));
        env.setBuiltinVar(QStringLiteral("name"), baseName);
        env.setBuiltinVar(QStringLiteral("folder"), folderDisplayName(command.folderId));
        env.setBuiltinVar(QStringLiteral("date"), now.toString(QStringLiteral("yyyy-MM-dd")));
        env.setBuiltinVar(QStringLiteral("time"), now.toString(QStringLiteral("HH:mm:ss")));
        env.setBuiltinVar(QStringLiteral("timestamp"), QString::number(now.toSecsSinceEpoch()));
        label = env.interpolate(command.instanceName).trimmed();
    }
    if (instance) {
        if (label.isEmpty()) {
            label = QStringLiteral("%1 (%2)").arg(baseName).arg(instance->number);
        }
        // Dois "server prod" na lista não se distinguem.
        const auto taken = [this, &command, &baseId](const QString &name) {
            if (command.id != baseId && runDisplayName(baseId) == name) {
                return true;
            }
            return std::any_of(m_instances.keyValueBegin(), m_instances.keyValueEnd(), [&](const auto &entry) {
                return entry.first != command.id && entry.second.baseId == baseId && entry.second.label == name;
            });
        };
        const QString wanted = label;
        for (int n = 2; taken(label); ++n) {
            label = QStringLiteral("%1 (%2)").arg(wanted).arg(n);
        }
        m_instances.insert(command.id, {baseId, instance->number, paramValues, label});
        m_closedInstances.remove(command.id);
        named.name = label;
        m_commandsById.insert(command.id, named);
    } else if (label.isEmpty()) {
        m_baseRunNames.remove(baseId);
    } else {
        m_baseRunNames.insert(baseId, label);
        named.name = label;
    }
    syncTreeInstances();
    return named;
}

QString MainWindow::runDisplayName(const QString &commandId) const
{
    if (const auto name = m_baseRunNames.constFind(commandId); name != m_baseRunNames.constEnd()) {
        return *name;
    }
    const auto it = m_commandsById.constFind(commandId);
    return it != m_commandsById.constEnd() ? it->name : commandId;
}

// Depois de recarregar os comandos: as instâncias acompanham o comando editado; a de um comando apagado só fica
// enquanto roda.
void MainWindow::rebuildInstanceCommands()
{
    for (auto it = m_instances.begin(); it != m_instances.end();) {
        const auto base = m_commandsById.constFind(it->baseId);
        if (base != m_commandsById.constEnd()) {
            core::Command command = *base;
            command.id = it.key();
            command.name = it->label;
            command.cliPath.clear();
            command.cronExpression.clear();
            command.autoRun = false;
            m_commandsById.insert(it.key(), command);
            ++it;
        } else if (isCommandRunning(it.key())) {
            ++it;
        } else {
            m_commandsById.remove(it.key());
            it = m_instances.erase(it);
        }
    }
    syncTreeInstances();
}

void MainWindow::syncTreeInstances()
{
    if (!m_commandTree) {
        return;
    }
    QMap<QString, QVector<TreeInstance>> byBase;
    for (const CommandInstance &instance : std::as_const(m_instances)) {
        byBase.insert(instance.baseId, {});
    }
    for (auto it = byBase.begin(); it != byBase.end(); ++it) {
        // A execução do próprio comando é a primeira da lista (apelido número 0).
        it->append({core::instanceCommandId(it.key(), 0), runDisplayName(it.key())});
        for (const QString &id : instanceIds(it.key())) {
            it->append({id, m_instances.value(id).label});
        }
    }
    m_commandTree->setInstances(byBase);
}

void MainWindow::removeInstance(const QString &instanceId)
{
    const QString id = canonicalRunId(instanceId);
    if (id != instanceId) {
        // A execução do próprio comando: fecha a guia dela, o comando continua existindo.
        closeOutputTab(id);
        return;
    }
    if (!m_instances.contains(id)) {
        return;
    }
    if (m_outputTabOrder.contains(id)) {
        closeOutputTab(id); // volta aqui sem a guia
        return;
    }
    if (isCommandRunning(id)) {
        m_closedInstances.insert(id);
        return;
    }
    m_instances.remove(id);
    m_closedInstances.remove(id);
    m_commandsById.remove(id);
    discardStoredOutput(id);
    syncTreeInstances();
    updateRunningCommandStatus();
}

// Parar na árvore: no comando com várias execuções, para todas; numa filha, só ela.
void MainWindow::stopFromTree(const QString &commandId, bool force)
{
    const QString id = canonicalRunId(commandId);
    if (id == commandId) {
        const QStringList ids = instanceIds(id);
        for (const QString &instance : ids) {
            if (isCommandRunning(instance)) {
                handleKillCommandRequested(instance, force);
            }
        }
        if (!ids.isEmpty() && !isCommandRunning(id)) {
            return;
        }
    }
    handleKillCommandRequested(id, force);
}

void MainWindow::triggerNewInstanceSelected()
{
    if (!m_commandTree->currentSelectionIsFolder() && !m_commandTree->currentSelectionIsCollection()
        && !m_commandTree->currentSelectionId().isEmpty()) {
        runNewInstance(m_commandTree->currentSelectionId());
    }
}

} // namespace kai::ui
