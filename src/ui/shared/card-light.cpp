#include "ui/shared/card-light.h"

#include "utils/design-tokens.h"

#include <QEvent>
#include <QPainter>
#include <QPainterPath>
#include <QWidget>

namespace kai::ui {
namespace tk = utils::tokens;

namespace {

// Pintado à mão por cima do cartão (a borda fina do QSS em canto arredondado sai falhada).
class CardLight : public QWidget {
public:
    explicit CardLight(QWidget *card)
        : QWidget(card)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setStyleSheet(QStringLiteral("background: transparent;"));
        card->installEventFilter(this);
        place();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        const QEvent::Type t = event->type();
        if (t == QEvent::Resize || t == QEvent::Show || t == QEvent::ChildAdded || t == QEvent::DynamicPropertyChange) {
            place();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent *) override
    {
        const QWidget *card = parentWidget();
        // Sob uma faixa de abas o cartão não tem borda de cima.
        if (card->property("kaiTabbed").toBool()) {
            return;
        }
        const qreal left = card->property("kaiJoinLeft").toBool() ? 0 : tk::radiusMd();
        const qreal right = card->property("kaiJoinRight").toBool() ? 0 : tk::radiusMd();
        QPainter painter(this);
        paintCardLight(painter, width(), left, right);
    }

private:
    void place()
    {
        setGeometry(0, 0, parentWidget()->width(), tk::radiusMd() + 2);
        raise();
        update();
    }
};

} // namespace

void paintCardLight(QPainter &painter, int width, qreal left, qreal right)
{
    QPainterPath path(QPointF(0.5, left + 0.5));
    path.arcTo(QRectF(0.5, 0.5, 2 * left, 2 * left), 180, -90);
    path.lineTo(width - right - 0.5, 0.5);
    path.arcTo(QRectF(width - 2 * right - 0.5, 0.5, 2 * right, 2 * right), 90, -90);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(tk::lightEdge()), 1));
    painter.drawPath(path);
    painter.restore();
}

void installCardLight(QWidget *card)
{
    new CardLight(card);
}

} // namespace kai::ui
