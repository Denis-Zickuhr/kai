#include "ui/features/updates/update-dialog.h"

#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QTextBrowser>
#include <QTextDocument>
#include <QVBoxLayout>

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
    resize(520, 400);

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
    layout->addStretch();

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_pageButton = box->addButton(utils::tr(QStringLiteral("updates.button.page")), QDialogButtonBox::ActionRole);
    m_pageButton->setObjectName(QStringLiteral("updatePageButton"));
    m_skipButton = box->addButton(utils::tr(QStringLiteral("updates.button.skip")), QDialogButtonBox::ActionRole);
    m_skipButton->setObjectName(QStringLiteral("updateSkipButton"));
    m_retryButton = box->addButton(utils::tr(QStringLiteral("updates.button.retry")), QDialogButtonBox::ActionRole);
    m_retryButton->setObjectName(QStringLiteral("updateRetryButton"));
    stripDialogButtonIcons(box);
    connect(box, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_pageButton, &QPushButton::clicked, this, [this]() { QDesktopServices::openUrl(m_release.pageUrl); });
    connect(m_skipButton, &QPushButton::clicked, this, &UpdateDialog::skipVersion);
    connect(m_retryButton, &QPushButton::clicked, this, &UpdateDialog::startCheck);
    layout->addWidget(box);

    m_checker = new engine::UpdateChecker(m_context.checker, this);
    connect(m_checker, &engine::UpdateChecker::finished, this, &UpdateDialog::showResult);
    connect(m_checker, &engine::UpdateChecker::failed, this, &UpdateDialog::showError);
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
    engine::UpdateCheckRequest request;
    request.currentVersion = m_context.currentVersion;
    request.includeBetas = m_context.includeBetas;
    request.skippedVersion = core::loadUpdateState(m_context.stateFile).skippedVersion;
    m_checker->check(request);
}

void UpdateDialog::showResult(const engine::UpdateCheckResult &result)
{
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
