#include "engine/screenshot/text-recognizer.h"

#include <QBuffer>
#include <QPainter>
#include <QProcess>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <memory>

#include "utils/logger.h"

namespace kai::engine {

namespace {

constexpr int kTimeoutMs = 30000;

#if defined(Q_OS_WIN)
// Sem aspas duplas: o script vai inteiro como argumento de -Command. Sai com 3 sem idioma de OCR instalado.
const char *const kWindowsScript = R"PS($ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
Add-Type -AssemblyName System.Runtime.WindowsRuntime
$null = [Windows.Media.Ocr.OcrEngine, Windows.Foundation, ContentType = WindowsRuntime]
$null = [Windows.Graphics.Imaging.BitmapDecoder, Windows.Foundation, ContentType = WindowsRuntime]
$asTask = [System.WindowsRuntimeSystemExtensions].GetMethods() | Where-Object { $_.Name -eq 'AsTask' -and $_.GetParameters().Count -eq 1 -and $_.GetParameters()[0].ParameterType.Name -eq 'IAsyncOperation`1' } | Select-Object -First 1
function Await($operation, [Type]$type) { $task = $asTask.MakeGenericMethod($type).Invoke($null, @($operation)); $task.Wait(); $task.Result }
$memory = New-Object System.IO.MemoryStream
[Console]::OpenStandardInput().CopyTo($memory)
$memory.Position = 0
$stream = [System.IO.WindowsRuntimeStreamExtensions]::AsRandomAccessStream($memory)
$decoder = Await ([Windows.Graphics.Imaging.BitmapDecoder]::CreateAsync($stream)) ([Windows.Graphics.Imaging.BitmapDecoder])
$bitmap = Await ($decoder.GetSoftwareBitmapAsync()) ([Windows.Graphics.Imaging.SoftwareBitmap])
$engine = [Windows.Media.Ocr.OcrEngine]::TryCreateFromUserProfileLanguages()
if ($null -eq $engine) { exit 3 }
$result = Await ($engine.RecognizeAsync($bitmap)) ([Windows.Media.Ocr.OcrResult])
$result.Lines | ForEach-Object { $_.Text }
)PS";
#endif

// Texto pequeno de tela é lido bem melhor ampliado; recortes minúsculos ganham margem.
QByteArray prepare(const QImage &image)
{
    QImage source = image;
    if (std::max(source.width(), source.height()) <= 2000) {
        source = source.scaled(source.size() * 2, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }
    QImage canvas(std::max(source.width(), 64), std::max(source.height(), 64), QImage::Format_RGB32);
    canvas.fill(source.pixelColor(0, 0));
    QPainter painter(&canvas);
    painter.drawImage((canvas.width() - source.width()) / 2, (canvas.height() - source.height()) / 2, source);
    painter.end();
    QByteArray png;
    QBuffer buffer(&png);
    if (buffer.open(QIODevice::WriteOnly)) canvas.save(&buffer, "PNG");
    return png;
}

class Job : public QObject {
public:
    Job(QObject *parent, const std::function<void(const TextRecognition &)> &done) : QObject(parent), m_done(done) {}

    void run(const QByteArray &png)
    {
        m_png = png;
#if defined(Q_OS_WIN)
        // Caminho completo: um powershell.exe no PATH ou na pasta atual não é executado no lugar.
        const QString program = qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"))
            + QStringLiteral("\\System32\\WindowsPowerShell\\v1.0\\powershell.exe");
        recognize(program, {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-Command"),
                            QString::fromLatin1(kWindowsScript)});
#else
        m_tesseract = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
        if (m_tesseract.isEmpty()) {
            finish({QString(), QStringLiteral("screenshot.ocr.error.no_engine")});
            return;
        }
        listLanguages();
#endif
    }

private:
    QProcess *process()
    {
        auto *p = new QProcess(this);
        // Um processo travado não segura a captura para sempre.
        QTimer::singleShot(kTimeoutMs, p, [p]() { p->kill(); });
        connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) return;
            utils::Logger::warning(QStringLiteral("Screenshot"), p->errorString());
            finish({QString(), QStringLiteral("screenshot.ocr.error.failed")});
        });
        return p;
    }

#if !defined(Q_OS_WIN)
    // Português e inglês, os que estiverem instalados; sem nenhum, o padrão do tesseract.
    void listLanguages()
    {
        QProcess *p = process();
        connect(p, &QProcess::finished, this, [this, p]() {
            const QStringList installed = QString::fromUtf8(p->readAllStandardOutput())
                .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            QStringList chosen;
            for (const QString &language : {QStringLiteral("por"), QStringLiteral("eng")}) {
                if (installed.contains(language)) chosen << language;
            }
            QStringList arguments{QStringLiteral("stdin"), QStringLiteral("stdout")};
            if (!chosen.isEmpty()) arguments << QStringLiteral("-l") << chosen.join(QLatin1Char('+'));
            recognize(m_tesseract, arguments);
        });
        p->start(m_tesseract, {QStringLiteral("--list-langs")});
    }
#endif

    void recognize(const QString &program, const QStringList &arguments)
    {
        QProcess *p = process();
        connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus status) {
            if (status != QProcess::NormalExit || code != 0) {
                utils::Logger::warning(QStringLiteral("Screenshot"),
                    QStringLiteral("OCR exited with %1: %2")
                        .arg(code).arg(QString::fromLocal8Bit(p->readAllStandardError()).left(500)));
                finish({QString(), code == 3 ? QStringLiteral("screenshot.ocr.error.no_language")
                                             : QStringLiteral("screenshot.ocr.error.failed")});
                return;
            }
            QString text = QString::fromUtf8(p->readAllStandardOutput());
            text.remove(QLatin1Char('\r'));
            finish({text.trimmed(), QString()});
        });
        p->start(program, arguments);
        p->write(m_png);
        p->closeWriteChannel();
    }

    void finish(const TextRecognition &result)
    {
        if (!m_done) return;
        const auto done = std::move(m_done);
        m_done = nullptr;
        deleteLater();
        done(result);
    }

    std::function<void(const TextRecognition &)> m_done;
    QByteArray m_png;
    QString m_tesseract;
};

} // namespace

void recognizeTextAsync(const QImage &image, QObject *context,
                        const std::function<void(const TextRecognition &)> &done)
{
    auto *job = new Job(context, done);
    // Ampliar e codificar fora da GUI.
    auto png = std::make_shared<QByteArray>();
    QThread *worker = QThread::create([image, png]() { *png = prepare(image); });
    QObject::connect(worker, &QThread::finished, job, [job, png]() { job->run(*png); });
    QObject::connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

} // namespace kai::engine
