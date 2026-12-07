#include "ui/shared/combo-popup-filter.h"
#include "ui/features/screenshot/stamp-picker-popup.h"

#include <QGridLayout>
#include <QLineEdit>
#include <QPainter>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/features/screenshot/stamps.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;

StampPickerPopup::StampPickerPopup(QWidget *parent) : QFrame(parent, Qt::Popup)
{
    setObjectName(QStringLiteral("captureStampPopup"));
    makeRoundedPopup(this);
    setAttribute(Qt::WA_DeleteOnClose);
    setStyleSheet(QStringLiteral(
        "QFrame#captureStampPopup { background: %1; border: 1px solid %2; border-radius: %3px; }"
        "QFrame#captureStampPopup QToolButton { background: transparent; border: none; border-radius: %4px; padding: 4px; }"
        "QFrame#captureStampPopup QToolButton:hover { background: %5; }"
        "QFrame#captureStampPopup QLineEdit { background: %1; color: %6; border: 1px solid %2; border-radius: %4px; padding: 4px; }"
        "QFrame#captureStampPopup QWidget#stampGrid { background: transparent; }")
        .arg(tk::surface2(), tk::borderColor())
        .arg(tk::radiusLg())
        .arg(tk::radiusSm())
        .arg(tk::hoverBg(), tk::fg()));
    auto *column = new QVBoxLayout(this);
    column->setContentsMargins(8, 8, 8, 8);
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(utils::tr(QStringLiteral("screenshot.stamp.search")));
    column->addWidget(m_search);
    auto *host = new QWidget(this);
    host->setObjectName(QStringLiteral("stampGrid"));
    m_grid = new QGridLayout(host);
    m_grid->setContentsMargins(0, 0, 0, 0);
    m_grid->setSpacing(2);
    m_grid->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    column->addWidget(host);
    connect(m_search, &QLineEdit::textChanged, this, &StampPickerPopup::fill);
    fill(QString());
    adjustSize();
    setFixedSize(sizeHint()); // não encolhe enquanto filtra
    m_search->setFocus();
}

void StampPickerPopup::fill(const QString &filter)
{
    while (QLayoutItem *item = m_grid->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    const engine::StampPainter paint = makeStampPainter();
    int index = 0;
    for (const QString &name : stampNames()) {
        if (!name.contains(filter.trimmed(), Qt::CaseInsensitive)) continue;
        auto *button = new QToolButton(this);
        QPixmap pixmap(40, 40);
        pixmap.fill(Qt::transparent);
        {
            QPainter painter(&pixmap);
            paint(painter, name, QColor(tk::fg()), QRectF(0, 0, 40, 40));
        }
        button->setIcon(QIcon(pixmap));
        button->setIconSize(QSize(20, 20));
        button->setToolTip(name);
        button->setObjectName(QStringLiteral("stamp_") + name);
        connect(button, &QToolButton::clicked, this, [this, name]() {
            emit picked(name);
            close();
        });
        m_grid->addWidget(button, index / 8, index % 8);
        ++index;
    }
}

} // namespace kai::ui
