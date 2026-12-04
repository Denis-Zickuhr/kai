#include "ui/features/screenshot/pin-window.h"

#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

PinWindow::PinWindow(const QImage &image, double scale, const QPoint &position)
    : QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint), m_image(image),
      m_baseSize(QSizeF(image.size()) / (scale > 0 ? scale : 1.0))
{
    setObjectName(QStringLiteral("pinWindow"));
    setWindowTitle(utils::tr(QStringLiteral("screenshot.title")));
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_QuitOnClose, false);
    setCursor(Qt::SizeAllCursor);
    move(position);
    applySize();
}

void PinWindow::applySize()
{
    resize((m_baseSize * m_zoom).toSize().expandedTo(QSize(24, 24)));
    update();
}

void PinWindow::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(rect(), m_image);
    painter.setPen(QColor(utils::tokens::accent()));
    painter.drawRect(rect().adjusted(0, 0, -1, -1));
}

void PinWindow::mousePressEvent(QMouseEvent *event)
{
    m_grab = event->globalPosition().toPoint() - pos();
}

void PinWindow::mouseMoveEvent(QMouseEvent *event)
{
    if (event->buttons() & Qt::LeftButton) move(event->globalPosition().toPoint() - m_grab);
}

void PinWindow::mouseDoubleClickEvent(QMouseEvent *)
{
    close();
}

void PinWindow::wheelEvent(QWheelEvent *event)
{
    const double step = event->angleDelta().y() > 0 ? 1.0 : -1.0;
    if (event->modifiers() & Qt::ControlModifier) {
        setWindowOpacity(qBound(0.2, windowOpacity() + step * 0.1, 1.0));
        return;
    }
    m_zoom = qBound(0.2, m_zoom + step * 0.1, 4.0);
    applySize();
}

void PinWindow::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        close();
        return;
    }
    QWidget::keyPressEvent(event);
}

void PinWindow::contextMenuEvent(QContextMenuEvent *event)
{
    QMenu menu(this);
    QAction *copy = menu.addAction(utils::tr(QStringLiteral("screenshot.pin.copy")));
    QAction *save = menu.addAction(utils::tr(QStringLiteral("screenshot.pin.save")));
    QAction *shut = menu.addAction(utils::tr(QStringLiteral("screenshot.pin.close")));
    const QAction *chosen = menu.exec(event->globalPos());
    if (chosen == copy) emit copyRequested(m_image);
    else if (chosen == save) emit saveRequested(m_image);
    else if (chosen == shut) close();
}

} // namespace kai::ui
