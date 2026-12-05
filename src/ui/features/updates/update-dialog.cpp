#include "ui/features/updates/update-dialog.h"

#include <QDesktopServices>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QFileInfo>
#include <QLabel>
#include <QLocale>
#include <QProgressBar>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

#include "engine/update-applier.h"
#include "ui/shared/dialog-utils.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace {

// Notas da release: Markdown sem HTML e sem carregar nada de fora (nenhuma imagem remota ou arquivo local).
class ReleaseNotesView : public QTextBrowser {
public:
    using QTextBrowser::QTextBrowser;

protected:
    QVariant loadResource(int, const QUrl &) override { return QVariant(); }
};

} // namespace

QString updateStatusText(const core::UpdateState &state)
{
    if (!state.lastCheck.isValid()) {
        return utils::tr(QStringLiteral("updates.settings.never"));
    }
    QString result;
    if (state.lastResult.startsWith(QLatin1String("available:"))) {
        result = utils::tr(QStringLiteral("updates.settings.result.available")).arg(state.lastResult.mid(10));
    } else if (state.lastResult.startsWith(QLatin1String("error:"))) {
        result = utils::tr(QStringLiteral("updates.settings.result.error"));
    } else {
        result = utils::tr(QStringLiteral("updates.settings.result.up_to_date"));
    }
    return utils::tr(QStringLiteral("updates.settings.last"))
        .arg(QLocale().toString(state.lastCheck.toLocalTime(), QLocale::ShortFormat), result);
}

UpdateDialog::UpdateDialog(const Context &context, QWidget *parent) : QDialog(parent), m_context(context)
{
    setWindowTitle(utils::tr(QStringLiteral("updates.title")));
    // Quatro botões lado a lado em português precisam desta largura.
    setMinimumWidth(680);
    resize(680, 420);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(utils::tokens::space(2));
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("updateStatus"));
    m_status->setProperty("kaiRole", QStringLiteral("title"));
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    m_detail = new QLabel(this);
    m_detail->setObjectName(QStringLiteral("updateDetail"));
    m_detail->setProperty("kaiRole", QStringLiteral("caption"));
    m_detail->setWordWrap(true);
    layout->addWidget(m_detail);
    m_notes = new ReleaseNotesView(this);
    m_notes->setObjectName(QStringLiteral("updateNotes"));
    m_notes->setOpenLinks(false);
    m_notes->setOpenExternalLinks(false);
    layout->addWidget(m_notes, 1);
    m_progress = new QProgressBar(this);
    m_progress->setObjectName(QStringLiteral("updateProgress"));
    m_progress->setTextVisible(true);
    m_progress->setStyleSheet(QStringLiteral(
        "QProgressBar { background: %1; border: none; border-radius: %2px; text-align: center; }"
        "QProgressBar::chunk { background: %3; border-radius: %2px; }")
        .arg(utils::tokens::surface2()).arg(utils::tokens::radiusSm()).arg(utils::tokens::accent()));
    layout->addWidget(m_progress);
    layout->addStretch();

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_pageButton = box->addButton(utils::tr(QStringLiteral("updates.button.page")), QDialogButtonBox::ActionRole);
    m_pageButton->setObjectName(QStringLiteral("updatePageButton"));
    m_skipButton = box->addButton(utils::tr(QStringLiteral("updates.button.skip")), QDialogButtonBox::ActionRole);
    m_skipButton->setObjectName(QStringLiteral("updateSkipButton"));
    m_retryButton = box->addButton(utils::tr(QStringLiteral("updates.button.retry")), QDialogButtonBox::ActionRole);
    m_retryButton->setObjectName(QStringLiteral("updateRetryButton"));
    const auto actionButton = [box](const QString &key, const QString &name) {
        auto *button = box->addButton(utils::tr(key), QDialogButtonBox::ActionRole);
        button->setObjectName(name);
        return button;
    };
    m_installButton = actionButton(m_context.installKind == core::InstallKind::WindowsPortable
                                       ? QStringLiteral("updates.button.download")
                                       : QStringLiteral("updates.button.install"),
                                   QStringLiteral("updateInstallButton"));
    m_cancelButton = actionButton(QStringLiteral("updates.button.cancel"), QStringLiteral("updateCancelButton"));
    m_continueButton = actionButton(m_context.installKind == core::InstallKind::AppImage
                                        ? QStringLiteral("updates.button.restart")
                                        : QStringLiteral("updates.button.install_now"),
                                    QStringLiteral("updateContinueButton"));
    connect(m_installButton, &QPushButton::clicked, this, &UpdateDialog::startDownload);
    connect(m_cancelButton, &QPushButton::clicked, this, &UpdateDialog::cancelDownload);
    connect(m_continueButton, &QPushButton::clicked, this, &UpdateDialog::continueInstall);
    stripDialogButtonIcons(box);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_pageButton, &QPushButton::clicked, this, [this]() { QDesktopServices::openUrl(m_release.pageUrl); });
    connect(m_skipButton, &QPushButton::clicked, this, &UpdateDialog::skipVersion);
    connect(m_retryButton, &QPushButton::clicked, this, &UpdateDialog::startCheck);
    layout->addWidget(box);

    m_checker = new engine::UpdateChecker(m_context.checker, this);
    connect(m_checker, &engine::UpdateChecker::finished, this, &UpdateDialog::showResult);
    connect(m_checker, &engine::UpdateChecker::failed, this, &UpdateDialog::showError);

    engine::UpdateDownloader::Options download;
    download.allowUrl = m_context.checker.allowUrl;
    download.userAgent = m_context.checker.userAgent;
    download.publicKey = m_context.publicKey;
    m_downloader = new engine::UpdateDownloader(download, this);
    connect(m_downloader, &engine::UpdateDownloader::ready, this, [this]() {
        m_installButton->show();
        setDetail(utils::tr(QStringLiteral("updates.current")).arg(m_context.currentVersion));
    });
    connect(m_downloader, &engine::UpdateDownloader::progress, this, [this](qint64 received, qint64 total) {
        if (total > 0) {
            m_progress->setRange(0, 1000);
            m_progress->setValue(int(received * 1000 / total));
        }
    });
    connect(m_downloader, &engine::UpdateDownloader::finished, this, &UpdateDialog::downloaded);
    connect(m_downloader, &engine::UpdateDownloader::failed, this, &UpdateDialog::showInstallError);

    if (!m_context.startInstaller) m_context.startInstaller = &engine::startWindowsInstaller;
    if (!m_context.restart) {
        m_context.restart = [](const QString &path) {
            return engine::startAfterExit(path, QCoreApplication::applicationPid());
        };
    }
    if (!m_context.openFolder) {
        m_context.openFolder = [](const QString &dir) { QDesktopServices::openUrl(QUrl::fromLocalFile(dir)); };
    }
    startCheck();
}

void UpdateDialog::startCheck()
{
    m_status->setText(utils::tr(QStringLiteral("updates.checking")));
    m_detail->clear();
    m_detail->hide();
    m_notes->hide();
    m_pageButton->hide();
    m_skipButton->hide();
    m_retryButton->hide();
    m_installButton->hide();
    m_cancelButton->hide();
    m_continueButton->hide();
    m_progress->hide();
    engine::UpdateCheckRequest request;
    request.currentVersion = m_context.currentVersion;
    request.includeBetas = m_context.includeBetas;
    request.skippedVersion = core::loadUpdateState(m_context.stateFile).skippedVersion;
    m_checker->check(request);
}

void UpdateDialog::showResult(const engine::UpdateCheckResult &result)
{
    // O que foi baixado antes e não aplicado sai (menos a versão que será oferecida agora).
    engine::removeStaleDownloads(m_context.downloadRoot, result.available ? result.release.version : QString());
    if (!result.available) {
        m_status->setText(utils::tr(QStringLiteral("updates.up_to_date")).arg(m_context.currentVersion));
        record(QStringLiteral("up_to_date"));
        return;
    }
    m_release = result.release;
    m_status->setText(utils::tr(QStringLiteral("updates.available")).arg(m_release.version));
    m_detail->setText(utils::tr(QStringLiteral("updates.current")).arg(m_context.currentVersion));
    m_detail->show();
    if (m_release.notes.trimmed().isEmpty()) {
        m_notes->setPlainText(utils::tr(QStringLiteral("updates.no_notes")));
    } else {
        m_notes->document()->setMarkdown(m_release.notes,
            QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) | QTextDocument::MarkdownNoHTML);
    }
    m_notes->show();
    m_pageButton->show();
    m_skipButton->show();
    record(QStringLiteral("available:") + m_release.version);
    offerInstall();
}

void UpdateDialog::setDetail(const QString &text)
{
    m_detail->setText(text);
    m_detail->setVisible(!text.isEmpty());
}

// "Instalar" só aparece com o arquivo desta instalação publicado e a soma dele na lista.
void UpdateDialog::offerInstall()
{
    const auto asset = core::pickAsset(m_release, m_context.installKind);
    if (asset) {
        m_downloader->prepare(m_release, *asset);
    }
}

void UpdateDialog::startDownload()
{
    m_downloading = true;
    m_installButton->hide();
    m_skipButton->hide();
    m_cancelButton->show();
    m_progress->setRange(0, 0);
    m_progress->show();
    setDetail(utils::tr(QStringLiteral("updates.downloading")));
    m_downloader->download(QDir(m_context.downloadRoot).filePath(m_release.version));
}

void UpdateDialog::cancelDownload()
{
    m_downloading = false;
    m_downloader->cancel();
    m_progress->hide();
    m_cancelButton->hide();
    m_installButton->show();
    m_skipButton->show();
    setDetail(utils::tr(QStringLiteral("updates.current")).arg(m_context.currentVersion));
}

void UpdateDialog::downloaded(const QString &path)
{
    m_downloading = false;
    m_progress->hide();
    m_cancelButton->hide();
    if (m_context.installKind == core::InstallKind::WindowsInstaller) {
        m_readyPath = path;
        setDetail(utils::tr(QStringLiteral("updates.confirm.installer")));
        m_continueButton->show();
        return;
    }
    if (m_context.installKind == core::InstallKind::WindowsPortable) {
        setDetail(utils::tr(QStringLiteral("updates.done.saved")).arg(QDir::toNativeSeparators(path)));
        m_context.openFolder(QFileInfo(path).absolutePath());
        return;
    }
    setDetail(utils::tr(QStringLiteral("updates.installing")));
    engine::applyAppImageAsync(path, m_context.appImagePath, m_context.fallbackDir, this,
                               [this](const engine::AppImageApplyResult &result) {
        if (!result.ok) {
            showInstallError(QStringLiteral("disk"));
        } else if (result.savedElsewhere) {
            setDetail(utils::tr(QStringLiteral("updates.done.saved")).arg(result.path));
            m_context.openFolder(QFileInfo(result.path).absolutePath());
        } else {
            m_readyPath = result.path;
            setDetail(utils::tr(QStringLiteral("updates.done.replaced")));
            m_continueButton->show();
        }
    });
}

void UpdateDialog::continueInstall()
{
    const bool started = m_context.installKind == core::InstallKind::AppImage ? m_context.restart(m_readyPath)
                                                                              : m_context.startInstaller(m_readyPath);
    if (!started) {
        showInstallError(QStringLiteral("start"));
        return;
    }
    emit quitRequested();
    accept();
}

void UpdateDialog::showInstallError(const QString &code)
{
    // Rede e disco podem se resolver: deixa tentar de novo. Assinatura ou soma erradas, não.
    const bool retry = m_downloading && (code == QLatin1String("network") || code == QLatin1String("disk"));
    m_downloading = false;
    m_progress->hide();
    m_cancelButton->hide();
    m_installButton->setVisible(retry);
    m_continueButton->hide();
    m_skipButton->show();
    // Chaves: updates.install.error.insecure|network|no_checksums|no_signature|bad_signature|checksum_mismatch|too_large|
    // disk|start
    setDetail(utils::tr(QStringLiteral("updates.install.error.") + code));
}

void UpdateDialog::showError(const QString &code)
{
    // Chaves: updates.error.network|rate_limit|bad_response|insecure
    m_status->setText(utils::tr(QStringLiteral("updates.error.") + code));
    m_retryButton->show();
    record(QStringLiteral("error:") + code);
}

void UpdateDialog::skipVersion()
{
    core::UpdateState state = core::loadUpdateState(m_context.stateFile);
    state.skippedVersion = m_release.version;
    core::saveUpdateState(m_context.stateFile, state);
    accept();
}

void UpdateDialog::record(const QString &result)
{
    core::UpdateState state = core::loadUpdateState(m_context.stateFile);
    state.lastCheck = QDateTime::currentDateTimeUtc();
    state.lastResult = result;
    core::saveUpdateState(m_context.stateFile, state);
}

} // namespace kai::ui
