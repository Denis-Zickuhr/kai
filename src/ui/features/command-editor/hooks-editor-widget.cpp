#include "ui/features/command-editor/hooks-editor-widget.h"

#include "ui/shared/hook-phase-chip.h"

#include "ui/shared/dialog-utils.h"
#include "ui/shared/draggable-table-widget.h"
#include "ui/shared/table-utils.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QAbstractItemView>
#include <QCheckBox>
#include <QRadioButton>
#include <QComboBox>
#include <QCompleter>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSet>
#include <QVBoxLayout>

namespace kai::ui {
namespace tk = utils::tokens;

namespace {

constexpr int kColDrag = 0;
constexpr int kColName = 1;
constexpr int kColPhases = 2;
constexpr int kColActions = 3;

// Ordem única a partir das três listas, respeitando a ordem relativa de cada uma; se elas se contradizem, vale a
// primeira lista que ainda tiver itens.
QStringList mergedOrder(QVector<QStringList> lists)
{
    QStringList order;
    for (;;) {
        QString pick;
        QString fallback;
        for (const QStringList &list : std::as_const(lists)) {
            if (list.isEmpty()) continue;
            const QString head = list.first();
            if (fallback.isEmpty()) fallback = head;
            bool blocked = false;
            for (const QStringList &other : std::as_const(lists)) {
                blocked = blocked || other.indexOf(head) > 0;
            }
            if (!blocked) {
                pick = head;
                break;
            }
        }
        if (pick.isEmpty()) pick = fallback;
        if (pick.isEmpty()) return order;
        order << pick;
        for (QStringList &list : lists) list.removeAll(pick);
    }
}

// Comando KIP não pode ser hook (spec 11 §15): o formulário nem o oferece.
QVector<core::Command> withoutKipCommands(const QVector<core::Command> &commands)
{
    QVector<core::Command> out;
    for (const core::Command &c : commands) {
        if (!core::showsKipView(c)) out.append(c);
    }
    return out;
}

} // namespace

HooksEditorWidget::HooksEditorWidget(QWidget *parent)
    : QWidget(parent)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_table = new DraggableTableWidget(0, 4, this);
    configureTable(m_table, {
        {QString(), dragHandleColumnWidth(), false},
        {QString(), 240, true},
        {QString(), 220, false},
        {QString(), rowActionsColumnWidth(), false},
    });
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    // Linhas limpas: sem divisórias nem moldura própria (o cartão já delimita), com o canto da preferência do usuário.
    m_table->setShowGrid(false);
    m_table->setFrameShape(QFrame::NoFrame);
    m_table->setStyleSheet(QStringLiteral("QTableWidget { border: none; border-radius: %1px; }").arg(tk::radiusSm()));
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->horizontalHeader()->setVisible(false);
    m_table->horizontalHeader()->setStretchLastSection(false);
    m_table->horizontalHeader()->setSectionResizeMode(kColName, QHeaderView::Stretch);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(standardRowHeight());
    m_table->setMinimumHeight(200);
    connect(m_table, &DraggableTableWidget::rowMoved, this, &HooksEditorWidget::moveRow);
    connect(m_table, &QTableWidget::cellDoubleClicked, this, [this](int row, int) {
        if (row < 0 || row >= m_rows.size()) return;
        Row edited = m_rows.at(row);
        if (editRow(edited, row)) {
            m_rows[row] = edited;
            m_edited = true;
            rebuildTable();
        }
    });
    layout->addWidget(m_table);
}

void HooksEditorWidget::setAvailableCommands(const QVector<core::Command> &availableCommands)
{
    m_availableCommands = withoutKipCommands(availableCommands);
    rebuildTable();
}

void HooksEditorWidget::setAllAvailableCommands(const QVector<core::Command> &allCommands)
{
    m_allCommands = withoutKipCommands(allCommands);
    rebuildTable();
}

QVector<core::Command> HooksEditorWidget::candidates() const
{
    QVector<core::Command> out = m_availableCommands;
    QSet<QString> seen;
    for (const core::Command &c : std::as_const(out)) seen.insert(c.id);
    for (const core::Command &c : m_allCommands) {
        if (!seen.contains(c.id)) out << c;
    }
    return out;
}

QString HooksEditorWidget::commandName(const QString &id) const
{
    for (const core::Command &c : candidates()) {
        if (c.id == id) return c.name;
    }
    return id;
}

void HooksEditorWidget::setHooks(const core::Hooks &hooks)
{
    m_original = hooks;
    m_edited = false;
    m_rows.clear();
    for (const QString &id : mergedOrder({hooks.pre, hooks.post, hooks.cleanup})) {
        m_rows.append({id, hooks.pre.contains(id), hooks.post.contains(id), hooks.cleanup.contains(id),
                       hooks.hidden.contains(id), hooks.expanded.contains(id)});
    }
    rebuildTable();
}

core::Hooks HooksEditorWidget::hooks() const
{
    if (!m_edited) return m_original;
    core::Hooks out;
    for (const Row &row : m_rows) {
        if (row.pre) out.pre << row.commandId;
        if (row.post) out.post << row.commandId;
        if (row.cleanup) out.cleanup << row.commandId;
        if (row.hidden) out.hidden << row.commandId;
        if (row.expanded) out.expanded << row.commandId;
    }
    return out;
}

int HooksEditorWidget::totalCount() const
{
    int count = 0;
    for (const Row &row : m_rows) count += int(row.pre) + int(row.post) + int(row.cleanup);
    return count;
}

void HooksEditorWidget::moveRow(int fromRow, int toRow)
{
    if (fromRow < 0 || fromRow >= m_rows.size() || toRow < 0) return;
    int insertAt = (toRow > fromRow) ? toRow - 1 : toRow;
    insertAt = qBound(0, insertAt, m_rows.size() - 1);
    if (insertAt == fromRow) return;
    const Row moved = m_rows.takeAt(fromRow);
    m_rows.insert(insertAt, moved);
    m_edited = true;
    rebuildTable();
    m_table->setCurrentCell(insertAt, kColName);
}

void HooksEditorWidget::removeRow(int row)
{
    if (row < 0 || row >= m_rows.size()) return;
    m_rows.remove(row);
    m_edited = true;
    rebuildTable();
}

void HooksEditorWidget::rebuildTable()
{
    m_table->setRowCount(0);
    m_table->setRowCount(m_rows.size());
    int phasesWidth = 0;
    for (int i = 0; i < m_rows.size(); ++i) {
        const Row &row = m_rows.at(i);
        m_table->setCellWidget(i, kColDrag, makeDragHandleCell(m_table));
        auto *name = new QTableWidgetItem(commandName(row.commandId));
        name->setFlags(name->flags() & ~Qt::ItemIsEditable);
        m_table->setItem(i, kColName, name);

        auto *chips = new QWidget(m_table);
        chips->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *chipsLayout = new QHBoxLayout(chips);
        chipsLayout->setContentsMargins(0, 0, tk::space(2), 0);
        chipsLayout->setSpacing(tk::space(1));
        chipsLayout->addStretch(1);
        if (row.pre) chipsLayout->addWidget(makeHookPhaseChip(HookPhase::Pre, chips), 0, Qt::AlignVCenter);
        if (row.post) chipsLayout->addWidget(makeHookPhaseChip(HookPhase::Post, chips), 0, Qt::AlignVCenter);
        if (row.cleanup) chipsLayout->addWidget(makeHookPhaseChip(HookPhase::Cleanup, chips), 0, Qt::AlignVCenter);
        m_table->setCellWidget(i, kColPhases, chips);
        // A coluna segue os chips (três fases não cabem num valor fixo).
        int needed = tk::space(8); // margem do layout + recuo da célula no tema
        const auto labels = chips->findChildren<QLabel *>();
        for (const QLabel *chip : labels) needed += chip->minimumWidth() + tk::space(1);
        phasesWidth = qMax(phasesWidth, needed);

        m_table->setCellWidget(i, kColActions, makeRowActionsCell(m_table,
            [this, i]() {
                Row edited = m_rows.at(i);
                if (editRow(edited, i)) {
                    m_rows[i] = edited;
                    m_edited = true;
                    rebuildTable();
                }
            },
            [this, i]() { removeRow(i); }));
    }
    if (phasesWidth > 0) m_table->setColumnWidth(kColPhases, phasesWidth);
    emit changed();
}

void HooksEditorWidget::handleAddRowClicked()
{
    Row row;
    row.pre = true;
    if (editRow(row, -1)) {
        m_rows.append(row);
        m_edited = true;
        rebuildTable();
    }
}

bool HooksEditorWidget::editRow(Row &row, int index)
{
    QDialog dialog(this);
    dialog.setWindowTitle(utils::tr(QStringLiteral("hooks_editor.form.title")));
    auto *layout = new QVBoxLayout(&dialog);
    layout->setSpacing(tk::space(2));

    auto addLabel = [&](const QString &key) {
        auto *label = new QLabel(utils::tr(key).toUpper(), &dialog);
        label->setProperty("kaiRole", QStringLiteral("caption"));
        layout->addWidget(label);
    };

    addLabel(QStringLiteral("hooks_editor.form.command"));
    auto *commandField = new QComboBox(&dialog);
    commandField->setEditable(true);
    commandField->setInsertPolicy(QComboBox::NoInsert);
    // Um comando aparece numa linha só: as fases dele são marcadas juntas.
    QSet<QString> used;
    for (int i = 0; i < m_rows.size(); ++i) {
        if (i != index) used.insert(m_rows.at(i).commandId);
    }
    for (const core::Command &c : candidates()) {
        if (!used.contains(c.id)) commandField->addItem(c.name, c.id);
    }
    commandField->completer()->setCompletionMode(QCompleter::PopupCompletion);
    commandField->completer()->setFilterMode(Qt::MatchContains);
    if (!row.commandId.isEmpty()) {
        if (commandField->findData(row.commandId) < 0) commandField->addItem(commandName(row.commandId), row.commandId);
        commandField->setCurrentIndex(commandField->findData(row.commandId));
    }
    layout->addWidget(commandField);

    addLabel(QStringLiteral("hooks_editor.form.phases"));
    auto makeCheck = [&](const QString &key, bool checked) {
        auto *box = new QCheckBox(utils::tr(key), &dialog);
        box->setChecked(checked);
        layout->addWidget(box);
        return box;
    };
    QCheckBox *pre = makeCheck(QStringLiteral("hooks_editor.tag.pre"), row.pre);
    QCheckBox *post = makeCheck(QStringLiteral("hooks_editor.tag.post"), row.post);
    QCheckBox *cleanup = makeCheck(QStringLiteral("hooks_editor.tag.cleanup"), row.cleanup);
    cleanup->setToolTip(utils::tr(QStringLiteral("hooks_editor.cleanup.tip")));
    // Só um dos três vale: radios.
    addLabel(QStringLiteral("hooks_editor.form.display"));
    auto makeRadio = [&](const QString &key, bool checked) {
        auto *radio = new QRadioButton(utils::tr(key), &dialog);
        radio->setChecked(checked);
        layout->addWidget(radio);
        return radio;
    };
    makeRadio(QStringLiteral("hooks_editor.form.collapsed"), !row.hidden && !row.expanded);
    QRadioButton *expanded = makeRadio(QStringLiteral("hooks_editor.form.expanded"), row.expanded && !row.hidden);
    QRadioButton *hidden = makeRadio(QStringLiteral("hooks_editor.form.hidden"), row.hidden);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    stripDialogButtonIcons(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    auto validate = [=]() {
        buttons->button(QDialogButtonBox::Ok)->setEnabled(
            commandField->findText(commandField->currentText()) >= 0
            && (pre->isChecked() || post->isChecked() || cleanup->isChecked()));
    };
    validate();
    connect(commandField, &QComboBox::currentTextChanged, &dialog, validate);
    for (QCheckBox *box : {pre, post, cleanup}) connect(box, &QCheckBox::toggled, &dialog, validate);

    dialog.setMinimumWidth(420);
    dialog.adjustSize();
    centerOnParent(&dialog);
    if (dialog.exec() != QDialog::Accepted) return false;

    row.commandId = commandField->itemData(commandField->findText(commandField->currentText())).toString();
    row.pre = pre->isChecked();
    row.post = post->isChecked();
    row.cleanup = cleanup->isChecked();
    row.hidden = hidden->isChecked();
    row.expanded = expanded->isChecked();
    return true;
}

} // namespace kai::ui
