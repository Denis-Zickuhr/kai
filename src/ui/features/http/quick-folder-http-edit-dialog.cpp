#include "ui/features/http/quick-folder-http-edit-dialog.h"

#include <QDialogButtonBox>
#include <QJsonDocument>
#include <QVBoxLayout>

#include "ui/features/http/http-defaults-editor-widget.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/editor-footer.h"
#include "ui/shared/section-nav.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

QuickFolderHttpEditDialog::QuickFolderHttpEditDialog(const QString &folderName, const core::HttpDefaults &defaults,
                                                     QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(utils::tr(QStringLiteral("quick_body_editor.title")).arg(folderName));
    resize(760, 560);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    // Uma seção só: o mesmo desenho dos demais editores, com a guia escondida.
    auto *nav = new SectionNav(this);
    auto *pageLayout = nav->addSection(utils::tr(QStringLiteral("folder.tab.http")));
    m_editor = new HttpDefaultsEditorWidget(nav);
    m_editor->setDefaults(defaults);
    pageLayout->addWidget(m_editor);
    nav->setCurrentRow(0);
    layout->addWidget(nav, 1);

    m_footer = new EditorFooter(this, QStringLiteral("commands_http"));
    connect(m_footer->buttons(), &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(m_footer->buttons(), &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(m_footer);
    centerOnParent(this);
}

void QuickFolderHttpEditDialog::setApplyHandler(std::function<bool(const core::HttpDefaults &)> handler)
{
    m_footer->setApply([this]() { return QJsonDocument(defaults().toJson()).toJson(QJsonDocument::Compact); },
                       [this, handler]() { return handler(defaults()); });
}

core::HttpDefaults QuickFolderHttpEditDialog::defaults() const
{
    return m_editor->defaults();
}

} // namespace kai::ui
