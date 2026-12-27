#include "ui/shared/tab-strip-background.h"

#include "ui/shared/panel-metrics.h"
#include "utils/design-tokens.h"

#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QTabBar>

namespace kai::ui {
namespace tk = kai::utils::tokens;

TabStripBackground::TabStripBackground(QWidget *host, QWidget *bar)
    : QWidget(host)
    , m_host(host)
    , m_bar(bar)
{
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAutoFillBackground(false);
    setStyleSheet(QStringLiteral("background: transparent; border: none;"));
    host->installEventFilter(this);
    bar->installEventFilter(this);
    reposition();
}

void TabStripBackground::reposition()
{
    const auto *tabBar = qobject_cast<QTabBar *>(m_bar);
    const bool vertical = tabBar && (tabBar->shape() == QTabBar::RoundedWest || tabBar->shape() == QTabBar::RoundedEast);
    if (vertical) {
        setGeometry(m_bar->geometry());
    } else {
        setGeometry(0, m_bar->y(), m_host->width(), m_bar->height());
    }
    lower();
}

TabStripBackground::Edges TabStripBackground::framedEdges() const
{
    // Quais lados da faixa encostam na moldura do painel (sem barra de ações ou outra faixa no caminho).
    for (const QWidget *ancestor = m_host; ancestor; ancestor = ancestor->parentWidget()) {
        if (ancestor->objectName() == QLatin1String("panelCard")) {
            // Sem moldura não há canto a acompanhar.
            if (ancestor->property("kaiBare").toBool() || tk::flatChrome()) {
                return {};
            }
            const int inset = panelFrameInset();
            const QRect r(mapTo(ancestor, QPoint(0, 0)), size());
            Edges edges;
            edges.top = r.top() <= inset;
            edges.left = r.left() <= inset;
            edges.bottom = ancestor->height() - (r.bottom() + 1) <= inset;
            edges.right = ancestor->width() - (r.right() + 1) <= inset;
            return edges;
        }
    }
    return {};
}

bool TabStripBackground::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_host || watched == m_bar) {
        switch (event->type()) {
        case QEvent::Resize:
        case QEvent::Move:
        case QEvent::Show:
        case QEvent::LayoutRequest:
        case QEvent::ChildAdded:
            reposition();
            update();
            break;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void TabStripBackground::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::StyleChange || event->type() == QEvent::PaletteChange) {
        update();
    }
}

void TabStripBackground::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    // Levemente mais escura que o fundo padrão, para contrastar com a lista.
    const QColor color = QColor(tk::bg()).darker(112);
    const auto *tabBar = qobject_cast<QTabBar *>(m_bar);
    const bool vertical = tabBar && (tabBar->shape() == QTabBar::RoundedWest || tabBar->shape() == QTabBar::RoundedEast);
    const Edges edges = framedEdges();
    // Cantos concêntricos à moldura nos lados em que a faixa a toca; os demais ficam retos. Na faixa horizontal a
    // largura é a do painel, então os dois cantos do lado tocado arredondam juntos.
    const bool tl = vertical ? (edges.top && edges.left) : edges.top;
    const bool tr = vertical ? (edges.top && edges.right) : edges.top;
    const bool bl = vertical ? (edges.bottom && edges.left) : edges.bottom;
    const bool br = vertical ? (edges.bottom && edges.right) : edges.bottom;
    if (!tl && !tr && !bl && !br) {
        painter.fillRect(rect(), color);
        return;
    }
    // Retângulo arredondado estendido além da faixa e cortado por ela: o canto reto fica fora da área visível.
    const qreal radius = panelInnerRadius();
    const QRectF r(rect());
    QPainterPath path;
    path.setFillRule(Qt::WindingFill); // sobreposição une; no odd-even padrão ela abriria um furo no canto
    path.addRoundedRect(r, radius, radius);
    // Cantos retos: cobre o arco com um quadrado do tamanho do raio.
    if (!tl) path.addRect(QRectF(r.left(), r.top(), radius, radius));
    if (!tr) path.addRect(QRectF(r.right() - radius, r.top(), radius, radius));
    if (!bl) path.addRect(QRectF(r.left(), r.bottom() - radius, radius, radius));
    if (!br) path.addRect(QRectF(r.right() - radius, r.bottom() - radius, radius, radius));
    painter.fillPath(path, color);
}

} // namespace kai::ui
