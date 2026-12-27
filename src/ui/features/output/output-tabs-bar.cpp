#include "ui/features/output/output-tabs-bar.h"

#include "ui/layout/view-mime.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/duration-format.h"
#include "utils/translation-manager.h"

#include <QAction>
#include <QCursor>
#include <QDrag>
#include <QMimeData>
#include <QActionGroup>
#include <QFontMetrics>
#include <QImage>
#include <QLinearGradient>
#include <QHelpEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QApplication>
#include <QPainter>
#include <QPixmap>
#include <QSet>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>

#include <algorithm>

namespace kai::ui {
namespace tk = kai::utils::tokens;

namespace {
constexpr int kMargin = 6;        // respiro nas duas pontas da barra
constexpr int kTabGap = 2;        // espaço entre guias
constexpr int kPadX = 8;          // recuo interno da guia
constexpr int kInnerGap = 6;      // entre o ponto, o nome, o tempo...
constexpr int kDot = 8;           // diâmetro do ponto de status
constexpr int kTerminalIcon = 13;
constexpr int kPinIcon = 11;
int markWidth(const OutputTabInfo &tab) { return tab.terminal || tab.instance ? kTerminalIcon : kDot; }
constexpr int kUnreadDot = 6;     // marca de saída nova
constexpr int kClose = 16;        // lado da área do "×"
constexpr int kMaxTextWidth = 170;
constexpr int kVerticalInset = 3; // folga acima/abaixo da guia dentro da barra
constexpr int kOverflowWidth = 24;
constexpr int kToggleWidth = 26;   // largura do botão "+" no começo
constexpr int kFade = 14;          // faixa em que a guia cortada pela borda esmaece
constexpr int kMinSideWidth = 110;
constexpr int kMaxSideWidth = 480;
constexpr int kResizeHandle = 5;   // faixa de arraste da largura, na borda voltada para a saída
} // namespace

OutputTabsBar::OutputTabsBar(QWidget *parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("outputTabsBar"));
    setMouseTracking(true);
    applySizeConstraints();

    m_timer = new QTimer(this);
    m_timer->setInterval(1000);
    connect(m_timer, &QTimer::timeout, this, [this]() {
        clampScroll();
        update();
    });

    refreshStyle();
}

QString OutputTabsBar::statusText(OutputTabStatus status)
{
    switch (status) {
    case OutputTabStatus::Running: return utils::tr(QStringLiteral("output_tabs.status.running"));
    case OutputTabStatus::Waiting: return utils::tr(QStringLiteral("output_tabs.status.waiting"));
    case OutputTabStatus::Success: return utils::tr(QStringLiteral("output_tabs.status.success"));
    case OutputTabStatus::Failed:  return utils::tr(QStringLiteral("output_tabs.status.failed"));
    case OutputTabStatus::Skipped: return utils::tr(QStringLiteral("output_tabs.status.skipped"));
    case OutputTabStatus::Idle:    break;
    }
    return utils::tr(QStringLiteral("output_tabs.status.idle"));
}

QColor OutputTabsBar::dotColor(OutputTabStatus status) const
{
    switch (status) {
    case OutputTabStatus::Running: return QColor(tk::successFg());
    case OutputTabStatus::Waiting: return QColor(tk::warningFg());
    case OutputTabStatus::Failed:  return QColor(tk::errorFg());
    case OutputTabStatus::Skipped: return QColor(tk::infoFg());
    case OutputTabStatus::Success:
    case OutputTabStatus::Idle:    break;
    }
    return QColor(tk::mutedFg());
}

QStringList OutputTabsBar::ids() const
{
    QStringList list;
    for (const OutputTabInfo &tab : m_tabs) {
        list << tab.id;
    }
    return list;
}

bool OutputTabsBar::hasTab(const QString &id) const
{
    return indexOf(id) >= 0;
}

int OutputTabsBar::indexOf(const QString &id) const
{
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (m_tabs.at(i).id == id) {
            return i;
        }
    }
    return -1;
}

void OutputTabsBar::setTabs(const QVector<OutputTabInfo> &tabs)
{
    const QStringList previousIds = ids();
    m_tabs = tabs;
    m_dragActive = false; // uma lista nova de fora desfaz um arrasto em andamento
    unsetCursor();
    const QDateTime now = QDateTime::currentDateTime();
    QSet<QString> present;
    for (const OutputTabInfo &tab : m_tabs) {
        present.insert(tab.id);
        const bool timed = tab.status == OutputTabStatus::Running || tab.status == OutputTabStatus::Waiting;
        if (timed && tab.startedAt.isValid()) {
            m_started.insert(tab.id, tab.startedAt);
        } else if (timed && !m_started.contains(tab.id)) {
            m_started.insert(tab.id, now);
        } else if (!timed) {
            m_started.remove(tab.id);
            m_elapsedWidth.remove(tab.id);
        }
    }
    for (auto it = m_unread.begin(); it != m_unread.end();) {
        it = present.contains(it.key()) ? std::next(it) : m_unread.erase(it);
    }
    for (auto it = m_started.begin(); it != m_started.end();) {
        it = present.contains(it.key()) ? std::next(it) : m_started.erase(it);
    }
    for (auto it = m_elapsedWidth.begin(); it != m_elapsedWidth.end();) {
        it = present.contains(it.key()) ? std::next(it) : m_elapsedWidth.erase(it);
    }
    m_hover = -1;
    updateVisibility();
    updateTimer();
    clampScroll();
    // Um estado que mudou (rodando -> pronto) não mexe na rolagem: quem estava olhando guias antigas não é puxado de volta.
    // Só guia que entra, sai ou muda de lugar traz a atual à vista.
    if (previousIds != ids()) {
        ensureCurrentVisible();
    }
    update();
}

void OutputTabsBar::setCurrent(const QString &id)
{
    if (m_current == id && !m_unread.contains(id)) {
        return;
    }
    m_current = id;
    m_unread.remove(id);
    ensureCurrentVisible();
    update();
}

void OutputTabsBar::markActivity(const QString &id)
{
    if (id == m_current || indexOf(id) < 0 || m_unread.value(id)) {
        return;
    }
    m_unread.insert(id, true);
    update();
}

void OutputTabsBar::noteRunStarted(const QString &id)
{
    m_started.insert(id, QDateTime::currentDateTime());
    m_elapsedWidth.remove(id);
    update();
}

void OutputTabsBar::setStripAllowed(bool allowed)
{
    m_allowed = allowed;
    updateVisibility();
}

void OutputTabsBar::updateVisibility()
{
    // Sempre presente (com a saída expandida): vazia, só mostra uma dica — a barra não aparece e some conforme os
    // comandos rodam, o que fazia o painel "pular" de altura.
    setVisible(m_allowed);
}

void OutputTabsBar::updateTimer()
{
    const bool needed = std::any_of(m_tabs.cbegin(), m_tabs.cend(), [](const OutputTabInfo &tab) {
        return tab.status == OutputTabStatus::Running || tab.status == OutputTabStatus::Waiting;
    });
    if (needed && !m_timer->isActive()) {
        m_timer->start();
    } else if (!needed) {
        m_timer->stop();
    }
}

void OutputTabsBar::setBarHeight(int height)
{
    m_barHeight = std::max(20, height);
    applySizeConstraints();
    update();
}

void OutputTabsBar::setEdge(Edge edge)
{
    if (m_edge == edge) {
        return;
    }
    m_edge = edge;
    m_scroll = 0;
    applySizeConstraints();
    ensureCurrentVisible();
    update();
}

void OutputTabsBar::applySizeConstraints()
{
    setMinimumSize(0, 0);
    setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    if (isVertical()) {
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Ignored);
        setFixedWidth(m_sideWidth);
    } else {
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setFixedHeight(m_barHeight);
    }
}

int OutputTabsBar::rowHeight() const
{
    return std::max(10, m_barHeight - 1 - 2 * kVerticalInset);
}

void OutputTabsBar::setSideWidth(int width)
{
    m_sideWidth = std::clamp(width, kMinSideWidth, kMaxSideWidth);
    if (isVertical()) {
        setFixedWidth(m_sideWidth);
        update();
    }
}

bool OutputTabsBar::onResizeHandle(const QPoint &pos) const
{
    if (!isVertical()) {
        return false;
    }
    return m_edge == Edge::Left ? pos.x() >= width() - kResizeHandle : pos.x() < kResizeHandle;
}

// Largura do nome numa guia: na lateral é o que sobra da linha; na horizontal, o texto até o teto.
int OutputTabsBar::textWidth(const OutputTabInfo &tab, const QRect &rect, const QString &elapsed) const
{
    const QFontMetrics metrics(font());
    if (!isVertical()) {
        return metrics.horizontalAdvance(metrics.elidedText(tab.title, Qt::ElideRight, kMaxTextWidth));
    }
    int room = rect.width() - kPadX - markWidth(tab) - 2 * kInnerGap - kClose - kPadX / 2;
    if (!elapsed.isEmpty()) {
        room -= kInnerGap + metrics.horizontalAdvance(elapsed);
    }
    if (tab.pinned) {
        room -= kInnerGap + kPinIcon;
    }
    return std::max(0, room);
}

void OutputTabsBar::refreshStyle()
{
    update();
}

QString OutputTabsBar::elapsedText(const OutputTabInfo &tab) const
{
    if (tab.terminal || (tab.status != OutputTabStatus::Running && tab.status != OutputTabStatus::Waiting)) {
        return QString();
    }
    const auto it = m_started.constFind(tab.id);
    if (it == m_started.constEnd()) {
        return QString();
    }
    return utils::formatShortDuration(it->msecsTo(QDateTime::currentDateTime()));
}

OutputTabsBar::Layout OutputTabsBar::computeLayout() const
{
    Layout layout;
    const QFontMetrics metrics(font());
    const bool vertical = isVertical();
    const int tabHeight = vertical ? rowHeight() : std::max(10, height() - 1 - 2 * kVerticalInset);
    int at = (vertical ? kVerticalInset : kMargin) + leadingLength() - m_scroll;
    for (const OutputTabInfo &tab : m_tabs) {
        const QString elapsed = elapsedText(tab);
        QRect rect;
        if (vertical) {
            rect = QRect(kVerticalInset, at, width() - 1 - 2 * kVerticalInset, tabHeight);
        } else {
            const QString text = metrics.elidedText(tab.title, Qt::ElideRight, kMaxTextWidth);
            int length = kPadX + markWidth(tab) + kInnerGap + metrics.horizontalAdvance(text);
            if (!elapsed.isEmpty()) {
                int &widest = m_elapsedWidth[tab.id];
                widest = std::max(widest, metrics.horizontalAdvance(elapsed));
                length += kInnerGap + widest;
            }
            if (tab.pinned) {
                length += kInnerGap + kPinIcon;
            }
            length += kInnerGap + kClose + kPadX / 2;
            rect = QRect(at, kVerticalInset, length, tabHeight);
        }
        layout.tabs.append(rect);
        layout.closes.append(QRect(rect.right() - kPadX / 2 - kClose + 1, rect.top() + (tabHeight - kClose) / 2, kClose, kClose));
        at += (vertical ? rect.height() : rect.width()) + kTabGap;
    }
    layout.contentLength = at + m_scroll + (vertical ? kVerticalInset : kMargin) - kTabGap;
    layout.viewportLength = usableLength() - (layout.contentLength > usableLength() ? kOverflowWidth : 0);
    return layout;
}

void OutputTabsBar::clampScroll()
{
    const Layout layout = computeLayout();
    const int maxScroll = std::max(0, layout.contentLength - layout.viewportLength);
    m_scroll = std::clamp(m_scroll, 0, maxScroll);
}

void OutputTabsBar::ensureCurrentVisible()
{
    const int index = indexOf(m_current);
    if (index < 0) {
        return;
    }
    const Layout layout = computeLayout();
    const QRect rect = layout.tabs.at(index);
    const int start = along(rect.topLeft());
    const int end = along(rect.bottomRight());
    // Dentro da faixa em que as guias esmaecem, para a atual (e o "×" dela) aparecer inteira.
    const int first = leadingLength() + kFade;
    const int last = layout.viewportLength - kFade;
    if (start < first) {
        m_scroll -= first - start;
    } else if (end > last) {
        // Uma guia maior que a faixa mostra o começo dela (o nome), não o fim.
        m_scroll += std::min(end - last, start - first);
    }
    clampScroll();
}

int OutputTabsBar::leadingLength() const
{
    if (!m_quickRunVisible) {
        return 0;
    }
    // O "+" e a lupa, no começo da barra.
    return isVertical() ? rowHeight() + kVerticalInset : 2 * kToggleWidth;
}

int OutputTabsBar::usableLength() const
{
    return isVertical() ? height() : width();
}

void OutputTabsBar::setQuickRunVisible(bool visible)
{
    if (m_quickRunVisible == visible) {
        return;
    }
    m_quickRunVisible = visible;
    clampScroll();
    update();
}

QRect OutputTabsBar::newShellRect() const
{
    if (!m_quickRunVisible) {
        return QRect();
    }
    if (isVertical()) {
        return QRect(kResizeHandle, kVerticalInset, kToggleWidth - kMargin / 2, rowHeight());
    }
    return QRect(kMargin / 2, kVerticalInset, kToggleWidth - kMargin / 2, std::max(10, height() - 1 - 2 * kVerticalInset));
}

QRect OutputTabsBar::quickRunRect() const
{
    const QRect first = newShellRect();
    if (!first.isValid()) {
        return first;
    }
    return first.translated(isVertical() ? first.width() : kToggleWidth, 0);
}

bool OutputTabsBar::isOverflowing() const
{
    return computeLayout().contentLength > usableLength();
}

QRect OutputTabsBar::overflowRect() const
{
    if (!isOverflowing()) {
        return QRect();
    }
    if (isVertical()) {
        return QRect(kVerticalInset, usableLength() - kOverflowWidth, width() - 1 - 2 * kVerticalInset, kOverflowWidth - kMargin / 2);
    }
    return QRect(usableLength() - kOverflowWidth, kVerticalInset, kOverflowWidth - kMargin / 2, std::max(10, height() - 1 - 2 * kVerticalInset));
}

void OutputTabsBar::resizeEvent(QResizeEvent *)
{
    // Estreitou a janela: a guia em foco continua à vista.
    clampScroll();
    ensureCurrentVisible();
    update();
}

int OutputTabsBar::indexAt(const QPoint &pos) const
{
    const Layout layout = computeLayout();
    for (int i = 0; i < layout.tabs.size(); ++i) {
        if (layout.tabs.at(i).contains(pos) && along(pos) >= leadingLength() && along(pos) < layout.viewportLength) {
            return i;
        }
    }
    return -1;
}

QString OutputTabsBar::tabAt(const QPoint &pos) const
{
    const int index = indexAt(pos);
    return index < 0 ? QString() : m_tabs.at(index).id;
}

QRect OutputTabsBar::tabRect(const QString &id) const
{
    const int index = indexOf(id);
    return index < 0 ? QRect() : computeLayout().tabs.at(index);
}

QRect OutputTabsBar::closeRect(const QString &id) const
{
    const int index = indexOf(id);
    return index < 0 ? QRect() : computeLayout().closes.at(index);
}

void OutputTabsBar::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const Layout layout = computeLayout();
    const QFontMetrics metrics(font());
    const QColor fg(tk::fg());
    const QColor muted(tk::mutedFg());
    const int radius = tk::radiusSm();

    const bool vertical = isVertical();
    // Só a coluna lateral tem plano próprio (sem execuções ela se confundiria com a saída); no topo ou embaixo, não.
    if (vertical) {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(tk::surface2()));
        // Na Saída sem moldura (perspectiva Terminal) a coluna encosta na janela: cantos retos.
        bool bare = tk::flatChrome();
        for (const QWidget *host = parentWidget(); host && !bare; host = host->parentWidget()) {
            bare = host->property("kaiBare").toBool();
        }
        painter.drawRoundedRect(QRectF(rect()), bare ? 0 : radius, bare ? 0 : radius);
    }
    if (m_tabs.isEmpty() && !vertical) { // nas laterais a coluna vazia fica limpa
        QColor hint = muted;
        hint.setAlpha(170);
        painter.setPen(hint);
        const int room = std::max(0, width() - 2 * kMargin - kPadX - leadingLength());
        painter.drawText(QRect(kMargin + kPadX + leadingLength(), 0, room, height() - 1), Qt::AlignVCenter | Qt::AlignLeft,
                         metrics.elidedText(utils::tr(QStringLiteral("output_tabs.empty")), Qt::ElideRight, room));
    }

    const auto paintLeading = [&](const QRect &button, bool hovered, const QString &icon) {
        if (!button.isValid()) {
            return;
        }
        if (hovered) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(tk::hoverBg()));
            painter.drawRoundedRect(QRectF(button), radius, radius);
        }
        constexpr int kIcon = 14;
        const QRect iconRect(button.left() + (button.width() - kIcon) / 2,
                             button.top() + (button.height() - kIcon) / 2, kIcon, kIcon);
        LucideIcons::icon(icon, hovered ? fg : muted, kIcon).paint(&painter, iconRect);
    };
    paintLeading(newShellRect(), m_hoverNewShell, QStringLiteral("plus"));
    paintLeading(quickRunRect(), m_hoverQuickRun, QStringLiteral("chevron-down"));

    // As guias rolam entre os botões das pontas. Onde ainda há guia escondida a faixa esmaece, em vez de a guia cortada
    // ficar colada no ícone; sem nada escondido, só se recorta.
    const int stripLength = std::max(0, layout.viewportLength - leadingLength());
    const QRect strip = vertical ? QRect(0, leadingLength(), width(), stripLength)
                                 : QRect(leadingLength(), 0, stripLength, height());
    const bool fadeStart = m_scroll > 0;
    const bool fadeEnd = m_scroll < std::max(0, layout.contentLength - layout.viewportLength);
    if (stripLength > 0 && !strip.isEmpty()) {
        if (!fadeStart && !fadeEnd) {
            painter.save();
            painter.setClipRect(strip);
            paintTabs(painter, layout);
            painter.restore();
        } else {
            const qreal ratio = devicePixelRatioF();
            QImage image((QSizeF(strip.size()) * ratio).toSize(), QImage::Format_ARGB32_Premultiplied);
            image.setDevicePixelRatio(ratio);
            image.fill(Qt::transparent);
            {
                QPainter inner(&image);
                inner.setRenderHint(QPainter::Antialiasing, true);
                inner.setFont(font());
                inner.translate(-strip.left(), -strip.top());
                paintTabs(inner, layout);
                inner.resetTransform();
                inner.setCompositionMode(QPainter::CompositionMode_DestinationIn);
                const qreal edge = std::min<qreal>(kFade, stripLength / 2.0) / stripLength;
                QLinearGradient mask(0, 0, vertical ? 0 : stripLength, vertical ? stripLength : 0);
                mask.setColorAt(0, fadeStart ? QColor(0, 0, 0, 0) : QColor(0, 0, 0, 255));
                mask.setColorAt(edge, QColor(0, 0, 0, 255));
                mask.setColorAt(1 - edge, QColor(0, 0, 0, 255));
                mask.setColorAt(1, fadeEnd ? QColor(0, 0, 0, 0) : QColor(0, 0, 0, 255));
                inner.fillRect(QRect(QPoint(0, 0), strip.size()), mask);
            }
            painter.drawImage(strip.topLeft(), image);
        }
    }

    // O botão com a lista de todas as guias, pintado como uma guia: mesmo topo, mesma altura, ícone no centro exato.
    const QRect overflow = overflowRect();
    if (overflow.isValid()) {
        if (m_hoverOverflow) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(tk::hoverBg()));
            painter.drawRoundedRect(QRectF(overflow), radius, radius);
        }
        constexpr int kIconSide = 14;
        const QRect iconRect(overflow.left() + (overflow.width() - kIconSide) / 2,
                             overflow.top() + (overflow.height() - kIconSide) / 2, kIconSide, kIconSide);
        LucideIcons::icon(QStringLiteral("ellipsis"), m_hoverOverflow ? fg : muted, kIconSide).paint(&painter, iconRect);
    }

    // Linha separadora do lado da saída, como a do container de ações. Nas laterais não há: o painel já tem moldura.
    if (!vertical) {
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setPen(QColor(tk::borderColor()));
        const int y = m_edge == Edge::Top ? height() - 1 : 0;
        if (!tk::borderless()) {
            painter.drawLine(0, y, width(), y);
        }
    }
}

// As guias, em coordenadas do widget (o chamador recorta/esmaece). A arrastada é pintada por último e acompanha o mouse.
void OutputTabsBar::paintTabs(QPainter &painter, const Layout &layout) const
{
    const QFontMetrics metrics(font());
    const QColor fg(tk::fg());
    const QColor muted(tk::mutedFg());
    const int radius = tk::radiusSm();
    QVector<int> paintOrder;
    const bool dragging = m_dragActive && m_pressed >= 0 && m_pressed < m_tabs.size();
    for (int i = 0; i < m_tabs.size(); ++i) {
        if (!(dragging && i == m_pressed)) {
            paintOrder.append(i);
        }
    }
    if (dragging) {
        paintOrder.append(m_pressed);
    }
    for (const int i : std::as_const(paintOrder)) {
        const OutputTabInfo &tab = m_tabs.at(i);
        QRect rect = layout.tabs.at(i);
        QRect closeArea = layout.closes.at(i);
        if (dragging && i == m_pressed) {
            const int delta = m_dragX - along(rect.topLeft());
            const QPoint offset = isVertical() ? QPoint(0, delta) : QPoint(delta, 0);
            rect.translate(offset);
            closeArea.translate(offset);
        }
        if (along(rect.bottomRight()) < 0 || along(rect.topLeft()) > layout.viewportLength) {
            continue;
        }
        const bool current = tab.id == m_current;
        const bool hovered = i == m_hover;

        if (current || hovered) {
            QColor fill(current ? tk::selBg() : tk::hoverBg());
            if (current) {
                fill.setAlpha(150);
            }
            painter.setPen(Qt::NoPen);
            painter.setBrush(fill);
            painter.drawRoundedRect(QRectF(rect), radius, radius);
        }
        if (current) {
            painter.setPen(QPen(QColor(tk::accent()), 2, Qt::SolidLine, Qt::RoundCap));
            // O traço de foco fica na borda voltada para a saída.
            switch (m_edge) {
            case Edge::Top: painter.drawLine(rect.left() + radius, rect.bottom(), rect.right() - radius, rect.bottom()); break;
            case Edge::Bottom: painter.drawLine(rect.left() + radius, rect.top(), rect.right() - radius, rect.top()); break;
            case Edge::Left: painter.drawLine(rect.right(), rect.top() + radius, rect.right(), rect.bottom() - radius); break;
            case Edge::Right: painter.drawLine(rect.left(), rect.top() + radius, rect.left(), rect.bottom() - radius); break;
            }
        }

        int x = rect.left() + kPadX;
        const int centerY = rect.center().y();
        painter.setPen(Qt::NoPen);
        painter.setBrush(dotColor(tab.status));
        if (tab.terminal || tab.instance) {
            LucideIcons::icon(tab.terminal ? QStringLiteral("square-terminal") : QStringLiteral("copy"),
                              dotColor(tab.status), kTerminalIcon)
                .paint(&painter, QRect(x, centerY - kTerminalIcon / 2, kTerminalIcon, kTerminalIcon));
        } else {
            painter.drawEllipse(QRectF(x, centerY - kDot / 2.0, kDot, kDot));
        }
        x += markWidth(tab) + kInnerGap;

        const QString elapsed = elapsedText(tab);
        const QString text = metrics.elidedText(tab.title, Qt::ElideRight, textWidth(tab, rect, elapsed));
        painter.setPen(current || hovered ? fg : muted);
        painter.drawText(QRect(x, rect.top(), metrics.horizontalAdvance(text) + 2, rect.height()),
                         Qt::AlignVCenter | Qt::AlignLeft, text);
        x += metrics.horizontalAdvance(text);

        if (tab.pinned) {
            x += kInnerGap;
            LucideIcons::icon(QStringLiteral("pin"), muted, kPinIcon)
                .paint(&painter, QRect(x, centerY - kPinIcon / 2, kPinIcon, kPinIcon));
            x += kPinIcon;
        }

        if (!elapsed.isEmpty()) {
            x += kInnerGap;
            QColor dim = muted;
            dim.setAlpha(190);
            painter.setPen(dim);
            painter.drawText(QRect(x, rect.top(), metrics.horizontalAdvance(elapsed) + 2, rect.height()),
                             Qt::AlignVCenter | Qt::AlignLeft, elapsed);
        }
        if (!current && !hovered && m_unread.contains(tab.id)) {
            // A marca de saída nova usa o lugar do "×" (que só aparece sob o mouse): não muda a largura da guia.
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(tk::accent()));
            painter.drawEllipse(QRectF(closeArea.center().x() - kUnreadDot / 2.0, centerY - kUnreadDot / 2.0, kUnreadDot, kUnreadDot));
        }

        if (current || hovered) {
            const QRect close = closeArea;
            if (hovered && m_hoverClose) {
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(tk::hoverBg()));
                painter.drawRoundedRect(QRectF(close), radius, radius);
            }
            const QIcon icon = LucideIcons::icon(QStringLiteral("x"), hovered && m_hoverClose ? fg : muted, 12);
            icon.paint(&painter, close.adjusted(2, 2, -2, -2));
        }
    }
}

void OutputTabsBar::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton && onResizeHandle(event->position().toPoint())) {
        m_resizing = true;
        m_resizeStartX = int(event->globalPosition().x());
        m_resizeStartWidth = m_sideWidth;
        return;
    }
    m_pressedNewShell = newShellRect().contains(event->position().toPoint());
    if (m_pressedNewShell) {
        return;
    }
    m_pressedQuickRun = quickRunRect().contains(event->position().toPoint());
    m_pressedOverflow = overflowRect().contains(event->position().toPoint());
    m_pressed = indexAt(event->position().toPoint());
    m_dragActive = false;
    m_pressedClose = false;
    if (m_pressed >= 0) {
        const Layout layout = computeLayout();
        m_pressedClose = layout.closes.at(m_pressed).contains(event->position().toPoint());
        m_pressPos = event->position().toPoint();
        m_dragGrab = along(m_pressPos) - along(layout.tabs.at(m_pressed).topLeft());
        m_dragOrigin = m_pressed;
    }
    if (m_pressed < 0 && !m_pressedOverflow && !m_pressedQuickRun) {
        QWidget::mousePressEvent(event);
    }
}

void OutputTabsBar::mouseDoubleClickEvent(QMouseEvent *event)
{
    const int index = indexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0 && m_tabs.at(index).terminal
        && !closeRect(m_tabs.at(index).id).contains(event->position().toPoint())) {
        emit tabRenameRequested(m_tabs.at(index).id);
        return;
    }
    mousePressEvent(event);
}

void OutputTabsBar::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_resizing) {
        m_resizing = false;
        emit sideWidthChanged(m_sideWidth);
        return;
    }
    if (m_dragActive) {
        // Soltou depois de arrastar: a ordem final vale (não é um clique na guia).
        m_dragActive = false;
        unsetCursor();
        const int finalIndex = m_pressed;
        m_pressed = -1;
        if (finalIndex >= 0 && finalIndex < m_tabs.size() && finalIndex != m_dragOrigin) {
            emit tabMoved(m_tabs.at(finalIndex).id, finalIndex);
        }
        update();
        return;
    }
    if (m_pressedNewShell) {
        m_pressedNewShell = false;
        if (event->button() == Qt::LeftButton && newShellRect().contains(event->position().toPoint())) {
            emit newShellRequested();
        }
        return;
    }
    if (m_pressedQuickRun) {
        m_pressedQuickRun = false;
        if (event->button() == Qt::LeftButton && quickRunRect().contains(event->position().toPoint())) {
            emit quickRunRequested();
        }
        return;
    }
    if (m_pressedOverflow) {
        m_pressedOverflow = false;
        if (event->button() == Qt::LeftButton && overflowRect().contains(event->position().toPoint())) {
            showOverflowMenu();
        }
        return;
    }
    const int index = indexAt(event->position().toPoint());
    const int pressed = m_pressed;
    m_pressed = -1;
    if (index < 0 || index != pressed) {
        return;
    }
    // Cópia: quem escuta costuma trocar a seleção, o que reconstrói as guias (setTabs) e destruiria uma referência
    // para dentro de m_tabs no meio do próprio slot (crash ao alternar entre sessões KIP).
    const QString tabId = m_tabs.at(index).id;
    if (event->button() == Qt::MiddleButton) {
        emit tabCloseRequested(tabId);
    } else if (event->button() == Qt::RightButton) {
        emit tabContextRequested(tabId, event->globalPosition().toPoint());
    } else if (event->button() == Qt::LeftButton) {
        const bool onClose = computeLayout().closes.at(index).contains(event->position().toPoint());
        if (onClose) {
            emit tabCloseRequested(tabId);
        } else {
            emit tabActivated(tabId);
        }
    }
}

// Reordena as guias conforme o mouse passa pelo meio das vizinhas; a guia arrastada acompanha o mouse.
void OutputTabsBar::updateDrag(const QPoint &pos)
{
    const Layout first = computeLayout();
    // Perto das bordas, rola a faixa para dar espaço de soltar nas guias escondidas.
    if (along(pos) < leadingLength() + 24) {
        m_scroll -= 10;
    } else if (along(pos) > first.viewportLength - 24) {
        m_scroll += 10;
    }
    clampScroll();
    m_dragX = along(pos) - m_dragGrab;
    for (;;) {
        const Layout layout = computeLayout();
        const QRect mine = layout.tabs.at(m_pressed);
        const int center = m_dragX + (isVertical() ? mine.height() : mine.width()) / 2;
        if (m_pressed > 0 && center < along(layout.tabs.at(m_pressed - 1).center())) {
            m_tabs.swapItemsAt(m_pressed, m_pressed - 1);
            --m_pressed;
        } else if (m_pressed + 1 < m_tabs.size() && center > along(layout.tabs.at(m_pressed + 1).center())) {
            m_tabs.swapItemsAt(m_pressed, m_pressed + 1);
            ++m_pressed;
        } else {
            break;
        }
    }
    update();
}

// Puxar a guia para longe da barra (para cima ou para baixo) a transforma num painel arrastável: soltar numa zona do
// quadro abre a execução ali, ao lado da Saída (dois logs visíveis ao mesmo tempo).
void OutputTabsBar::startExternalDrag()
{
    if (m_pressed < 0 || m_pressed >= m_tabs.size()) {
        return;
    }
    const OutputTabInfo tab = m_tabs.at(m_pressed);
    const QRect tabRect = computeLayout().tabs.at(m_pressed);
    m_dragActive = false;
    m_pressed = -1;
    unsetCursor();
    update();

    auto *mime = new QMimeData;
    mime->setData(layout::kViewMimeType, (QStringLiteral("run:") + tab.id).toUtf8());
    auto *drag = new QDrag(this);
    drag->setMimeData(mime);
    QPixmap pixmap(tabRect.size() * devicePixelRatioF());
    pixmap.setDevicePixelRatio(devicePixelRatioF());
    pixmap.fill(Qt::transparent);
    render(&pixmap, QPoint(), QRegion(tabRect));
    drag->setPixmap(pixmap);
    drag->setHotSpot(QPoint(tabRect.width() / 2, tabRect.height() / 2));
    emit tabDragStarted(tab.id);
    const Qt::DropAction action = drag->exec(Qt::CopyAction);
    emit tabDragFinished(tab.id, action, QCursor::pos());
}

void OutputTabsBar::mouseMoveEvent(QMouseEvent *event)
{
    const QPoint pos = event->position().toPoint();
    if (m_resizing) {
        const int delta = int(event->globalPosition().x()) - m_resizeStartX;
        int wanted = m_resizeStartWidth + (m_edge == Edge::Left ? delta : -delta);
        if (parentWidget()) {
            wanted = std::min(wanted, parentWidget()->width() - 200); // a saída não some
        }
        setSideWidth(wanted);
        return;
    }
    if (m_pressed < 0 && onResizeHandle(pos)) {
        setCursor(Qt::SizeHorCursor);
        m_hover = -1;
        update();
        return;
    }
    if (cursor().shape() == Qt::SizeHorCursor) {
        unsetCursor();
    }
    constexpr int kDragOutMargin = 18;
    const int across = isVertical() ? pos.x() : pos.y();
    const int thickness = isVertical() ? width() : height();
    if (m_pressed >= 0 && !m_pressedClose && (event->buttons() & Qt::LeftButton)
        && m_externalDragAllowed && m_externalDragAllowed()
        && (across < -kDragOutMargin || across > thickness + kDragOutMargin)) {
        startExternalDrag();
        return;
    }
    if (m_pressed >= 0 && !m_pressedClose && (event->buttons() & Qt::LeftButton)) {
        if (!m_dragActive && (pos - m_pressPos).manhattanLength() >= QApplication::startDragDistance() && m_tabs.size() > 1) {
            m_dragActive = true;
            setCursor(Qt::ClosedHandCursor);
        }
        if (m_dragActive) {
            updateDrag(pos);
            return;
        }
    }
    const int index = indexAt(pos);
    const bool onClose = index >= 0 && computeLayout().closes.at(index).contains(pos);
    const bool onOverflow = overflowRect().contains(pos);
    const bool onQuickRun = quickRunRect().contains(pos);
    const bool onNewShell = newShellRect().contains(pos);
    if (index != m_hover || onClose != m_hoverClose || onOverflow != m_hoverOverflow
        || onQuickRun != m_hoverQuickRun || onNewShell != m_hoverNewShell) {
        m_hoverQuickRun = onQuickRun;
        m_hoverNewShell = onNewShell;
        m_hover = index;
        m_hoverClose = onClose;
        m_hoverOverflow = onOverflow;
        setCursor(index >= 0 || onOverflow || onQuickRun ? Qt::PointingHandCursor : Qt::ArrowCursor);
        update();
    }
    QWidget::mouseMoveEvent(event);
}

void OutputTabsBar::leaveEvent(QEvent *event)
{
    if (m_hover != -1 || m_hoverOverflow || m_hoverQuickRun || m_hoverNewShell) {
        m_hover = -1;
        m_hoverNewShell = false;
        m_hoverQuickRun = false;
        m_hoverClose = false;
        m_hoverOverflow = false;
        update();
    }
    QWidget::leaveEvent(event);
}

void OutputTabsBar::wheelEvent(QWheelEvent *event)
{
    const QPoint delta = event->angleDelta();
    const int amount = delta.y() != 0 ? delta.y() : delta.x();
    if (amount == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    const int before = m_scroll;
    m_scroll -= amount / 2;
    clampScroll();
    if (m_scroll != before) {
        update();
    }
    event->accept();
}

bool OutputTabsBar::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTip) {
        const auto *help = static_cast<QHelpEvent *>(event);
        if (newShellRect().contains(help->pos())) {
            QToolTip::showText(help->globalPos(), utils::tr(QStringLiteral("output_tabs.new_terminal.tooltip")), this);
            return true;
        }
        if (quickRunRect().contains(help->pos())) {
            QToolTip::showText(help->globalPos(), utils::tr(QStringLiteral("output_tabs.quick_run.tooltip")), this);
            return true;
        }
        if (overflowRect().contains(help->pos())) {
            QToolTip::showText(help->globalPos(), utils::tr(QStringLiteral("output_tabs.overflow.tooltip")), this);
            return true;
        }
        const int index = indexAt(help->pos());
        if (index < 0) {
            QToolTip::hideText();
            return true;
        }
        const bool onClose = computeLayout().closes.at(index).contains(help->pos());
        QToolTip::showText(help->globalPos(),
                           onClose ? utils::tr(QStringLiteral("output_tabs.close.tooltip")) : m_tabs.at(index).tooltip, this);
        return true;
    }
    return QWidget::event(event);
}

void OutputTabsBar::showOverflowMenu()
{
    QMenu menu(this);
    auto *group = new QActionGroup(&menu);
    for (const OutputTabInfo &tab : m_tabs) {
        QPixmap dot(12, 12);
        dot.fill(Qt::transparent);
        {
            QPainter painter(&dot);
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setPen(Qt::NoPen);
            painter.setBrush(dotColor(tab.status));
            painter.drawEllipse(QRectF(2, 2, 8, 8));
        }
        QAction *action = menu.addAction(QIcon(dot), tab.title);
        action->setCheckable(true);
        action->setChecked(tab.id == m_current);
        action->setData(tab.id);
        action->setToolTip(tab.tooltip);
        group->addAction(action);
    }
    if (QAction *chosen = menu.exec(mapToGlobal(isVertical() ? overflowRect().topRight() : QPoint(overflowRect().left(), height())))) {
        emit tabActivated(chosen->data().toString());
    }
}

} // namespace kai::ui
