#include "ui/shared/section-nav.h"

#include <QAbstractButton>
#include <QComboBox>
#include <QFrame>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>

#include "ui/shared/lucide-icons.h"
#include "ui/shared/paged-dialog/page-tree.h"
#include "ui/shared/paged-dialog/search-highlight.h"
#include "ui/shared/search-line-edit.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {
constexpr int kTreeWidth = 200;
constexpr int kTallSectionHeight = 420; // seções sem rolagem própria, quando dividem a folha
} // namespace

SectionNav::SectionNav(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("sectionNav"));
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto *splitter = new QSplitter(Qt::Horizontal, this);
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(3);
    outer->addWidget(splitter);

    m_side = new QWidget(splitter);
    m_side->setObjectName(QStringLiteral("sectionNavSide"));
    m_side->setAttribute(Qt::WA_StyledBackground, true);
    m_side->setMinimumWidth(170);
    auto *sideLayout = new QVBoxLayout(m_side);
    sideLayout->setContentsMargins(8, 8, 4, 8);
    sideLayout->setSpacing(tk::space(2));
    m_search = new SearchLineEdit(m_side);
    m_search->setObjectName(QStringLiteral("sectionSearch"));
    m_search->setPlaceholderText(utils::tr(QStringLiteral("paged.search.placeholder")));
    m_search->installEventFilter(this);
    sideLayout->addWidget(m_search);
    m_model = new QStandardItemModel(this);
    m_filter = new PageFilterModel(this);
    m_filter->setRecursiveFilteringEnabled(true);
    m_filter->setSourceModel(m_model);
    m_tree = new PageTree(m_side);
    m_tree->setModel(m_filter);
    sideLayout->addWidget(m_tree, 1);

    auto *right = new QWidget(splitter);
    right->setObjectName(QStringLiteral("sectionNavRight"));
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(4, 8, 8, 0);
    rightLayout->setSpacing(tk::space(2));
    m_header = new QHBoxLayout();
    m_header->setSpacing(tk::space(2));
    const auto arrow = [this, right](const QString &icon, const QString &tip, int step) {
        auto *button = new QToolButton(right);
        button->setIcon(LucideIcons::icon(icon, QColor(tk::mutedFg()), 16));
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        connect(button, &QToolButton::clicked, this, [this, step]() {
            for (int at = m_historyAt + step; at >= 0 && at < m_history.size(); at += step) {
                if (!isRowHidden(m_history.at(at))) {
                    m_historyAt = at;
                    select(m_history.at(at), true, false);
                    return;
                }
            }
        });
        m_header->addWidget(button);
        return button;
    };
    m_back = arrow(QStringLiteral("arrow-left"), utils::tr(QStringLiteral("paged.back")), -1);
    m_back->setObjectName(QStringLiteral("sectionBack"));
    m_forward = arrow(QStringLiteral("arrow-right"), utils::tr(QStringLiteral("paged.forward")), 1);
    m_forward->setObjectName(QStringLiteral("sectionForward"));
    m_crumb = new QLabel(right);
    m_crumb->setObjectName(QStringLiteral("sectionCrumb"));
    m_header->addSpacing(tk::space(2));
    m_header->addWidget(m_crumb);
    m_header->addStretch(1);
    rightLayout->addLayout(m_header);
    m_stack = new QStackedWidget(right);
    m_stack->setObjectName(QStringLiteral("sectionNavPages"));
    m_empty = new QLabel(utils::tr(QStringLiteral("paged.nothing_found")), m_stack);
    m_empty->setObjectName(QStringLiteral("sectionEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_stack->addWidget(m_empty);
    rightLayout->addWidget(m_stack, 1);

    splitter->addWidget(m_side);
    splitter->addWidget(right);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({kTreeWidth, 700});

    connect(m_search, &QLineEdit::textChanged, this, &SectionNav::runSearch);
    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]() {
        m_search->setFocus(Qt::ShortcutFocusReason);
        m_search->selectAll();
    });
    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current) {
                if (!m_syncing && current.isValid() && !current.data(page_tree::kGroupRole).toBool()) {
                    select(current.data(page_tree::kIdRole).toString().toInt(), true, true);
                }
            });
    connect(m_tree, &PageTree::groupClicked, this, [this](const QModelIndex &group) {
        const QModelIndex first = m_filter->index(0, 0, group);
        if (first.isValid()) {
            select(first.data(page_tree::kIdRole).toString().toInt(), true, true);
        }
    });
    applyStyle();
}

void SectionNav::applyStyle()
{
    setStyleSheet(QStringLiteral(
        "#sectionNavSide { background: %5; } #sectionNavSide QTreeView { background: transparent; }"
        "#sectionNavRight, #sectionNavPages, #sectionNavPages QScrollArea, #sectionNavPages QScrollArea > QWidget,"
        " #sectionNavPages QWidget#sectionSheet, #sectionNavPages QWidget#sectionHost,"
        " #sectionNavPages QWidget#sectionHeader, #sectionNavPages QWidget#sectionContent { background: transparent; }"
        "QLabel#sectionCrumb { background: transparent; color: %2; }"
        "QLabel#sectionEmpty { background: transparent; color: %2; }"
        "QLabel#sectionTitle { background: transparent; color: %3; font-size: %4pt; font-weight: 700; }"
        "QFrame#sectionLine { background: %1; border: none; border-radius: 0px; }")
        .arg(tk::borderColor(), tk::mutedFg(), tk::accent())
        .arg(tk::fontSizePt() + 3)
        .arg(QColor(tk::bg()).darker(125).name()));
}

QVBoxLayout *SectionNav::addSection(const QString &title, const QString &groupTitle, bool scrolls)
{
    const int row = count();
    Section s;
    s.title = title;
    s.groupTitle = groupTitle;
    s.scrolls = scrolls;

    const QString key = groupTitle.isEmpty() ? QStringLiteral("#%1").arg(row) : groupTitle;
    s.sheet = m_sheets.value(key);
    if (!s.sheet) {
        s.sheet = new QScrollArea(m_stack);
        s.sheet->setWidgetResizable(true);
        s.sheet->setFrameShape(QFrame::NoFrame);
        s.sheet->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        auto *sheetContent = new QWidget();
        sheetContent->setObjectName(QStringLiteral("sectionSheet"));
        auto *column = new QVBoxLayout(sheetContent);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(tk::space(3));
        column->addStretch(0);
        s.sheet->setWidget(sheetContent);
        m_stack->addWidget(s.sheet);
        m_sheets.insert(key, s.sheet);
        const QScrollArea *sheet = s.sheet;
        connect(s.sheet->verticalScrollBar(), &QScrollBar::valueChanged, this, [this, sheet]() { followScroll(sheet); });
    }
    s.column = static_cast<QVBoxLayout *>(s.sheet->widget()->layout());

    s.host = new QWidget(s.sheet->widget());
    s.host->setObjectName(QStringLiteral("sectionHost"));
    auto *hostLayout = new QVBoxLayout(s.host);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);
    s.header = new QWidget(s.host);
    s.header->setObjectName(QStringLiteral("sectionHeader"));
    auto *headerLayout = new QHBoxLayout(s.header);
    headerLayout->setContentsMargins(16, 8, 16, 0);
    headerLayout->setSpacing(tk::space(3));
    s.headerText = new QLabel(title, s.header);
    s.headerText->setObjectName(QStringLiteral("sectionTitle"));
    headerLayout->addWidget(s.headerText);
    auto *line = new QFrame(s.header);
    line->setObjectName(QStringLiteral("sectionLine"));
    line->setFixedHeight(2);
    headerLayout->addWidget(line, 1);
    hostLayout->addWidget(s.header);
    s.content = new QWidget(s.host);
    s.content->setObjectName(QStringLiteral("sectionContent"));
    auto *content = new QVBoxLayout(s.content);
    content->setContentsMargins(16, 8, 16, 8);
    content->setSpacing(12);
    hostLayout->addWidget(s.content, 1);
    s.column->insertWidget(s.column->count() - 1, s.host);

    s.item = new QStandardItem(title);
    s.item->setData(QString::number(row), page_tree::kIdRole);
    s.item->setData(false, page_tree::kGroupRole);
    s.item->setSizeHint(QSize(0, 28));
    if (groupTitle.isEmpty()) {
        m_model->appendRow(s.item);
    } else {
        QStandardItem *group = m_groups.value(groupTitle);
        if (!group) {
            group = new QStandardItem(groupTitle);
            group->setData(QStringLiteral("g:") + groupTitle, page_tree::kIdRole);
            group->setData(true, page_tree::kGroupRole);
            group->setSizeHint(QSize(0, 28));
            m_model->appendRow(group);
            m_groups.insert(groupTitle, group);
        }
        group->appendRow(s.item);
    }
    m_sections.append(s);
    scheduleRefresh();
    return content;
}

void SectionNav::addHeaderWidget(QWidget *widget)
{
    m_header->addWidget(widget);
}

QString SectionNav::text(int row) const
{
    return row >= 0 && row < count() ? m_sections.at(row).title : QString();
}

void SectionNav::setText(int row, const QString &text)
{
    if (row < 0 || row >= count()) {
        return;
    }
    Section &s = m_sections[row];
    s.title = text;
    s.headerText->setText(text);
    s.item->setText(text);
    updateHeader();
}

bool SectionNav::isRowHidden(int row) const
{
    return row < 0 || row >= count() || m_sections.at(row).hidden;
}

void SectionNav::setRowHidden(int row, bool hidden)
{
    if (row < 0 || row >= count() || m_sections.at(row).hidden == hidden) {
        return;
    }
    m_sections[row].hidden = hidden;
    refresh();
}

void SectionNav::setCurrentRow(int row)
{
    if (row >= 0 && row < count()) {
        refresh();
        select(row, true, true);
    }
}

void SectionNav::scheduleRefresh()
{
    if (!m_refreshPending) {
        m_refreshPending = true;
        QTimer::singleShot(0, this, [this]() { refresh(); });
    }
}

void SectionNav::showEvent(QShowEvent *event)
{
    refresh();
    QWidget::showEvent(event);
    if (m_current >= 0) {
        reveal(m_current);
    }
}

void SectionNav::refresh()
{
    m_refreshPending = false;
    const QStringList terms = searchTerms(m_search->text());
    QSet<QString> shown;
    QHash<const QScrollArea *, int> perSheet;
    int visible = 0;
    for (int row = 0; row < count(); ++row) {
        const Section &s = m_sections.at(row);
        s.host->setVisible(!s.hidden);
        if (s.hidden) {
            continue;
        }
        ++visible;
        ++perSheet[s.sheet];
        const QString text = terms.isEmpty() ? QString() : haystack(s);
        if (std::all_of(terms.begin(), terms.end(),
                        [&text](const QString &t) { return containsWordPrefix(text, t); })) {
            shown.insert(QString::number(row));
        }
    }
    for (Section &s : m_sections) {
        const bool alone = perSheet.value(s.sheet) == 1;
        s.header->setVisible(!alone);
        if (!s.hidden) {
            const bool fill = alone && !s.scrolls;
            s.content->setMinimumHeight(!alone && !s.scrolls ? kTallSectionHeight : 0);
            s.column->setStretchFactor(s.host, fill ? 1 : 0);
            s.column->setStretch(s.column->count() - 1, fill ? 0 : 1);
        }
    }
    m_syncing = true;
    m_filter->setMatches(shown);
    m_tree->expandAll();
    m_syncing = false;
    m_side->setVisible(visible > 1);
    if (m_current >= 0 && !isRowHidden(m_current)) {
        select(m_current, false, false);
    }
}

void SectionNav::select(int row, bool scroll, bool record)
{
    if (row < 0 || row >= count()) {
        return;
    }
    const bool changed = row != m_current;
    m_current = row;
    const Section &s = m_sections.at(row);
    if (record && (m_historyAt < 0 || m_history.at(m_historyAt) != row)) {
        m_history = m_history.mid(0, m_historyAt + 1);
        m_history << row;
        m_historyAt = int(m_history.size()) - 1;
    }
    m_stack->setCurrentWidget(s.sheet);
    m_syncing = true;
    const QModelIndex index = m_filter->mapFromSource(s.item->index());
    if (index.isValid()) {
        m_tree->setCurrentIndex(index);
        m_tree->scrollTo(index);
    }
    m_syncing = false;
    const QStringList terms = searchTerms(m_search->text());
    for (const Section &other : std::as_const(m_sections)) {
        if (other.sheet == s.sheet && other.highlight) {
            other.highlight->setTerms(terms);
        }
    }
    updateHeader();
    if (scroll) {
        reveal(row);
    }
    if (changed) {
        emit currentRowChanged(row);
    }
}

void SectionNav::updateHeader()
{
    m_back->setEnabled(m_historyAt > 0);
    m_forward->setEnabled(m_historyAt + 1 < m_history.size());
    if (m_current < 0) {
        return;
    }
    const Section &s = m_sections.at(m_current);
    const QString title = s.title.toHtmlEscaped();
    m_crumb->setText(s.groupTitle.isEmpty()
                         ? QStringLiteral("<b>%1</b>").arg(title)
                         : QStringLiteral("%1 &rsaquo; <b>%2</b>").arg(s.groupTitle.toHtmlEscaped(), title));
}

void SectionNav::reveal(int row, QWidget *target)
{
    QTimer::singleShot(0, this, [this, row, target = QPointer<QWidget>(target)]() {
        if (row != m_current) {
            return;
        }
        const Section &s = m_sections.at(row);
        s.column->activate();
        m_scrolling = true;
        s.sheet->verticalScrollBar()->setValue(s.host->y());
        if (target) {
            s.sheet->ensureWidgetVisible(target);
        }
        m_scrolling = false;
    });
}

// Rolando à mão, a seção no alto passa a ser a atual (no fim da folha, a última).
void SectionNav::followScroll(const QScrollArea *sheet)
{
    if (m_scrolling || m_stack->currentWidget() != sheet) {
        return;
    }
    const QScrollBar *bar = sheet->verticalScrollBar();
    const bool atEnd = bar->value() >= bar->maximum();
    const int line = bar->value() + sheet->viewport()->height() / 4;
    int found = -1;
    // A ordem na folha é a de registro.
    for (int row = 0; row < count(); ++row) {
        const Section &s = m_sections.at(row);
        if (s.sheet == sheet && !s.hidden && (found < 0 || atEnd || s.host->y() <= line)) {
            found = row;
        }
    }
    if (found >= 0 && found != m_current) {
        select(found, false, false);
    }
}

QString SectionNav::haystack(const Section &s) const
{
    QStringList texts{s.title, s.groupTitle};
    const QList<QWidget *> widgets = s.content->findChildren<QWidget *>();
    for (const QWidget *w : widgets) {
        texts << w->toolTip();
        if (const auto *label = qobject_cast<const QLabel *>(w)) {
            texts << label->text();
        } else if (const auto *button = qobject_cast<const QAbstractButton *>(w)) {
            texts << button->text();
        } else if (const auto *group = qobject_cast<const QGroupBox *>(w)) {
            texts << group->title();
        } else if (const auto *line = qobject_cast<const QLineEdit *>(w)) {
            texts << line->placeholderText();
        } else if (const auto *combo = qobject_cast<const QComboBox *>(w)) {
            for (int i = 0; i < combo->count() && i < 40; ++i) {
                texts << combo->itemText(i);
            }
        }
    }
    return foldSearchText(texts.join(QLatin1Char('\n')));
}

void SectionNav::setSearchText(const QString &text)
{
    m_search->setText(text);
}

void SectionNav::runSearch()
{
    // O realce nasce na primeira busca, quando o conteúdo das seções já está montado.
    for (Section &s : m_sections) {
        if (!s.highlight && !m_search->text().isEmpty()) {
            s.highlight = new SearchHighlight(s.content);
        }
        if (s.highlight) {
            s.highlight->setTerms(searchTerms(m_search->text()));
        }
    }
    refresh();
    if (m_search->text().isEmpty()) {
        if (m_current >= 0) {
            select(m_current, true, false);
        }
        return;
    }
    // O primeiro resultado na ordem da árvore.
    QModelIndex index = m_filter->index(0, 0);
    if (index.isValid() && index.data(page_tree::kGroupRole).toBool()) {
        index = m_filter->index(0, 0, index);
    }
    if (!index.isValid()) {
        m_stack->setCurrentWidget(m_empty);
        return;
    }
    const int row = index.data(page_tree::kIdRole).toString().toInt();
    select(row, true, true);
    const Section &s = m_sections.at(row);
    if (s.highlight && !s.highlight->matches().isEmpty()) {
        reveal(row, s.highlight->matches().first());
    }
}

bool SectionNav::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Return || key == Qt::Key_Enter) {
            return true; // Enter na busca não confirma o editor
        }
        if (key == Qt::Key_Down) {
            m_tree->setFocus();
            return true;
        }
        if (key == Qt::Key_Escape && !m_search->text().isEmpty()) {
            m_search->clear();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace kai::ui
