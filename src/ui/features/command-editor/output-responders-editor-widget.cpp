#include "ui/features/command-editor/output-responders-editor-widget.h"

#include "ui/shared/table-utils.h"
#include "ui/features/command-editor/responder-dialog.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QHeaderView>
#include <QCheckBox>
#include <QToolButton>
#include <QColor>
#include <QAbstractItemView>

namespace kai::ui {

namespace {
// Tabela somente leitura: 0=Nome, 1=Ações (lápis/lixeira inline); o resto edita-se no formulário.
constexpr int kOrColName = 0;
constexpr int kOrColActions = 1;
constexpr int kOrColumnCount = 2;
} // namespace

OutputRespondersEditorWidget::OutputRespondersEditorWidget(QWidget *parent)
    : QWidget(parent)
{
    setupUi();
}

void OutputRespondersEditorWidget::setupUi()
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    m_table = new QTableWidget(0, kOrColumnCount, this);
    configureTable(m_table, {
        {utils::tr(QStringLiteral("responders.col.name")), 240, true},
        {QString(), rowActionsColumnWidth(), false},
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setVisible(false);
    m_table->horizontalHeader()->setSectionResizeMode(kOrColName, QHeaderView::Stretch);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row >= 0 && row < m_responders.size() && editRowViaForm(row)) {
            rebuildTable();
        }
    });
    layout->addWidget(m_table);
}

void OutputRespondersEditorWidget::rebuildTable()
{
    // Zera antes de repopular (ícone fantasma; ver ParameterEditorWidget::rebuildTable).
    m_table->setRowCount(0);
    m_table->setRowCount(m_responders.size());
    for (int row = 0; row < m_responders.size(); ++row) {
        const core::OutputResponder &r = m_responders.at(row);
        auto makeItem = [](const QString &text) {
            auto *item = new QTableWidgetItem(text);
            item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            return item;
        };
        // Só o nome é listado. Se desabilitado, sinaliza entre parênteses.
        const QString shown = r.enabled ? r.name
            : QStringLiteral("%1  (%2)").arg(r.name, utils::tr(QStringLiteral("responders.disabled_tag")));
        m_table->setItem(row, kOrColName, makeItem(shown));

        m_table->setCellWidget(row, kOrColActions, makeRowActionsCell(m_table,
            [this, row]() { if (editRowViaForm(row)) rebuildTable(); },
            [this, row]() { removeResponderAt(row); }));
    }
    emit changed();
}

void OutputRespondersEditorWidget::removeResponderAt(int row)
{
    if (row < 0 || row >= m_responders.size()) {
        return;
    }
    m_responders.remove(row);
    rebuildTable();
}

void OutputRespondersEditorWidget::setResponders(const QVector<core::OutputResponder> &responders)
{
    m_responders = responders;
    rebuildTable();
}

QVector<core::OutputResponder> OutputRespondersEditorWidget::responders() const
{
    QVector<core::OutputResponder> result;
    for (const core::OutputResponder &r : m_responders) {
        // Sem nome, o responsor não entra na lista salva.
        if (!r.name.trimmed().isEmpty()) {
            result.append(r);
        }
    }
    return result;
}

void OutputRespondersEditorWidget::handleAddRowClicked()
{
    m_responders.append(core::OutputResponder{});
    const int row = m_responders.size() - 1;
    if (editRowViaForm(row)) {
        rebuildTable();
    } else {
        m_responders.remove(row);
    }
}

bool OutputRespondersEditorWidget::editRowViaForm(int row)
{
    if (row < 0 || row >= m_responders.size()) {
        return false;
    }
    ResponderDialog dialog(m_responders.at(row), this);
    if (dialog.exec() != QDialog::Accepted) {
        return false;
    }
    m_responders[row] = dialog.responder();
    return true;
}

void OutputRespondersEditorWidget::handleRemoveRowClicked()
{
    // Sem uso interno (a exclusão é o ícone inline); mantido público por compatibilidade.
    removeResponderAt(m_table->currentRow());
}

} // namespace kai::ui
