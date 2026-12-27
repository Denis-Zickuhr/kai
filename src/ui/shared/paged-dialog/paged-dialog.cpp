#include <QMouseEvent>
#include <QGroupBox>
#include "ui/shared/paged-dialog/paged-dialog.h"

#include <QAbstractItemView>
#include <algorithm>

#include <QAbstractSlider>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFrame>
#include <QHBoxLayout>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/shared/dialog-utils.h"
#include "ui/shared/lucide-icons.h"
#include "ui/shared/paged-dialog/page-tree.h"
#include "ui/shared/paged-dialog/search-highlight.h"
#include "ui/shared/search-line-edit.h"
#include "utils/design-tokens.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace {

constexpr int kChevronSide = 14;

QPixmap chevronPixmap(bool expanded, const QString &color)
{
    return LucideIcons::icon(expanded ? QStringLiteral("chevron-down") : QStringLiteral("chevron-right"), QColor(color),
                             kChevronSide)
        .pixmap(kChevronSide, kChevronSide);
}

// Recolhe uma seção pelo clique no título: o cabeçalho de uma página (some o corpo) ou um QGroupBox com título (fica
// com a altura do título; os campos não mudam de visibilidade, que é de quem montou a página).
class SectionFold : public QObject {
public:
    SectionFold(QWidget *header, QWidget *body, QLabel *chevron)
        : QObject(header), m_header(header), m_body(body), m_chevron(chevron)
    {
        setObjectName(QStringLiteral("sectionFold"));
        if (body) {
            header->setCursor(Qt::PointingHandCursor);
        }
        header->installEventFilter(this);
        setExpanded(true);
    }

    bool isExpanded() const { return m_expanded; }

    void setExpanded(bool expanded)
    {
        if (expanded == m_expanded && !m_chevron->pixmap().isNull()) {
            return;
        }
        m_expanded = expanded;
        m_chevron->setPixmap(chevronPixmap(expanded, utils::tokens::mutedFg()));
        if (m_body) {
            m_body->setVisible(expanded);
        } else {
            // Só os que estavam à vista voltam depois: o que a página escondeu continua escondido.
            if (expanded) {
                for (const QPointer<QWidget> &child : std::as_const(m_folded)) {
                    if (child) {
                        child->show();
                    }
                }
                m_folded.clear();
            } else {
                const auto children = m_header->findChildren<QWidget *>(Qt::FindDirectChildrenOnly);
                for (QWidget *child : children) {
                    if (child != m_chevron && !child->isHidden()) {
                        child->hide();
                        m_folded.append(child);
                    }
                }
            }
            m_header->setMaximumHeight(expanded ? QWIDGETSIZE_MAX : titleHeight());
        }
    }

    static SectionFold *of(const QWidget *header)
    {
        return static_cast<SectionFold *>(header->findChild<QObject *>(QStringLiteral("sectionFold"),
                                                                       Qt::FindDirectChildrenOnly));
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_header && event->type() == QEvent::MouseButtonRelease) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            if (mouse->button() == Qt::LeftButton && (m_body || mouse->position().y() <= titleHeight())) {
                setExpanded(!m_expanded);
                return true;
            }
        }
        return false;
    }

private:
    int titleHeight() const { return m_header->fontMetrics().height() + 6; }

    QWidget *m_header;
    QWidget *m_body;
    QLabel *m_chevron;
    bool m_expanded = true;
    QList<QPointer<QWidget>> m_folded;
};

void makeGroupsCollapsible(QWidget *content)
{
    const auto groups = content->findChildren<QGroupBox *>();
    for (QGroupBox *group : groups) {
        if (group->title().isEmpty() || group->isCheckable() || SectionFold::of(group)) {
            continue;
        }
        auto *chevron = new QLabel(group);
        chevron->setObjectName(QStringLiteral("groupChevron"));
        chevron->setAttribute(Qt::WA_TransparentForMouseEvents);
        chevron->setStyleSheet(QStringLiteral("background: transparent;"));
        chevron->setGeometry(0, (group->fontMetrics().height() + 6 - kChevronSide) / 2, kChevronSide, kChevronSide);
        new SectionFold(group, nullptr, chevron);
    }
}

} // namespace

namespace tk = utils::tokens;

namespace {
constexpr const char *kLogTag = "PagedDialog";
constexpr int kTreeWidth = 260;
constexpr int kSearchDelayMs = 250;
constexpr int kSearchHistoryMax = 10;
constexpr int kHelpSide = 28;
constexpr int kFixedPageHeight = 440; // páginas que não rolam, quando dividem a folha

// Os nós abaixo de `parent`, na ordem em que a árvore os mostra.
QList<QStandardItem *> itemsBelow(const QStandardItem *parent)
{
    QList<QStandardItem *> out;
    for (int i = 0; i < parent->rowCount(); ++i) {
        out << parent->child(i) << itemsBelow(parent->child(i));
    }
    return out;
}
} // namespace

PagedDialog::PagedDialog(const QString &stateFile, QWidget *parent)
    : QDialog(parent)
    , m_stateFile(stateFile)
{
    setObjectName(QStringLiteral("pagedDialog"));
    setModal(true);
    setSizeGripEnabled(true);
    setMinimumSize(640, 420);
    resize(980, 640);
    loadState();
    buildUi();
}

PagedDialog::~PagedDialog()
{
    qApp->removeEventFilter(this);
}

void PagedDialog::buildUi()
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setObjectName(QStringLiteral("pagedDialogSplitter"));
    m_splitter->setChildrenCollapsible(false);
    m_splitter->setHandleWidth(3);
    outer->addWidget(m_splitter, 1);

    auto *left = new QWidget(m_splitter);
    left->setObjectName(QStringLiteral("pagedDialogSide"));
    left->setAttribute(Qt::WA_StyledBackground, true);
    left->setMinimumWidth(180);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(8, 8, 4, 8);
    leftLayout->setSpacing(tk::space(2));

    auto *searchRow = new QHBoxLayout();
    searchRow->setSpacing(tk::space(1));
    auto *historyButton = new QToolButton(left);
    historyButton->setObjectName(QStringLiteral("searchHistoryButton"));
    historyButton->setIcon(LucideIcons::icon(QStringLiteral("clock"), QColor(tk::mutedFg()), 14));
    historyButton->setAutoRaise(true);
    historyButton->setFocusPolicy(Qt::NoFocus);
    historyButton->setToolTip(utils::tr(QStringLiteral("paged.search.history")));
    connect(historyButton, &QToolButton::clicked, this, &PagedDialog::showSearchHistory);
    m_search = new SearchLineEdit(left);
    m_search->setObjectName(QStringLiteral("pageSearch"));
    m_search->setPlaceholderText(utils::tr(QStringLiteral("paged.search.placeholder")));
    m_search->installEventFilter(this);
    searchRow->addWidget(m_search, 1);
    searchRow->addWidget(historyButton);
    leftLayout->addLayout(searchRow);

    m_model = new QStandardItemModel(this);
    m_filter = new PageFilterModel(this);
    m_filter->setRecursiveFilteringEnabled(true);
    m_filter->setSourceModel(m_model);
    m_tree = new PageTree(left);
    m_tree->setModel(m_filter);
    leftLayout->addWidget(m_tree, 1);

    auto *right = new QWidget(m_splitter);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(4, 8, 8, 0);
    rightLayout->setSpacing(tk::space(2));

    auto *header = new QHBoxLayout();
    header->setSpacing(tk::space(1));
    const auto makeArrow = [right](const QString &name, const QString &icon, const QString &tip) {
        auto *button = new QToolButton(right);
        button->setObjectName(name);
        button->setIcon(LucideIcons::icon(icon, QColor(tk::mutedFg()), 16));
        button->setAutoRaise(true);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(tip);
        return button;
    };
    m_backButton = makeArrow(QStringLiteral("pageBack"), QStringLiteral("arrow-left"), utils::tr(QStringLiteral("paged.back")));
    m_forwardButton = makeArrow(QStringLiteral("pageForward"), QStringLiteral("arrow-right"),
                                utils::tr(QStringLiteral("paged.forward")));
    connect(m_backButton, &QToolButton::clicked, this, &PagedDialog::goBack);
    connect(m_forwardButton, &QToolButton::clicked, this, &PagedDialog::goForward);
    header->addWidget(m_backButton);
    header->addWidget(m_forwardButton);
    header->addSpacing(tk::space(2));
    m_crumbs = new QHBoxLayout();
    m_crumbs->setSpacing(tk::space(1));
    header->addLayout(m_crumbs);
    header->addStretch(1);
    m_resetButton = new QPushButton(utils::tr(QStringLiteral("paged.reset")), right);
    m_resetButton->setObjectName(QStringLiteral("pageReset"));
    m_resetButton->setFlat(true);
    m_resetButton->setCursor(Qt::PointingHandCursor);
    m_resetButton->setAutoDefault(false);
    connect(m_resetButton, &QPushButton::clicked, this, [this]() { resetPage(m_currentId); });
    header->addWidget(m_resetButton);
    rightLayout->addLayout(header);

    m_error = new QLabel(right);
    m_error->setObjectName(QStringLiteral("pageError"));
    m_error->setWordWrap(true);
    m_error->hide();
    rightLayout->addWidget(m_error);

    m_stack = new QStackedWidget(right);
    m_stack->setObjectName(QStringLiteral("pagedDialogPages"));
    m_empty = new QLabel(utils::tr(QStringLiteral("paged.nothing_found")), m_stack);
    m_empty->setObjectName(QStringLiteral("pageEmpty"));
    m_empty->setAlignment(Qt::AlignCenter);
    m_stack->addWidget(m_empty);
    rightLayout->addWidget(m_stack, 1);

    m_splitter->addWidget(left);
    m_splitter->addWidget(right);
    m_splitter->setStretchFactor(0, 0);
    m_splitter->setStretchFactor(1, 1);
    const int treeWidth = m_savedSplitter > 0 ? m_savedSplitter : kTreeWidth;
    m_splitter->setSizes({treeWidth, qMax(1, width() - treeWidth)});

    m_buttonLine = new QFrame(this);
    m_buttonLine->setObjectName(QStringLiteral("pagedDialogLine"));
    m_buttonLine->setFixedHeight(1);
    outer->addWidget(m_buttonLine);

    auto *buttons = new QHBoxLayout();
    buttons->setContentsMargins(12, 8, 12, 10);
    buttons->setSpacing(tk::space(2));
    m_helpButton = new QPushButton(QStringLiteral("?"), this);
    m_helpButton->setObjectName(QStringLiteral("pageHelp"));
    m_helpButton->setToolTip(utils::tr(QStringLiteral("paged.help")));
    m_helpButton->setAutoDefault(false);
    connect(m_helpButton, &QPushButton::clicked, this, [this]() {
        const Slot *s = slot(m_currentId);
        emit helpRequested(s ? s->page->helpTopic() : QString());
    });
    buttons->addWidget(m_helpButton);
    buttons->addStretch(1);

    const auto makeButton = [this](const QString &name, const QString &text) {
        auto *button = new QPushButton(text, this);
        button->setObjectName(name);
        button->setAutoDefault(false);
        button->setMinimumWidth(96);
        return button;
    };
    m_okButton = makeButton(QStringLiteral("dialogOk"), utils::tr(QStringLiteral("paged.ok")));
    m_cancelButton = makeButton(QStringLiteral("dialogCancel"), utils::tr(QStringLiteral("paged.cancel")));
    m_applyButton = makeButton(QStringLiteral("dialogApply"), utils::tr(QStringLiteral("paged.apply")));
    m_okButton->setDefault(true);
    connect(m_okButton, &QPushButton::clicked, this, &PagedDialog::accept);
    connect(m_cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_applyButton, &QPushButton::clicked, this, [this]() { applyChanges(); });
#if defined(Q_OS_MACOS)
    for (QPushButton *button : {m_cancelButton, m_applyButton, m_okButton}) {
#else
    for (QPushButton *button : {m_okButton, m_cancelButton, m_applyButton}) {
#endif
        buttons->addWidget(button);
    }
    outer->addLayout(buttons);

    m_searchTimer = new QTimer(this);
    m_searchTimer->setSingleShot(true);
    m_searchTimer->setInterval(kSearchDelayMs);
    connect(m_searchTimer, &QTimer::timeout, this, &PagedDialog::runSearch);
    connect(m_search, &QLineEdit::textChanged, this, [this]() { m_searchTimer->start(); });

    m_stateTimer = new QTimer(this);
    m_stateTimer->setSingleShot(true);
    m_stateTimer->setInterval(0);
    connect(m_stateTimer, &QTimer::timeout, this, &PagedDialog::updateState);

    auto *find = new QShortcut(QKeySequence::Find, this);
    connect(find, &QShortcut::activated, this, [this]() {
        m_search->setFocus(Qt::ShortcutFocusReason);
        m_search->selectAll();
    });

    connect(m_tree->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex &current) { handleCurrentChanged(current); });
    connect(m_tree, &PageTree::groupClicked, this, [this](const QModelIndex &index) {
        const QString first = firstPageOfGroup(index.data(page_tree::kIdRole).toString());
        if (!first.isEmpty()) {
            m_tree->expand(index);
            openPage(first);
        }
    });
    const auto rememberFold = [this](const QModelIndex &index, bool collapsed) {
        if (m_searching || m_syncingTree) {
            return;
        }
        const QString id = index.data(page_tree::kIdRole).toString();
        if (collapsed) {
            m_collapsed.insert(id);
        } else {
            m_collapsed.remove(id);
        }
    };
    connect(m_tree, &QTreeView::collapsed, this, [rememberFold](const QModelIndex &i) { rememberFold(i, true); });
    connect(m_tree, &QTreeView::expanded, this, [rememberFold](const QModelIndex &i) { rememberFold(i, false); });

    // Mudança vinda de qualquer controle (inclusive os que não emitem sinal): reavalia depois da entrada do usuário.
    qApp->installEventFilter(this);
    applyStyle();
}

// Só o que é deste diálogo; o resto vem do QSS do tema. Refeito quando o tema ou os cantos mudam.
void PagedDialog::applyStyle()
{
    // A guia lateral fica um tom abaixo do fundo das páginas.
    if (auto *side = findChild<QWidget *>(QStringLiteral("pagedDialogSide"))) {
        side->setStyleSheet(QStringLiteral("#pagedDialogSide { background: %1; }"
                                           "#pagedDialogSide QTreeView { background: transparent; }")
                                .arg(QColor(tk::bg()).darker(125).name()));
    }
    const int helpRadius = kHelpSide / 2; // círculo
    m_buttonLine->setStyleSheet(QStringLiteral("#pagedDialogLine { background: %1; }").arg(tk::borderColor()));
    m_helpButton->setStyleSheet(QStringLiteral(
        // O min-width do QSS vence o setFixedSize: o tamanho do círculo é dito aqui (sem os 2px da borda).
        "QPushButton#pageHelp { min-width: %3px; max-width: %3px; min-height: %3px; max-height: %3px; padding: 0px;"
        " border: 1px solid %1; border-radius: %2px; }")
        .arg(tk::borderColor()).arg(helpRadius).arg(kHelpSide - 2));
    m_resetButton->setStyleSheet(QStringLiteral(
        "QPushButton#pageReset { background: transparent; border: none; border-radius: %2px; color: %1; }"
        "QPushButton#pageReset:hover { text-decoration: underline; }").arg(tk::accent()).arg(tk::radiusSm()));
    m_error->setStyleSheet(QStringLiteral(
        "QLabel#pageError { border: 1px solid %1; border-radius: %2px; padding: 6px 10px; color: %3; }")
        .arg(tk::dangerBg()).arg(tk::radiusMd()).arg(tk::fg()));
    // Grupos das páginas: título com linha separadora, sem caixa.
    m_stack->setStyleSheet(QStringLiteral(
        "#pagedDialogPages QScrollArea, #pagedDialogPages QScrollArea > QWidget, #pagedDialogPages QWidget#pageSheet,"
        " #pagedDialogPages QWidget#pageSection, #pagedDialogPages QWidget#pageSectionHeader,"
        " #pagedDialogPages QWidget#pageBody, #pagedDialogPages QWidget#pageContent { background: transparent; }"
        "#pagedDialogPages QLabel#pageSectionTitle { background: transparent; color: %5; font-size: %6pt;"
        " font-weight: 700; }"
        "#pagedDialogPages QFrame#pageSectionLine { background: %1; border: none; border-radius: 0px; }"
        "#pagedDialogPages QGroupBox { background: transparent; border: none; border-top: 1px solid %1;"
        " border-radius: 0px; margin-top: 10px; padding: 10px 0px 4px 12px; }"
        "#pagedDialogPages QGroupBox::title { subcontrol-origin: margin; left: 0px; padding: 0px 8px 0px 20px;"
        " background: %2; color: %3; }"
        "#pagedDialogPages QGroupBox QLabel, #pagedDialogPages QGroupBox QCheckBox { background: transparent; }"
        "#pagedDialogPages QCheckBox[kaiDependent=\"true\"] { margin-left: 24px; }"
        "#pagedDialogPages QLabel#pageEmpty { color: %4; }")
        .arg(tk::borderColor(), tk::bg(), tk::fg(), tk::mutedFg(), tk::accent())
        .arg(tk::fontSizePt() + 3));
}

const PagedDialog::Group *PagedDialog::group(const QString &id) const
{
    for (const Group &g : m_groups) {
        if (g.id == id) {
            return &g;
        }
    }
    return nullptr;
}

void PagedDialog::addGroup(const QString &id, const QString &titleKey, const QString &parentId)
{
    Q_ASSERT(!m_items.contains(id)); // grupos e páginas dividem o mesmo espaço de ids
    m_groups.append({id, titleKey, parentId});
    auto *item = new QStandardItem(utils::tr(titleKey));
    item->setData(id, page_tree::kIdRole);
    item->setData(true, page_tree::kGroupRole);
    item->setSizeHint(QSize(0, 28));
    if (QStandardItem *parent = m_items.value(parentId)) {
        parent->appendRow(item);
    } else {
        m_model->appendRow(item);
    }
    m_items.insert(id, item);
}

void PagedDialog::addPage(std::unique_ptr<ISettingsPage> page)
{
    const QString id = page->id();
    Q_ASSERT(!m_items.contains(id));
    auto *item = new QStandardItem(page->title());
    item->setData(id, page_tree::kIdRole);
    item->setData(false, page_tree::kGroupRole);
    item->setData(page->isProjectOnly(), page_tree::kProjectRole);
    if (page->isProjectOnly()) {
        item->setToolTip(utils::tr(QStringLiteral("paged.project_only")));
    }
    item->setSizeHint(QSize(0, 28));
    QStandardItem *group = m_items.value(page->groupId());
    if (group) {
        group->appendRow(item);
    } else {
        m_model->appendRow(item);
    }
    m_items.insert(id, item);

    Slot s;
    s.page = std::move(page);
    s.sheetId = id;
    for (const Group *g = this->group(s.page->groupId()); g; g = this->group(g->parentId)) {
        s.sheetId = g->id;
    }
    Sheet &sheet = m_sheets[s.sheetId];
    if (!sheet.scroll) {
        sheet.scroll = new QScrollArea(m_stack);
        sheet.scroll->setObjectName(QStringLiteral("pageScroll"));
        sheet.scroll->setWidgetResizable(true);
        sheet.scroll->setFrameShape(QFrame::NoFrame);
        auto *content = new QWidget();
        content->setObjectName(QStringLiteral("pageSheet"));
        sheet.column = new QVBoxLayout(content);
        sheet.column->setContentsMargins(0, 0, 0, 0);
        sheet.column->setSpacing(tk::space(3));
        sheet.scroll->setWidget(content);
        m_stack->addWidget(sheet.scroll);
        const QString sheetId = s.sheetId;
        connect(sheet.scroll->verticalScrollBar(), &QScrollBar::valueChanged, this,
                [this, sheetId]() { followScroll(sheetId); });
    }

    s.host = new QWidget(sheet.scroll->widget());
    s.host->setObjectName(QStringLiteral("pageSection"));
    auto *hostLayout = new QVBoxLayout(s.host);
    hostLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->setSpacing(0);
    s.title = new QWidget(s.host);
    s.title->setObjectName(QStringLiteral("pageSectionHeader"));
    auto *titleLayout = new QHBoxLayout(s.title);
    titleLayout->setContentsMargins(12, 8, 12, 0);
    titleLayout->setSpacing(tk::space(3));
    auto *chevron = new QLabel(s.title);
    chevron->setObjectName(QStringLiteral("pageSectionChevron"));
    chevron->setFixedSize(kChevronSide, kChevronSide);
    titleLayout->addWidget(chevron);
    auto *titleText = new QLabel(sectionTitle(s), s.title);
    titleText->setObjectName(QStringLiteral("pageSectionTitle"));
    titleLayout->addWidget(titleText);
    auto *line = new QFrame(s.title);
    line->setObjectName(QStringLiteral("pageSectionLine"));
    line->setFixedHeight(2);
    titleLayout->addWidget(line, 1);
    hostLayout->addWidget(s.title);
    s.body = new QWidget(s.host);
    s.body->setObjectName(QStringLiteral("pageBody"));
    auto *bodyLayout = new QVBoxLayout(s.body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    hostLayout->addWidget(s.body, 1);
    new SectionFold(s.title, s.body, chevron);
    sheet.column->addWidget(s.host);
    m_slots.push_back(std::move(s));
}

// O nome na árvore, com os subgrupos no caminho ("IA · Provedores").
QString PagedDialog::sectionTitle(const Slot &s) const
{
    QStringList path{s.page->title()};
    for (const Group *g = group(s.page->groupId()); g && !g->parentId.isEmpty(); g = group(g->parentId)) {
        path.prepend(utils::tr(g->titleKey));
    }
    return path.join(QStringLiteral(" · "));
}

void PagedDialog::layoutSheets()
{
    for (auto it = m_sheets.begin(); it != m_sheets.end(); ++it) {
        QList<Slot *> inside;
        for (Slot &s : m_slots) {
            if (s.sheetId == it.key()) {
                inside << &s;
            }
        }
        const bool alone = inside.size() == 1;
        for (Slot *s : std::as_const(inside)) {
            s->title->setVisible(!alone);
        }
        // Sozinha e sem rolagem própria, a página ocupa a altura toda.
        if (alone && !inside.first()->page->scrolls()) {
            it->column->setStretchFactor(inside.first()->host, 1);
        } else {
            it->column->addStretch(1);
        }
    }
}

void PagedDialog::finishSetup()
{
    layoutSheets();
    expandGroups();
    const QString start = slot(m_lastPage) ? m_lastPage : (m_slots.empty() ? QString() : m_slots.front().page->id());
    openPage(start);
    m_tree->setFocus();
}

void PagedDialog::expandGroups()
{
    m_syncingTree = true;
    for (const Group &g : std::as_const(m_groups)) {
        const QModelIndex index = m_filter->mapFromSource(m_items.value(g.id)->index());
        if (index.isValid()) {
            m_tree->setExpanded(index, !m_collapsed.contains(g.id));
        }
    }
    m_syncingTree = false;
}

PagedDialog::Slot *PagedDialog::slot(const QString &id)
{
    for (Slot &s : m_slots) {
        if (s.page->id() == id) {
            return &s;
        }
    }
    return nullptr;
}

const PagedDialog::Slot *PagedDialog::slot(const QString &id) const
{
    return const_cast<PagedDialog *>(this)->slot(id);
}

QStringList PagedDialog::pageIds() const
{
    QStringList out;
    for (const Slot &s : m_slots) {
        out << s.page->id();
    }
    return out;
}

ISettingsPage *PagedDialog::page(const QString &pageId) const
{
    const Slot *s = slot(pageId);
    return s ? s->page.get() : nullptr;
}

QWidget *PagedDialog::ensurePage(const QString &pageId)
{
    Slot *s = slot(pageId);
    if (!s) {
        return nullptr;
    }
    if (!s->page->widget()) {
        createContent(*s);
    }
    return s->page->widget();
}

void PagedDialog::createContent(Slot &s)
{
    QWidget *content = s.page->createWidget(s.body);
    pageCreated(s.page.get());
    const auto buttons = content->findChildren<QPushButton *>();
    for (QPushButton *button : buttons) {
        button->setAutoDefault(false); // Enter é sempre o OK
    }
    content->setObjectName(QStringLiteral("pageContent"));
    if (!s.page->scrolls() && s.title->isVisibleTo(s.host)) {
        content->setMinimumHeight(kFixedPageHeight);
    }
    s.body->layout()->addWidget(content);
    makeGroupsCollapsible(content);
    s.highlight = new SearchHighlight(content);
    watchChanges(content);
    s.page->markClean();
}

void PagedDialog::destroyContent(Slot &s)
{
    s.page->reset();
    s.highlight = nullptr;
    while (QLayoutItem *item = s.body->layout()->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->setParent(nullptr);
            w->deleteLater();
        }
        delete item;
    }
}

void PagedDialog::watchChanges(QWidget *content)
{
    const auto changed = [this]() { scheduleStateUpdate(); };
    const QList<QWidget *> widgets = content->findChildren<QWidget *>();
    for (QWidget *w : widgets) {
        if (auto *button = qobject_cast<QAbstractButton *>(w)) {
            connect(button, &QAbstractButton::toggled, this, changed);
            connect(button, &QAbstractButton::clicked, this, changed);
        } else if (auto *combo = qobject_cast<QComboBox *>(w)) {
            connect(combo, &QComboBox::currentIndexChanged, this, changed);
        } else if (auto *spin = qobject_cast<QSpinBox *>(w)) {
            connect(spin, &QSpinBox::valueChanged, this, changed);
        } else if (auto *line = qobject_cast<QLineEdit *>(w)) {
            connect(line, &QLineEdit::textChanged, this, changed);
        } else if (auto *text = qobject_cast<QPlainTextEdit *>(w)) {
            connect(text, &QPlainTextEdit::textChanged, this, changed);
        } else if (auto *slider = qobject_cast<QAbstractSlider *>(w)) {
            connect(slider, &QAbstractSlider::valueChanged, this, changed);
        } else if (auto *view = qobject_cast<QAbstractItemView *>(w); view && view->model()) {
            connect(view->model(), &QAbstractItemModel::rowsInserted, this, changed);
            connect(view->model(), &QAbstractItemModel::rowsRemoved, this, changed);
            connect(view->model(), &QAbstractItemModel::dataChanged, this, changed);
            connect(view->model(), &QAbstractItemModel::modelReset, this, changed);
        }
    }
}

bool PagedDialog::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_search && event->type() == QEvent::KeyPress) {
        const auto *key = static_cast<QKeyEvent *>(event);
        if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            // Enter na busca não pode confirmar o diálogo.
            m_searchTimer->stop();
            runSearch();
            rememberSearch();
            return true;
        }
        if (key->key() == Qt::Key_Down) {
            m_tree->setFocus();
            return true;
        }
        if (key->key() == Qt::Key_Escape && !m_search->text().isEmpty()) {
            setSearchText(QString());
            return true;
        }
    }
    if (watched == m_search && event->type() == QEvent::FocusOut) {
        rememberSearch();
    }
    switch (event->type()) {
    case QEvent::MouseButtonRelease:
    case QEvent::KeyRelease:
    case QEvent::WindowActivate:
        if (auto *w = qobject_cast<QWidget *>(watched); w && (w == this || isAncestorOf(w))) {
            scheduleStateUpdate();
        }
        break;
    default:
        break;
    }
    return QDialog::eventFilter(watched, event);
}

void PagedDialog::scheduleStateUpdate()
{
    if (m_stateTimer) {
        m_stateTimer->start();
    }
}

QList<ISettingsPage *> PagedDialog::modifiedPages() const
{
    QList<ISettingsPage *> out;
    for (const Slot &s : m_slots) {
        if (s.page->widget() && s.page->isModified()) {
            out << s.page.get();
        }
    }
    return out;
}

bool PagedDialog::hasPendingChanges() const
{
    return !modifiedPages().isEmpty();
}

void PagedDialog::updateState()
{
    m_applyButton->setEnabled(hasPendingChanges());
    const Slot *s = slot(m_currentId);
    m_resetButton->setVisible(m_stack->currentWidget() != m_empty && s && s->page->widget() && s->page->isModified());
}

bool PagedDialog::applyChanges()
{
    clearError();
    const QList<ISettingsPage *> modified = modifiedPages();
    if (modified.isEmpty()) {
        return true;
    }
    beginApply();
    for (ISettingsPage *p : modified) {
        const PageResult result = p->apply();
        if (!result.ok) {
            showError(*slot(p->id()), result);
            return false;
        }
    }
    if (!commit(modified)) {
        return false;
    }
    for (Slot &s : m_slots) {
        if (s.page->widget()) {
            s.page->markClean();
        }
    }
    updateState();
    return true;
}

void PagedDialog::showError(Slot &s, const PageResult &result)
{
    if (!m_search->text().isEmpty()) {
        setSearchText(QString());
    }
    openPage(s.page->id());
    m_error->setText(result.message);
    m_error->show();
    if (result.focus) {
        result.focus->setFocus(Qt::OtherFocusReason);
        reveal(s.page->id(), result.focus);
    }
    s.highlight->setErrorWidget(result.focus);
}

void PagedDialog::clearError()
{
    m_error->hide();
    for (Slot &s : m_slots) {
        if (s.highlight) {
            s.highlight->setErrorWidget(nullptr);
        }
    }
}

void PagedDialog::resetPage(const QString &pageId)
{
    Slot *s = slot(pageId);
    if (!s || !s->page->widget()) {
        return;
    }
    clearError();
    QScrollBar *bar = m_sheets.value(s->sheetId).scroll->verticalScrollBar();
    const int position = bar->value();
    destroyContent(*s);
    createContent(*s);
    QTimer::singleShot(0, bar, [this, bar, position]() {
        m_scrolling = true;
        bar->setValue(position);
        m_scrolling = false;
    });
    s->highlight->setTerms(searchTerms(m_search->text()));
    updateState();
}

void PagedDialog::rebuildPages()
{
    QStringList created;
    for (Slot &s : m_slots) {
        if (s.page->widget()) {
            created << s.page->id();
            destroyContent(s);
        }
    }
    applyStyle();
    retitle();
    for (const QString &id : std::as_const(created)) {
        ensurePage(id);
    }
    updateHeader();
    updateState();
}

void PagedDialog::retitle()
{
    for (const Group &g : std::as_const(m_groups)) {
        m_items.value(g.id)->setText(utils::tr(g.titleKey));
    }
    for (const Slot &s : m_slots) {
        m_items.value(s.page->id())->setText(s.page->title());
        s.title->findChild<QLabel *>(QStringLiteral("pageSectionTitle"))->setText(sectionTitle(s));
    }
    m_search->setPlaceholderText(utils::tr(QStringLiteral("paged.search.placeholder")));
    m_resetButton->setText(utils::tr(QStringLiteral("paged.reset")));
    m_empty->setText(utils::tr(QStringLiteral("paged.nothing_found")));
    m_okButton->setText(utils::tr(QStringLiteral("paged.ok")));
    m_cancelButton->setText(utils::tr(QStringLiteral("paged.cancel")));
    m_applyButton->setText(utils::tr(QStringLiteral("paged.apply")));
}

bool PagedDialog::openPage(const QString &pageId)
{
    if (!slot(pageId)) {
        return false;
    }
    showPage(pageId, true);
    selectInTree(pageId);
    reveal(pageId);
    return true;
}

void PagedDialog::showPage(const QString &id, bool recordHistory)
{
    Slot *s = slot(id);
    if (!s) {
        return;
    }
    for (Slot &other : m_slots) {
        if (other.sheetId == s->sheetId) {
            ensurePage(other.page->id());
        }
    }
    if (m_currentId != id) {
        clearError();
    }
    m_currentId = id;
    if (recordHistory && (m_historyAt < 0 || m_history.at(m_historyAt) != id)) {
        m_history = m_history.mid(0, m_historyAt + 1);
        m_history << id;
        m_historyAt = int(m_history.size()) - 1;
    }
    m_stack->setCurrentWidget(m_sheets.value(s->sheetId).scroll);
    highlightSheet(s->sheetId, searchTerms(m_search->text()));
    updateHeader();
    updateState();
}

void PagedDialog::selectInTree(const QString &id)
{
    QStandardItem *item = m_items.value(id);
    if (!item) {
        return;
    }
    const QModelIndex index = m_filter->mapFromSource(item->index());
    if (!index.isValid()) {
        return;
    }
    m_syncingTree = true;
    for (QModelIndex parent = index.parent(); parent.isValid(); parent = parent.parent()) {
        m_tree->expand(parent);
        if (!m_searching) {
            m_collapsed.remove(parent.data(page_tree::kIdRole).toString());
        }
    }
    m_tree->setCurrentIndex(index);
    m_tree->scrollTo(index);
    m_syncingTree = false;
}

void PagedDialog::handleCurrentChanged(const QModelIndex &current)
{
    if (m_syncingTree || !current.isValid() || current.data(page_tree::kGroupRole).toBool()) {
        return;
    }
    const QString id = current.data(page_tree::kIdRole).toString();
    showPage(id, true);
    reveal(id);
}

void PagedDialog::expandSection(const Slot &s, QWidget *target)
{
    if (SectionFold *fold = SectionFold::of(s.title)) {
        fold->setExpanded(true);
    }
    for (QWidget *w = target; w && w != s.host; w = w->parentWidget()) {
        if (SectionFold *fold = SectionFold::of(w)) {
            fold->setExpanded(true);
        }
    }
}

void PagedDialog::reveal(const QString &pageId, QWidget *target)
{
    QTimer::singleShot(0, this, [this, pageId, target = QPointer<QWidget>(target)]() {
        const Slot *s = slot(pageId);
        if (!s || m_currentId != pageId) {
            return;
        }
        const Sheet sheet = m_sheets.value(s->sheetId);
        expandSection(*s, target);
        sheet.column->activate();
        m_scrolling = true;
        sheet.scroll->verticalScrollBar()->setValue(s->host->y());
        if (target) {
            sheet.scroll->ensureWidgetVisible(target);
        }
        m_scrolling = false;
    });
}

// Rolando à mão, a página atual passa a ser a seção que está no alto (no fim da folha, a última).
void PagedDialog::followScroll(const QString &sheetId)
{
    const Sheet sheet = m_sheets.value(sheetId);
    if (m_scrolling || !sheet.scroll || m_stack->currentWidget() != sheet.scroll) {
        return;
    }
    const QScrollBar *bar = sheet.scroll->verticalScrollBar();
    const bool atEnd = bar->value() >= bar->maximum();
    const int line = bar->value() + sheet.scroll->viewport()->height() / 4;
    QString id;
    for (const Slot &s : m_slots) {
        if (s.sheetId == sheetId && (id.isEmpty() || atEnd || s.host->y() <= line)) {
            id = s.page->id();
        }
    }
    if (id.isEmpty() || id == m_currentId) {
        return;
    }
    clearError();
    m_currentId = id;
    selectInTree(id);
    updateHeader();
    updateState();
}

void PagedDialog::highlightSheet(const QString &sheetId, const QStringList &terms)
{
    for (Slot &s : m_slots) {
        if (s.sheetId == sheetId && s.highlight) {
            // Buscando, nada fica escondido numa seção recolhida.
            if (!terms.isEmpty()) {
                expandSection(s);
                const auto groups = s.body->findChildren<QGroupBox *>();
                for (QGroupBox *group : groups) {
                    expandSection(s, group);
                }
            }
            s.highlight->setTerms(terms);
        }
    }
}

QString PagedDialog::firstPageOfGroup(const QString &groupId) const
{
    const QStandardItem *group = m_items.value(groupId);
    if (!group) {
        return {};
    }
    const QList<QStandardItem *> below = itemsBelow(group);
    for (const QStandardItem *item : below) {
        if (!item->data(page_tree::kGroupRole).toBool() && m_filter->mapFromSource(item->index()).isValid()) {
            return item->data(page_tree::kIdRole).toString();
        }
    }
    return {};
}

void PagedDialog::goBack()
{
    if (m_historyAt > 0) {
        const QString id = m_history.at(--m_historyAt);
        showPage(id, false);
        selectInTree(id);
        reveal(id);
    }
}

void PagedDialog::goForward()
{
    if (m_historyAt + 1 < m_history.size()) {
        const QString id = m_history.at(++m_historyAt);
        showPage(id, false);
        selectInTree(id);
        reveal(id);
    }
}

void PagedDialog::updateHeader()
{
    while (QLayoutItem *item = m_crumbs->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    m_backButton->setEnabled(m_historyAt > 0);
    m_forwardButton->setEnabled(m_historyAt + 1 < m_history.size());
    const Slot *s = slot(m_currentId);
    if (!s || m_stack->currentWidget() == m_empty) {
        return;
    }
    QWidget *host = m_crumbs->parentWidget();
    QList<const Group *> chain;
    for (const Group *g = group(s->page->groupId()); g; g = group(g->parentId)) {
        chain.prepend(g);
    }
    for (const Group *g : std::as_const(chain)) {
        const QString groupId = g->id;
        auto *link = new QPushButton(utils::tr(g->titleKey), host);
        link->setObjectName(QStringLiteral("pageCrumb"));
        link->setFlat(true);
        link->setAutoDefault(false);
        link->setCursor(Qt::PointingHandCursor);
        link->setFocusPolicy(Qt::TabFocus);
        link->setStyleSheet(QStringLiteral(
            "QPushButton { background: transparent; border: none; border-radius: %2px; padding: 0px; min-height: 0px;"
            " color: %1; } QPushButton:hover { text-decoration: underline; }").arg(tk::mutedFg()).arg(tk::radiusSm()));
        connect(link, &QPushButton::clicked, this, [this, groupId]() { openPage(firstPageOfGroup(groupId)); });
        m_crumbs->addWidget(link);
        auto *separator = new QLabel(QStringLiteral("›"), host);
        separator->setStyleSheet(QStringLiteral("color: %1; background: transparent;").arg(tk::mutedFg()));
        m_crumbs->addWidget(separator);
    }
    auto *current = new QLabel(s->page->title(), host);
    current->setObjectName(QStringLiteral("pageTitle"));
    current->setStyleSheet(QStringLiteral("font-weight: 600; background: transparent;"));
    m_crumbs->addWidget(current);
}

void PagedDialog::setSearchText(const QString &text)
{
    m_search->setText(text);
    m_searchTimer->stop();
    runSearch();
}

void PagedDialog::runSearch()
{
    const QStringList terms = searchTerms(m_search->text());
    if (terms.isEmpty()) {
        m_filter->clearFilter();
        m_searching = false;
        expandGroups();
        if (const Slot *s = slot(m_currentId)) {
            m_stack->setCurrentWidget(m_sheets.value(s->sheetId).scroll);
            highlightSheet(s->sheetId, {});
            selectInTree(m_currentId);
        }
        updateHeader();
        updateState();
        return;
    }

    QSet<QString> found;
    QString first;
    for (const Slot &s : m_slots) {
        const QString haystack = foldSearchText(s.page->title() + QLatin1Char('\n')
                                                + s.page->searchableStrings().join(QLatin1Char('\n')));
        const bool all = std::all_of(terms.begin(), terms.end(),
                                     [&haystack](const QString &t) { return containsWordPrefix(haystack, t); });
        if (all) {
            found.insert(s.page->id());
        }
    }
    m_searching = true;
    m_syncingTree = true;
    m_filter->setMatches(found);
    m_tree->expandAll();
    m_syncingTree = false;
    // A primeira na ordem da árvore, não na de registro.
    const QList<QStandardItem *> items = itemsBelow(m_model->invisibleRootItem());
    for (const QStandardItem *item : items) {
        const QString id = item->data(page_tree::kIdRole).toString();
        if (found.contains(id)) {
            first = id;
            break;
        }
    }
    if (first.isEmpty()) {
        m_stack->setCurrentWidget(m_empty);
        updateHeader();
        updateState();
        return;
    }
    openPage(first);
    const QList<QWidget *> hits = slot(first)->highlight->matches();
    if (!hits.isEmpty()) {
        reveal(first, hits.first());
    }
}

void PagedDialog::rememberSearch()
{
    const QString text = m_search->text().trimmed();
    if (text.isEmpty()) {
        return;
    }
    m_searchHistory.removeAll(text);
    m_searchHistory.prepend(text);
    m_searchHistory = m_searchHistory.mid(0, kSearchHistoryMax);
}

void PagedDialog::showSearchHistory()
{
    QMenu menu(this);
    if (m_searchHistory.isEmpty()) {
        menu.addAction(utils::tr(QStringLiteral("paged.search.history_empty")))->setEnabled(false);
    }
    for (const QString &entry : std::as_const(m_searchHistory)) {
        menu.addAction(entry, this, [this, entry]() {
            setSearchText(entry);
            m_search->setFocus();
        });
    }
    menu.exec(m_search->mapToGlobal(QPoint(0, m_search->height())));
}

void PagedDialog::accept()
{
    if (applyChanges()) {
        QDialog::accept();
    }
}

// Esc com texto na busca limpa a busca; sem texto, cancela. O "X" sempre cancela (vai direto a reject()).
void PagedDialog::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape && event->modifiers() == Qt::NoModifier && !m_search->text().isEmpty()) {
        setSearchText(QString());
        event->accept();
        return;
    }
    QDialog::keyPressEvent(event);
}

void PagedDialog::showEvent(QShowEvent *event)
{
    if (m_savedGeometry.isValid()) {
        resize(m_savedGeometry.size());
        const QPoint at = m_savedGeometry.topLeft();
        if (QGuiApplication::screenAt(at + QPoint(width() / 2, 20))) {
            move(at);
        }
    }
    QDialog::showEvent(event);
    updateState();
}

void PagedDialog::done(int result)
{
    if (isVisible()) {
        rememberSearch();
        saveState();
    }
    QDialog::done(result);
}

void PagedDialog::loadState()
{
    QFile file(m_stateFile);
    if (m_stateFile.isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return;
    }
    QJsonParseError error{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &error);
    if (!doc.isObject()) {
        utils::Logger::warning(kLogTag, QStringLiteral("Estado do diálogo ilegível (%1): %2")
                                            .arg(m_stateFile, error.errorString()));
        return;
    }
    const QJsonObject o = doc.object();
    const QRect geometry(o.value("x").toInt(), o.value("y").toInt(), o.value("width").toInt(), o.value("height").toInt());
    if (geometry.width() > 0 && geometry.height() > 0) {
        m_savedGeometry = geometry;
    }
    m_savedSplitter = o.value("tree_width").toInt();
    m_lastPage = o.value("last_page").toString();
    for (const QJsonValue &v : o.value("collapsed").toArray()) {
        m_collapsed.insert(v.toString());
    }
    for (const QJsonValue &v : o.value("search_history").toArray()) {
        m_searchHistory << v.toString();
    }
}

void PagedDialog::saveState() const
{
    if (m_stateFile.isEmpty()) {
        return;
    }
    QJsonObject o{{"x", x()},
                  {"y", y()},
                  {"width", width()},
                  {"height", height()},
                  {"tree_width", m_splitter->sizes().value(0)},
                  {"last_page", m_currentId},
                  {"collapsed", QJsonArray::fromStringList(QStringList(m_collapsed.begin(), m_collapsed.end()))},
                  {"search_history", QJsonArray::fromStringList(m_searchHistory)}};
    QSaveFile file(m_stateFile);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(o).toJson()) < 0 || !file.commit()) {
        utils::Logger::warning(kLogTag, QStringLiteral("Não foi possível gravar %1.").arg(m_stateFile));
    }
}

} // namespace kai::ui
