#include "engine/update-applier.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QProcessEnvironment>
#include <QThread>

#include <memory>

#include "utils/logger.h"

namespace kai::engine {

namespace {

constexpr QFile::Permissions kExecutable = QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner | QFile::ReadGroup
    | QFile::ExeGroup | QFile::ReadOther | QFile::ExeOther;

bool copyExecutable(const QString &from, const QString &to)
{
    QFile::remove(to);
    return QFile::copy(from, to) && QFile::setPermissions(to, kExecutable);
}

} // namespace

AppImageApplyResult applyAppImage(const QString &downloaded, const QString &appImage, const QString &fallbackDir)
{
    AppImageApplyResult result;
    const QString staged = appImage + QStringLiteral(".new");
    const QString backup = appImage + QStringLiteral(".old");
    if (copyExecutable(downloaded, staged)) {
        QFile::remove(backup);
        if (QFile::rename(appImage, backup)) {
            if (QFile::rename(staged, appImage)) {
                result.ok = true;
                result.path = appImage;
                return result;
            }
            QFile::rename(backup, appImage); // desfaz
        }
    }
    QFile::remove(staged);
    utils::Logger::warning(QStringLiteral("updates"), QStringLiteral("could not replace %1").arg(appImage));

    QDir().mkpath(fallbackDir);
    const QString elsewhere = QDir(fallbackDir).filePath(QFileInfo(downloaded).fileName());
    if (copyExecutable(downloaded, elsewhere)) {
        result.ok = true;
        result.savedElsewhere = true;
        result.path = elsewhere;
    }
    return result;
}

void applyAppImageAsync(const QString &downloaded, const QString &appImage, const QString &fallbackDir,
                        QObject *context, const std::function<void(const AppImageApplyResult &)> &done)
{
    auto result = std::make_shared<AppImageApplyResult>();
    QThread *worker = QThread::create([=]() { *result = applyAppImage(downloaded, appImage, fallbackDir); });
    QObject::connect(worker, &QThread::finished, context, [result, done]() { done(*result); });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

bool startWindowsInstaller(const QString &setupPath)
{
    return QProcess::startDetached(setupPath, {});
}

bool startAfterExit(const QString &appPath, qint64 pid)
{
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    // Variáveis da montagem da AppImage antiga, que vai sumir.
    for (const char *name : {"APPIMAGE", "APPDIR", "ARGV0", "OWD", "QT_PLUGIN_PATH"}) {
        env.remove(QString::fromLatin1(name));
    }
    process.setProcessEnvironment(env);
    process.setProgram(QStringLiteral("/bin/sh"));
    // O caminho vai como argumento posicional, nunca interpolado no script.
    process.setArguments({QStringLiteral("-c"),
                          QStringLiteral("while kill -0 \"$2\" 2>/dev/null; do sleep 0.2; done; exec \"$1\""),
                          QStringLiteral("kai-restart"), appPath, QString::number(pid)});
    return process.startDetached();
}

void removeStaleDownloads(const QString &downloadRoot, const QString &keep)
{
    if (downloadRoot.isEmpty()) return;
    QThread *worker = QThread::create([downloadRoot, keep]() {
        const QDir root(downloadRoot);
        const QFileInfoList entries = root.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden);
        for (const QFileInfo &entry : entries) {
            if (!keep.isEmpty() && entry.fileName() == keep) continue;
            if (entry.isDir() && !entry.isSymLink()) {
                QDir(entry.absoluteFilePath()).removeRecursively();
            } else {
                QFile::remove(entry.absoluteFilePath());
            }
        }
    });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    // Sem isto, um processo curto (testes, saída do app) destruiria a thread rodando.
    if (qApp) {
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, worker, [worker]() { worker->wait(); });
    }
    worker->start();
}

} // namespace kai::engine
