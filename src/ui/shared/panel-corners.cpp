#include "ui/shared/panel-corners.h"

#include "utils/design-tokens.h"

#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWidget>

namespace kai::ui {
namespace tk = utils::tokens;

namespace {

// Um canto de um painel sem bordas: pinta com a cor de trás o que fica fora do arco.
class PanelCorner : public QWidget {
public:
    PanelCorner(QWidget *panel, Qt::Corner corner)
        : QWidget(panel)
        , m_corner(corner)
    {
        setObjectName(QStringLiteral("panelCorner"));
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setStyleSheet(QStringLiteral("background: transparent;"));
        panel->installEventFilter(this);
        place();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const QEvent::Type t = event->type();
        if (t == QEvent::Resize || t == QEvent::Show || t == QEvent::ChildAdded || t == QEvent::StyleChange
            || t == QEvent::LayoutRequest || t == QEvent::DynamicPropertyChange) {
            place();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        const qreal r = width();
        const bool left = m_corner == Qt::TopLeftCorner || m_corner == Qt::BottomLeftCorner;
        const bool top = m_corner == Qt::TopLeftCorner || m_corner == Qt::TopRightCorner;
        QPainterPath square;
        square.addRect(QRectF(rect()));
        QPainterPath circle;
        circle.addEllipse(QPointF(left ? r : 0, top ? r : 0), r, r);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);
        painter.fillPath(square.subtracted(circle), QColor(tk::backdrop()));
    }

private:
    void place()
    {
        const QWidget *panel = parentWidget();
        const int r = tk::radiusMd();
        // Só sem bordas e com vão entre os painéis: compacto é reto, e com borda a moldura já desenha o canto.
        setVisible(r > 0 && tk::borderless() && !tk::flatChrome() && !panel->property("kaiBare").toBool());
        const bool left = m_corner == Qt::TopLeftCorner || m_corner == Qt::BottomLeftCorner;
        const bool top = m_corner == Qt::TopLeftCorner || m_corner == Qt::TopRightCorner;
        setGeometry(left ? 0 : panel->width() - r, top ? 0 : panel->height() - r, r, r);
        raise();
        update();
    }

    Qt::Corner m_corner;
};

} // namespace

void installPanelCorners(QWidget *panel)
{
    for (const Qt::Corner corner : {Qt::TopLeftCorner, Qt::TopRightCorner, Qt::BottomLeftCorner, Qt::BottomRightCorner}) {
        new PanelCorner(panel, corner);
    }
}

} // namespace kai::ui
