#include "ui/features/http/quick-http-edit-dialog.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QJsonDocument>
#include <QPushButton>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTabBar>
#include <QVBoxLayout>

#include "ui/features/http/http-auth-editor-widget.h"
#include "ui/features/http/http-body-editor-widget.h"
#include "ui/features/http/http-entries-editor-widget.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/editor-footer.h"
#include "ui/shared/identification-chips.h"
#include "ui/shared/tab-bar-style.h"
#include "ui/shared/token-style.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

QuickHttpEditDialog::QuickHttpEditDialog(const QString &commandName, const core::HttpConfig &config, QWidget *parent)
    : QDialog(parent)
    , m_original(config)
{
    setWindowTitle(utils::tr(QStringLiteral("quick_body_editor.title")).arg(commandName));
    resize(980, 680);
    namespace tk = utils::tokens;

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Cabeçalho: a requisição (método + URL) e as guias, num plano mais claro que o do conteúdo.
    auto *header = new QWidget(this);
    header->setObjectName(QStringLiteral("quickHeader"));
    header->setAttribute(Qt::WA_StyledBackground, true);
    auto *headerLayout = new QVBoxLayout(header);
    headerLayout->setContentsMargins(tk::space(3), tk::space(3), tk::space(3), 0);
    headerLayout->setSpacing(tk::space(2));

    auto *row = new QHBoxLayout();
    row->setSpacing(tk::space(2));
    m_method = new QComboBox(header);
    m_method->setObjectName(QStringLiteral("quickMethod"));
    m_method->addItems({QStringLiteral("GET"), QStringLiteral("POST"), QStringLiteral("PUT"), QStringLiteral("PATCH"),
                        QStringLiteral("DELETE"), QStringLiteral("QUERY"), QStringLiteral("HEAD"), QStringLiteral("OPTIONS")});
    m_method->setEditable(true);
    m_method->setInsertPolicy(QComboBox::NoInsert);
    m_method->setMinimumWidth(130);
    m_method->setCurrentText(config.methodName());
    m_method->setToolTip(utils::tr(QStringLiteral("command.field.method")));
    row->addWidget(m_method);
    m_url = new QLineEdit(config.url, header);
    m_url->setObjectName(QStringLiteral("quickUrl"));
    m_url->setPlaceholderText(utils::tr(QStringLiteral("command.field.url")));
    row->addWidget(m_url, 1);
    headerLayout->addLayout(row);

    m_tabs = new QTabBar(header);
    m_tabs->setDrawBase(false);
    m_tabs->setExpanding(false);
    m_tabs->setStyleSheet(flatTabBarQss(standardTabBarHeight()));
    for (const char *key : {"command.group.body", "http.group.query", "command.group.headers", "http.group.auth"}) {
        m_tabs->addTab(utils::tr(QString::fromLatin1(key)));
    }
    headerLayout->addWidget(m_tabs, 0, Qt::AlignLeft);
    layout->addWidget(header);

    bindTokenStyle(header, []() {
        namespace tk = utils::tokens;
        return QStringLiteral(
            "QWidget#quickHeader { background-color: %1; border-bottom: 1px solid %2; }"
            "QWidget#quickHeader QLineEdit#quickUrl { background-color: %3; border: 1px solid %4; border-radius: %5px; }"
            "QWidget#quickHeader QLineEdit#quickUrl:focus { border: 1px solid %6; }")
            .arg(tk::surface(), tk::borderColor(), tk::bg(), tk::borderColor())
            .arg(tk::radiusMdForHeight(tk::controlHeight()))
            .arg(tk::accent());
    });

    // Conteúdo: uma página por guia, ocupando a janela.
    auto *pages = new QStackedWidget(this);
    auto addPage = [pages](QWidget *content, bool fill) {
        auto *page = new QWidget(pages);
        auto *pageLayout = new QVBoxLayout(page);
        pageLayout->setContentsMargins(utils::tokens::space(3), utils::tokens::space(3),
                                       utils::tokens::space(3), utils::tokens::space(3));
        pageLayout->addWidget(content, fill ? 1 : 0);
        if (!fill) {
            pageLayout->addStretch(1);
        }
        pages->addWidget(page);
    };
    auto scrolled = [pages](QWidget *content) {
        auto *scroll = new QScrollArea(pages);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        content->setParent(scroll);
        scroll->setWidget(content);
        return scroll;
    };

    m_body = new HttpBodyEditorWidget(pages);
    m_body->setConfig(config);
    m_body->setLabelVisible(false);
    m_body->setFillHeight();
    addPage(m_body, true);

    auto makeEntries = [&](const QVector<core::HttpEntry> &entries) {
        auto *editor = new HttpEntriesEditorWidget;
        editor->setEntries(entries);
        connect(editor, &HttpEntriesEditorWidget::changed, this, [this]() { updateTabTitles(); });
        addPage(scrolled(editor), true);
        return editor;
    };
    m_query = makeEntries(config.queryParams);
    m_headers = makeEntries(config.headers);

    m_auth = new HttpAuthEditorWidget(/*allowInherit=*/true, pages);
    m_auth->setAuth(config.auth);
    addPage(m_auth, false);

    connect(m_tabs, &QTabBar::currentChanged, pages, &QStackedWidget::setCurrentIndex);
    connect(m_method, &QComboBox::currentTextChanged, this, [this]() { updateMethodColor(); });
    updateTabTitles();
    updateMethodColor();
    layout->addWidget(pages, 1);

    m_footer = new EditorFooter(this, QStringLiteral("commands_http"));
    connect(m_footer->buttons(), &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_footer->buttons(), &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(m_footer);
    centerOnParent(this);
}

void QuickHttpEditDialog::setApplyHandler(std::function<bool(const core::HttpConfig &)> handler)
{
    m_footer->setApply([this]() { return QJsonDocument(config().toJson()).toJson(QJsonDocument::Compact); },
                       [this, handler]() { return handler(config()); });
}

void QuickHttpEditDialog::updateTabTitles()
{
    if (!m_query || !m_headers) {
        return; // ainda montando as páginas
    }
    auto titled = [](const QString &key, int count) {
        const QString base = utils::tr(key);
        return count > 0 ? QStringLiteral("%1 (%2)").arg(base, QString::number(count)) : base;
    };
    m_tabs->setTabText(1, titled(QStringLiteral("http.group.query"), m_query->count()));
    m_tabs->setTabText(2, titled(QStringLiteral("command.group.headers"), m_headers->count()));
}

void QuickHttpEditDialog::updateMethodColor()
{
    namespace tk = utils::tokens;
    const QColor color = httpVerbChipColor(m_method->currentText());
    const QString rgb = QStringLiteral("%1, %2, %3").arg(color.red()).arg(color.green()).arg(color.blue());
    // Chip na cor do verbo. O campo interno zera a altura mínima e o recuo do QSS global de QLineEdit, que
    // empurravam o texto para fora da caixa.
    m_method->setStyleSheet(QStringLiteral(
        "QComboBox { background-color: rgba(%1, 45); border: 1px solid rgba(%1, 150); border-radius: %2px;"
        " color: %3; font-weight: 700; }"
        "QComboBox:focus { border: 1px solid %3; }"
        "QComboBox QLineEdit { min-height: 0px; margin: 0px; padding: 0px; border: none; background: transparent;"
        " color: %3; font-weight: 700; }")
        .arg(rgb)
        .arg(tk::radiusMdForHeight(tk::controlHeight()))
        .arg(color.name()));
}

core::HttpConfig QuickHttpEditDialog::config() const
{
    core::HttpConfig config = m_original;
    config.setMethodName(m_method->currentText());
    config.url = m_url->text();
    config.queryParams = m_query->entries();
    config.headers = m_headers->entries();
    config.auth = m_auth->auth();
    m_body->applyTo(config);
    return config;
}

void QuickHttpEditDialog::setAcceptText(const QString &text)
{
    m_footer->buttons()->button(QDialogButtonBox::Ok)->setText(text);
}

} // namespace kai::ui
