#include "ui/features/output/actions-overlay.h"

#include "ui/features/output/hook-progress-overlay.h"
#include "ui/shared/lucide-icons.h"
#include "ui/shared/table-utils.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QButtonGroup>
#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPainter>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace kai::ui {
namespace tk = utils::tokens;

namespace {

QString iconFor(core::TerminalAction::Kind kind)
{
    switch (kind) {
    case core::TerminalAction::Kind::Link: return QStringLiteral("link");
    case core::TerminalAction::Kind::Copy: return QStringLiteral("copy");
    case core::TerminalAction::Kind::Send: return QStringLiteral("send");
    case core::TerminalAction::Kind::Run: break;
    }
    return QStringLiteral("play");
}

// Chip pintado à mão: a borda fina do QSS em canto arredondado sai falhada, sobretudo com escala de tela.
class ActionChip : public QToolButton {
public:
    using QToolButton::QToolButton;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        const int radius = tk::radiusMdForHeight(height());
        painter.setPen(isChecked() ? QPen(QColor(tk::accent()), 1) : QPen(Qt::NoPen));
        painter.setBrush(QColor(isChecked() || underMouse() ? tk::hoverBg() : tk::bg()));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
        painter.setPen(QColor(tk::fg()));
        painter.drawText(rect(), Qt::AlignCenter,
                         fontMetrics().elidedText(text(), Qt::ElideRight, width() - tk::space(2)));
    }
};

QString tooltipFor(const core::TerminalAction &action)
{
    return action.payload;
}

} // namespace

ActionsOverlay::ActionsOverlay(QWidget *host, ActionsStore *store)
    : QWidget(host)
    , m_store(store ? store : new ActionsStore(this))
{
    connect(m_store, &ActionsStore::changed, this, [this](const QString &mainId) {
        if (mainId == m_current) {
            refresh();
        }
    });
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_box = new QFrame(this);
    m_box->setObjectName(QStringLiteral("actionsBox"));
    m_rows = new QVBoxLayout(m_box);
    m_rows->setContentsMargins(tk::space(2), tk::space(2), tk::space(2), tk::space(2));
    m_rows->setSpacing(tk::space(1));
    layout->addWidget(m_box);

    m_collapsedButton = new QToolButton(this);
    m_collapsedButton->setObjectName(QStringLiteral("actionsCollapsedButton"));
    m_collapsedButton->setToolTip(utils::tr(QStringLiteral("actions_overlay.expand")));
    m_collapsedButton->setCursor(Qt::PointingHandCursor);
    m_collapsedButton->setFixedSize(tk::floatingButtonSize(), tk::floatingButtonSize());
    connect(m_collapsedButton, &QToolButton::clicked, this, [this]() {
        m_store->runs[m_current].expanded = true;
        emit m_store->changed(m_current);
    });
    layout->addWidget(m_collapsedButton, 0, Qt::AlignRight);

    host->installEventFilter(this);
    hide();
}

void ActionsOverlay::setFooter(QWidget *footer)
{
    m_footer = footer;
    if (footer) {
        footer->installEventFilter(this);
    }
}

void ActionsOverlay::reset(const QString &mainId)
{
    m_store->runs.remove(mainId);
    emit m_store->changed(mainId);
}

void ActionsOverlay::addAction(const QString &mainId, const QString &sourceId, const QString &sourceName,
                               const core::TerminalAction &action)
{
    Run &run = m_store->runs[mainId];
    for (const Entry &e : std::as_const(run.entries)) {
        if (e.sourceId == sourceId && e.action == action) {
            return; // o mesmo marcador repetido na saída vira um botão só
        }
    }
    QStringList values;
    for (const core::ActionInput &input : core::actionInputSpecs(action.payload)) {
        values << input.options.value(0); // chips começam no primeiro
    }
    run.entries.append({sourceId, sourceName, action, values});
    run.expanded = true; // ação nova pede atenção
    emit m_store->changed(mainId);
}

void ActionsOverlay::consumeReplies(const QString &mainId, const QString &sourceId)
{
    removeIf(mainId, [&sourceId](const Entry &e) {
        return e.sourceId == sourceId && e.action.kind == core::TerminalAction::Kind::Send && e.action.ephemeral;
    });
}

void ActionsOverlay::closeReplies(const QString &mainId, const QString &sourceId)
{
    removeIf(mainId, [&sourceId](const Entry &e) {
        return e.sourceId == sourceId && e.action.kind == core::TerminalAction::Kind::Send;
    });
}

void ActionsOverlay::removeIf(const QString &mainId, const std::function<bool(const Entry &)> &matches)
{
    const auto it = m_store->runs.find(mainId);
    if (it != m_store->runs.end() && it->entries.removeIf(matches) > 0) {
        emit m_store->changed(mainId);
    }
}

void ActionsOverlay::setValue(const QString &mainId, int index, int input, const QString &value)
{
    auto &entries = m_store->runs[mainId].entries;
    if (index < entries.size() && input < entries[index].values.size() && entries[index].values[input] != value) {
        entries[index].values[input] = value;
        emit m_store->valueEdited(mainId, index, input, value);
    }
}

void ActionsOverlay::showCommand(const QString &commandId)
{
    if (m_current == commandId) {
        return;
    }
    m_current = commandId;
    refresh();
}

void ActionsOverlay::refresh()
{
    const auto it = m_store->runs.constFind(m_current);
    if (it == m_store->runs.constEnd() || it->entries.isEmpty()) {
        hide();
        return;
    }
    rebuild();
    m_box->setVisible(it->expanded);
    m_collapsedButton->setVisible(!it->expanded);
    show();
    reposition();
    raise();
    QTimer::singleShot(0, this, [this]() { if (!isHidden()) { reposition(); raise(); } });
}

void ActionsOverlay::rebuild()
{
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    // Translúcida como a lupa da busca.
    QColor bg(tk::surface2());
    bg.setAlphaF(0.92);
    const QString fill = QStringLiteral("rgba(%1,%2,%3,%4)").arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alpha());
    setStyleSheet(QStringLiteral(
        "QFrame#actionsBox { background-color: %1; border: 1px solid %2; border-radius: %3px; }"
        "QToolButton#actionsCollapsedButton { background-color: %1; border: 1px solid %2; border-radius: %4px;"
        " padding: 0px; min-width: %5px; max-width: %5px; min-height: %5px; max-height: %5px; }")
        .arg(fill, tk::borderColor()).arg(tk::radiusLg())
        .arg(tk::radiusMdForHeight(tk::floatingButtonSize())).arg(tk::floatingButtonSize() - 2));
    m_collapsedButton->setIcon(LucideIcons::icon(QStringLiteral("mouse-pointer-click"), QColor(tk::infoFg()), tk::floatingIconSize()));
    m_collapsedButton->setIconSize(QSize(tk::floatingIconSize(), tk::floatingIconSize()));

    const Run run = m_store->runs.value(m_current);
    auto *header = new QWidget(m_box);
    header->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(tk::space(1), 0, 0, 0);
    auto *title = new QLabel(utils::tr(QStringLiteral("actions_overlay.title")), header);
    title->setStyleSheet(QStringLiteral("QLabel { background: transparent; border: none; color: %1; }").arg(tk::mutedFg()));
    headerLayout->addWidget(title, 1);
    auto *collapse = makeIconButton(header, QStringLiteral("minimize-2"),
                                    utils::tr(QStringLiteral("actions_overlay.collapse")), QColor(tk::mutedFg()));
    connect(collapse, &QToolButton::clicked, this, [this]() {
        m_store->runs[m_current].expanded = false;
        QTimer::singleShot(0, this, [this]() { emit m_store->changed(m_current); });
    });
    headerLayout->addWidget(collapse);
    m_rows->addWidget(header);
    header->show();

    for (int index = 0; index < run.entries.size(); ++index) {
        const Entry &e = run.entries.at(index);
        auto *row = new QToolButton(m_box);
        row->setObjectName(QStringLiteral("actionsRowButton"));
        row->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        row->setIcon(LucideIcons::icon(iconFor(e.action.kind), QColor(tk::fg()), 14));
        row->setText(e.sourceName.isEmpty()
                         ? e.action.label
                         : utils::tr(QStringLiteral("actions_overlay.via_hook")).arg(e.action.label, e.sourceName));
        row->setToolTip(tooltipFor(e.action));
        row->setCursor(Qt::PointingHandCursor);
        row->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        row->setStyleSheet(QStringLiteral(
            "QToolButton { background: transparent; color: %1; border: 1px solid %2; border-radius: %3px;"
            " padding: %4px %5px; text-align: left; }"
            "QToolButton:hover { background: %6; }")
            .arg(tk::fg(), tk::borderColor()).arg(tk::radiusMd()).arg(tk::space(1)).arg(tk::space(2)).arg(tk::hoverBg()));
        const QString mainId = m_current;
        // O digitado mora na entrada, não no widget: uma ação nova reconstrói a caixa sem apagar nada.
        const auto trigger = [this, mainId, index]() {
            const Entry entry = m_store->runs.value(mainId).entries.value(index);
            // Sai antes de agir: a ação pode fazer o processo oferecer as próximas.
            if (entry.action.ephemeral) {
                removeIf(mainId, [&entry](const Entry &e) { return e.sourceId == entry.sourceId && e.action.ephemeral; });
            }
            emit actionTriggered(mainId, entry.sourceId, entry.action, entry.values);
        };
        connect(row, &QToolButton::clicked, this, trigger);
        const QVector<core::ActionInput> inputs = core::actionInputSpecs(e.action.payload);
        // Uma escolha só e nada a digitar: o chip já é o clique, e o botão vira apenas o rótulo.
        const bool chipsAct = inputs.size() == 1 && !inputs.first().options.isEmpty();
        for (int i = 0; i < inputs.size(); ++i) {
            const core::ActionInput &input = inputs.at(i);
            if (!input.options.isEmpty()) {
                if (chipsAct) {
                    auto *title = new QLabel(row->text(), m_box);
                    title->setStyleSheet(QStringLiteral("QLabel { background: transparent; border: none; color: %1; }").arg(tk::fg()));
                    m_rows->addWidget(title);
                    title->show();
                }
                auto *chips = new QWidget(m_box);
                chips->setStyleSheet(QStringLiteral("background: transparent;"));
                auto *line = new QHBoxLayout(chips);
                line->setContentsMargins(0, 0, 0, 0);
                line->setSpacing(tk::space(1));
                auto *group = new QButtonGroup(chips);
                for (int o = 0; o < input.options.size(); ++o) {
                    const QString option = input.options.at(o);
                    auto *chip = new ActionChip(chips);
                    chip->setAttribute(Qt::WA_Hover);
                    chip->setObjectName(QStringLiteral("actionsChip"));
                    chip->setText(input.labels.at(o));
                    chip->setToolTip(chipsAct ? tooltipFor(e.action) : input.name);
                    chip->setCursor(Qt::PointingHandCursor);
                    // A altura vai por QSS: o min-height global de botão passava por cima do setFixedHeight e a linha o cortava.
                    chip->setStyleSheet(QStringLiteral("QToolButton { min-height: %1px; max-height: %1px; padding: 0px; border: none; }")
                                            .arg(tk::controlHeight()));
                    chip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
                    chip->setCheckable(!chipsAct);
                    chip->setChecked(!chipsAct && e.values.value(i) == option);
                    group->addButton(chip);
                    connect(m_store, &ActionsStore::valueEdited, chip,
                            [chip, mainId, index, i, option](const QString &id, int at, int in, const QString &value) {
                        if (chip->isCheckable() && id == mainId && at == index && in == i && value == option) {
                            chip->setChecked(true);
                        }
                    });
                    connect(chip, &QToolButton::clicked, this, [this, mainId, index, i, option, chipsAct, trigger]() {
                        setValue(mainId, index, i, option);
                        if (chipsAct) {
                            trigger();
                        }
                    });
                    line->addWidget(chip);
                }
                m_rows->addWidget(chips);
                chips->show();
                continue;
            }
            auto *field = new QLineEdit(e.values.value(i), m_box);
            field->setObjectName(QStringLiteral("actionsInput"));
            field->setPlaceholderText(input.name);
            field->setStyleSheet(QStringLiteral(
                "QLineEdit { background: %1; color: %2; border: 1px solid %3; border-radius: %4px; padding: %5px %6px; }")
                .arg(tk::bg(), tk::fg(), tk::borderColor()).arg(tk::radiusMd()).arg(tk::space(1)).arg(tk::space(2)));
            connect(field, &QLineEdit::textChanged, this, [this, mainId, index, i](const QString &text) {
                setValue(mainId, index, i, text);
            });
            connect(m_store, &ActionsStore::valueEdited, field,
                    [field, mainId, index, i](const QString &id, int at, int in, const QString &value) {
                if (id == mainId && at == index && in == i && field->text() != value) {
                    field->setText(value);
                }
            });
            connect(field, &QLineEdit::returnPressed, this, trigger);
            m_rows->addWidget(field);
            field->show();
        }
        if (chipsAct) {
            delete row;
            continue;
        }
        m_rows->addWidget(row);
        row->show();
    }
}

void ActionsOverlay::reposition()
{
    QWidget *host = parentWidget();
    if (!host) {
        return;
    }
    const bool expanded = m_box->isVisibleTo(this);
    setFixedWidth(expanded ? qMin(360, host->width() - tk::space(6)) : m_collapsedButton->width());
    m_rows->activate();
    layout()->invalidate();
    layout()->activate();
    setFixedHeight(sizeHint().height());
    int bottom = host->height();
    if (m_footer && m_footer->isVisibleTo(host)) {
        bottom = m_footer->mapTo(host, QPoint(0, 0)).y();
    }
    move(host->width() - width() - tk::space(3), qMax(0, bottom - height() - tk::space(3)));
}

bool ActionsOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (!isHidden()) {
        const QEvent::Type t = event->type();
        if (watched == parentWidget() ? t == QEvent::Resize
                                      : (t == QEvent::Show || t == QEvent::Hide || t == QEvent::Resize || t == QEvent::Move)) {
            QTimer::singleShot(0, this, [this]() { if (!isHidden()) { reposition(); raise(); } });
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace kai::ui
