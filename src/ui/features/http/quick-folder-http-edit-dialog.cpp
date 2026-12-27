#include "ui/features/http/quick-folder-http-edit-dialog.h"

#include <QDialogButtonBox>
#include <QFrame>
#include <QJsonDocument>
#include <QScrollArea>
#include <QVBoxLayout>

#include "ui/features/http/http-defaults-editor-widget.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/editor-footer.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

QuickFolderHttpEditDialog::QuickFolderHttpEditDialog(const QString &folderName, const core::HttpDefaults &defaults,
                                                     QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(utils::tr(QStringLiteral("quick_body_editor.title")).arg(folderName));
    resize(980, 680);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto *scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    m_editor = new HttpDefaultsEditorWidget(scroll);
    m_editor->setContentsMargins(utils::tokens::space(3), utils::tokens::space(3),
                                 utils::tokens::space(3), utils::tokens::space(3));
    m_editor->setDefaults(defaults);
    scroll->setWidget(m_editor);
    layout->addWidget(scroll, 1);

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
