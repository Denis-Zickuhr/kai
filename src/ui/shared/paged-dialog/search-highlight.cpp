#include "ui/shared/paged-dialog/search-highlight.h"

#include <QAbstractButton>
#include <QEvent>
#include <QGroupBox>
#include <QLabel>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionGroupBox>

#include "ui/shared/paged-dialog/page-tree.h"
#include "utils/design-tokens.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {

QString textOf(const QWidget *w)
{
    if (auto *label = qobject_cast<const QLabel *>(w)) {
        return label->text();
    }
    if (auto *button = qobject_cast<const QAbstractButton *>(w)) {
        return button->text();
    }
    if (auto *group = qobject_cast<const QGroupBox *>(w)) {
        return group->title();
    }
    return {};
}

// A área do texto, não a da célula inteira do layout.
QRect hitRect(const QWidget *w)
{
    if (auto *group = qobject_cast<const QGroupBox *>(w)) {
        QStyleOptionGroupBox option;
        option.initFrom(group);
        option.text = group->title();
        option.subControls = QStyle::SC_GroupBoxLabel | QStyle::SC_GroupBoxFrame;
        return group->style()->subControlRect(QStyle::CC_GroupBox, &option, QStyle::SC_GroupBoxLabel, group);
    }
    const int width = qMin(w->width(), w->sizeHint().width() + 4);
    return QRect(0, 0, width > 0 ? width : w->width(), w->height());
}

} // namespace

SearchHighlight::SearchHighlight(QWidget *page)
    : QWidget(page)
{
    setObjectName(QStringLiteral("searchHighlight"));
    setStyleSheet(QStringLiteral("#searchHighlight { background: transparent; }"));
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    page->installEventFilter(this);
    hide();
}

void SearchHighlight::setTerms(const QStringList &foldedTerms)
{
    m_terms = foldedTerms;
    sync();
}

void SearchHighlight::setErrorWidget(QWidget *widget)
{
    m_error = widget;
    sync();
}

QList<QWidget *> SearchHighlight::matches() const
{
    QList<QWidget *> out;
    if (m_terms.isEmpty()) {
        return out;
    }
    const QList<QWidget *> widgets = parentWidget()->findChildren<QWidget *>();
    for (QWidget *w : widgets) {
        if (w == this || !w->isVisibleTo(parentWidget())) {
            continue;
        }
        const QString text = textOf(w);
        // Só o que tem texto é realçado (campos sem rótulo próprio não); a dica conta para o rótulo casar.
        if (text.isEmpty()) {
            continue;
        }
        const QString folded = foldSearchText(text + QLatin1Char(' ') + w->toolTip());
        for (const QString &term : m_terms) {
            if (containsWordPrefix(folded, term)) {
                out << w;
                break;
            }
        }
    }
    return out;
}

void SearchHighlight::sync()
{
    const bool wanted = !m_terms.isEmpty() || m_error;
    setVisible(wanted);
    if (wanted) {
        setGeometry(parentWidget()->rect());
        raise();
        update();
    }
}

bool SearchHighlight::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && !isHidden()
        && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)) {
        setGeometry(parentWidget()->rect());
        raise();
        update();
    }
    return false;
}

void SearchHighlight::paintEvent(QPaintEvent *)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto box = [this](const QWidget *w) {
        const QRect r = hitRect(w);
        return QRectF(QRect(w->mapTo(parentWidget(), r.topLeft()), r.size())).adjusted(-2, 0, 2, 0);
    };
    QColor fill(tk::warningFg());
    fill.setAlpha(70);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    const QList<QWidget *> found = matches();
    for (const QWidget *w : found) {
        const QRectF r = box(w);
        const qreal radius = qMin<qreal>(tk::radiusSm(), r.height() / 2);
        painter.drawRoundedRect(r, radius, radius);
    }
    if (m_error && m_error->isVisibleTo(parentWidget())) {
        const QRectF r = QRectF(QRect(m_error->mapTo(parentWidget(), QPoint(0, 0)), m_error->size()))
                             .adjusted(-2, -2, 2, 2);
        const qreal radius = qMin<qreal>(tk::radiusMd(), r.height() / 2);
        painter.setPen(QPen(QColor(tk::dangerBg()), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(r, radius, radius);
    }
}

} // namespace kai::ui
