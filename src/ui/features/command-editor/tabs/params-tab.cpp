#include "ui/features/command-editor/command-editor-dialog.h"

#include "ui/shared/section-nav.h"

#include "ui/shared/collapsible-section-card.h"
#include "ui/features/command-editor/parameter-editor-widget.h"
#include "utils/translation-manager.h"

#include <QVBoxLayout>
#include <QListWidget>

namespace kai::ui {

// Parâmetros compartilhados entre Shell e HTTP ({{param}} no path/URL, body e headers). O card só
// decide entre o estado vazio e a tabela do ParameterEditorWidget.
void CommandEditorDialog::buildParamsTab()
{
    auto *paramsLayout = addNavPage(utils::tr(QStringLiteral("command.tab.params")), utils::tr(QStringLiteral("editor.group.basic")));
    const int paramsNavRow = m_sideNav->count() - 1;
    auto *paramsCard = new CollapsibleSectionCard(utils::tr(QStringLiteral("command.group.params")), this);
    paramsCard->setEmptyStateText(utils::tr(QStringLiteral("params.empty_state")));
    paramsCard->setActionButtonText(utils::tr(QStringLiteral("params.add")));
    m_paramsEditor = new ParameterEditorWidget(paramsCard);
    paramsCard->setBody(m_paramsEditor);
    connect(paramsCard, &CollapsibleSectionCard::actionTriggered,
            m_paramsEditor, &ParameterEditorWidget::handleAddRowClicked);
    connect(m_paramsEditor, &ParameterEditorWidget::changed, this, [this, paramsCard, paramsNavRow]() {
        const int count = m_paramsEditor->parameters().size();
        paramsCard->setCount(count);
        bindNavItemCount(paramsNavRow, utils::tr(QStringLiteral("command.tab.params")), count);
    });
    paramsCard->setCount(0); // sincronizado de verdade após setParameters() (comando existente, ver setupUi)
    paramsCard->setExpanded(true, false);
    paramsCard->setExpanded(true, false);
    paramsLayout->addWidget(paramsCard);
}

void CommandEditorDialog::setAvailableCollections(const QVector<core::Collection> &collections)
{
    if (!m_paramsEditor) {
        return;
    }
    // Injeta as coleções reconstruindo a partir dos params ORIGINAIS (m_originalParams): no construtor
    // setParameters rodou sem coleções, e reler a tabela perderia o collectionId escolhido.
    QVector<core::Parameter> params = m_originalParams;
    if (params.isEmpty()) {
        params = m_paramsEditor->parameters();
    }
    m_paramsEditor->setAvailableCollections(collections);
    m_paramsEditor->setParameters(params);
}

} // namespace kai::ui
