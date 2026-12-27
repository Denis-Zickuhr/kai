#include "ui/features/command-editor/folder-path-bar.h"

#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QToolButton>

#include "ui/shared/icon-picker-widget.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = kai::utils::tokens;

namespace {

constexpr int kIcon = 16;

QString escaped(QString text) { return text.replace(QLatin1Char('&'), QStringLiteral("&&")); }

QColor barColor() { return QColor(tk::bg()).darker(112); }

QIcon actionIcon(const FolderActionIcon &action, bool running)
{
    if (running) {
        return LucideIcons::icon(QStringLiteral("circle-play"), QColor(tk::successFg()), kIcon);
    }
    const QIcon icon = IconPickerWidget::iconForName(action.iconName);
    return icon.isNull() ? LucideIcons::icon(QStringLiteral("play"), QColor(tk::accent()), kIcon) : icon;
}

} // namespace

FolderPathBar::FolderPathBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("folderPathBar"));
}

void FolderPathBar::setState(const QVector<PathSegment> &path, const QVector<FolderActionIcon> &actions,
                             const QSet<QString> &runningIds, int height)
{
    m_path = path;
    m_actions = actions;
    m_running = runningIds;
    setFixedHeight(height);
    rebuild();
}

QToolButton *FolderPathBar::makeButton(const QString &objectName)
{
    auto *button = new QToolButton(this);
    button->setObjectName(objectName);
    button->setCursor(Qt::PointingHandCursor);
    button->setFocusPolicy(Qt::NoFocus);
    button->setIconSize(QSize(kIcon, kIcon));
    const int side = height() - 2 * tk::space(1);
    button->setStyleSheet(QStringLiteral("QToolButton { background: transparent; color: %1; border: none;"
                                         " border-radius: %2px; padding: 0 %3px; }"
                                         "QToolButton:hover { background: %4; color: %5; }"
                                         "QToolButton::menu-indicator { image: none; width: 0; }")
                              .arg(tk::mutedFg())
                              .arg(qMin(tk::radiusMd(), side / 2))
                              .arg(tk::space(1))
                              .arg(tk::hoverBg(), tk::fg()));
    button->setFixedHeight(side);
    m_widgets.append(button);
    return button;
}

void FolderPathBar::rebuild()
{
    for (QWidget *widget : std::as_const(m_widgets)) {
        widget->hide();
        widget->deleteLater(); // o clique que navegou pode ter vindo de um deles
    }
    m_widgets.clear();
    if (m_path.size() < 2) {
        return;
    }
    const int margin = tk::space(1);
    const auto place = [this](QWidget *widget, int x, int width) {
        widget->setGeometry(x, (height() - widget->height()) / 2, width, widget->height());
        widget->show();
    };

    QToolButton *back = makeButton(QStringLiteral("folderPathBack"));
    back->setIcon(LucideIcons::icon(QStringLiteral("arrow-left"), QColor(tk::accent()), kIcon));
    back->setToolTip(utils::tr(QStringLiteral("tree.cards.back")));
    connect(back, &QToolButton::clicked, this, &FolderPathBar::backRequested);
    place(back, margin, back->sizeHint().width());
    const int start = back->geometry().right() + 1 + margin;

    // Caminho: início › ... › pasta aberta. Sem espaço, os níveis do meio (os mais antigos primeiro) viram "…".
    const auto segment = [this](int i) {
        const bool current = i == m_path.size() - 1;
        QToolButton *button = makeButton(current ? QStringLiteral("folderPathCurrent") : QStringLiteral("folderPathSegment"));
        if (i == 0) {
            button->setIcon(LucideIcons::icon(QStringLiteral("house"), QColor(tk::accent()), kIcon));
            button->setToolTip(m_path.at(i).name);
        } else {
            button->setText(escaped(m_path.at(i).name));
        }
        const QString id = m_path.at(i).id;
        if (current) {
            QFont font = button->font();
            font.setBold(true);
            button->setFont(font);
            button->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(button, &QToolButton::customContextMenuRequested, this,
                    [this, button](const QPoint &pos) { emit menuRequested(button->mapToGlobal(pos)); });
        } else {
            connect(button, &QToolButton::clicked, this, [this, id]() { emit navigateRequested(id); });
        }
        return button;
    };
    QVector<QToolButton *> crumbs;
    for (int i = 0; i < m_path.size(); ++i) {
        crumbs.append(segment(i));
    }
    const int separator = tk::space(3);
    const auto needed = [&](int hidden) {
        int total = 0;
        for (int i = 0; i < crumbs.size(); ++i) {
            if (i >= 1 && i <= hidden) {
                continue;
            }
            total += crumbs.at(i)->sizeHint().width() + (i ? separator : 0);
        }
        return total + (hidden ? separator + fontMetrics().horizontalAdvance(QStringLiteral("…")) + 2 * tk::space(3) : 0);
    };
    // Ações à direita: as soltas viram botões; grupos, expansão e o que passar de 4 ficam no menu.
    int right = width() - margin;
    const int smallest = needed(qMax(0, int(crumbs.size()) - 2));
    const int slot = 2 * kIcon;
    QVector<FolderActionIcon> inMenu;
    QVector<FolderActionIcon> loose;
    for (const FolderActionIcon &action : std::as_const(m_actions)) {
        const bool fits = start + smallest + (loose.size() + 2) * slot <= width();
        if (!action.expansion && action.group.isEmpty() && loose.size() < 4 && fits) {
            loose.append(action);
        } else {
            inMenu.append(action);
        }
    }
    if (!inMenu.isEmpty()) {
        QToolButton *more = makeButton(QStringLiteral("folderPathMore"));
        more->setIcon(LucideIcons::icon(QStringLiteral("chevron-down"), QColor(tk::accent()), kIcon));
        auto *menu = new QMenu(more);
        QString group;
        for (const FolderActionIcon &action : std::as_const(inMenu)) {
            if (action.group != group) {
                group = action.group;
                menu->addSection(group);
            }
            QAction *entry = menu->addAction(actionIcon(action, m_running.contains(action.virtualId)), escaped(action.name));
            connect(entry, &QAction::triggered, this,
                    [this, action]() { emit actionTriggered(action.commandId, action.folderId); });
        }
        more->setMenu(menu);
        more->setPopupMode(QToolButton::InstantPopup);
        right -= more->sizeHint().width();
        place(more, right, more->sizeHint().width());
    }
    for (int i = loose.size() - 1; i >= 0; --i) {
        const FolderActionIcon action = loose.at(i);
        QToolButton *button = makeButton(QStringLiteral("folderPathAction"));
        button->setIcon(actionIcon(action, m_running.contains(action.virtualId)));
        button->setToolTip(action.name);
        connect(button, &QToolButton::clicked, this,
                [this, action]() { emit actionTriggered(action.commandId, action.folderId); });
        button->setContextMenuPolicy(Qt::CustomContextMenu);
        connect(button, &QToolButton::customContextMenuRequested, this, [this, button, action](const QPoint &pos) {
            emit actionContextRequested(action.commandId, action.folderId, button->mapToGlobal(pos));
        });
        right -= button->sizeHint().width();
        place(button, right, button->sizeHint().width());
    }

    const int available = qMax(0, right - start - margin);
    int hidden = 0;
    while (hidden < crumbs.size() - 2 && needed(hidden) > available) {
        ++hidden;
    }

    int x = start;
    const auto addSeparator = [&]() {
        auto *label = new QLabel(QStringLiteral("›"), this);
        label->setStyleSheet(QStringLiteral("background: transparent; color: %1;").arg(tk::mutedFg()));
        label->setAlignment(Qt::AlignCenter);
        label->setFixedHeight(height() - 2 * tk::space(1));
        m_widgets.append(label);
        place(label, x, separator);
        x += separator;
    };
    for (int i = 0; i < crumbs.size(); ++i) {
        if (i >= 1 && i <= hidden) {
            crumbs.at(i)->hide();
            if (i == 1) {
                addSeparator();
                QToolButton *ellipsis = makeButton(QStringLiteral("folderPathEllipsis"));
                ellipsis->setText(QStringLiteral("…"));
                auto *menu = new QMenu(ellipsis);
                for (int h = 1; h <= hidden; ++h) {
                    const QString id = m_path.at(h).id;
                    connect(menu->addAction(escaped(m_path.at(h).name)), &QAction::triggered, this,
                            [this, id]() { emit navigateRequested(id); });
                }
                ellipsis->setMenu(menu);
                ellipsis->setPopupMode(QToolButton::InstantPopup);
                place(ellipsis, x, ellipsis->sizeHint().width());
                x += ellipsis->width();
            }
            continue;
        }
        if (i) {
            addSeparator();
        }
        QToolButton *button = crumbs.at(i);
        int width = button->sizeHint().width();
        if (i == crumbs.size() - 1 && x + width > right - margin) {
            width = qMax(0, right - margin - x);
            button->setText(escaped(button->fontMetrics().elidedText(m_path.at(i).name, Qt::ElideRight,
                                                                     qMax(0, width - 2 * tk::space(3)))));
            button->setToolTip(m_path.at(i).name);
        }
        place(button, x, width);
        x += width;
    }
}

void FolderPathBar::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    rebuild();
}

void FolderPathBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.fillRect(rect(), barColor());
}

} // namespace kai::ui
