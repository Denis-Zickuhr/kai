#include "ui/shared/editor-footer.h"

#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

#include "ui/shared/dialog-utils.h"
#include "ui/shared/help-dialog.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;

namespace {
constexpr int kHelpSide = 28;
}

EditorFooter::EditorFooter(QDialog *dialog, const QString &helpTopic)
    : QWidget(dialog)
    , m_dialog(dialog)
{
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(0);
    auto *line = new QFrame(this);
    line->setObjectName(QStringLiteral("editorFooterLine"));
    line->setFixedHeight(1);
    line->setStyleSheet(QStringLiteral("#editorFooterLine { background: %1; }").arg(tk::borderColor()));
    outer->addWidget(line);

    auto *row = new QHBoxLayout();
    m_row = row;
    row->setContentsMargins(12, 8, 12, 10);
    auto *help = new QPushButton(QStringLiteral("?"), this);
    help->setObjectName(QStringLiteral("editorHelp"));
    help->setToolTip(utils::tr(QStringLiteral("paged.help")));
    help->setAutoDefault(false);
    // O min-width do QSS vence o setFixedSize: o tamanho do círculo é dito aqui (sem os 2px da borda).
    help->setStyleSheet(QStringLiteral(
        "QPushButton#editorHelp { min-width: %3px; max-width: %3px; min-height: %3px; max-height: %3px; padding: 0px;"
        " border: 1px solid %1; border-radius: %2px; }")
        .arg(tk::borderColor()).arg(kHelpSide / 2).arg(kHelpSide - 2));
    connect(help, &QPushButton::clicked, this, [this, helpTopic]() {
        HelpDialog dialog(m_dialog);
        dialog.showTopic(helpTopic);
        dialog.exec();
    });
    row->addWidget(help);
    row->addStretch(1);
    m_buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    stripDialogButtonIcons(m_buttons);
    // A mesma ordem em qualquer desktop: OK · Cancelar · Aplicar (no macOS, Cancelar · Aplicar · OK).
#if defined(Q_OS_MACOS)
    m_buttons->setStyleSheet(QStringLiteral("QDialogButtonBox { button-layout: 1; }"));
#else
    m_buttons->setStyleSheet(QStringLiteral("QDialogButtonBox { button-layout: 0; }"));
#endif
    m_buttons->button(QDialogButtonBox::Ok)->setText(utils::tr(QStringLiteral("paged.ok")));
    m_buttons->button(QDialogButtonBox::Cancel)->setText(utils::tr(QStringLiteral("paged.cancel")));
    row->addWidget(m_buttons);
    outer->addLayout(row);
}

EditorFooter::~EditorFooter()
{
    qApp->removeEventFilter(this);
}

void EditorFooter::addSideButton(QWidget *button)
{
    button->setParent(this);
    m_row->insertWidget(1, button);
}

void EditorFooter::setApply(std::function<QByteArray()> state, std::function<bool()> apply)
{
    m_state = std::move(state);
    m_apply = std::move(apply);
    QPushButton *button = m_buttons->addButton(QDialogButtonBox::Apply);
    button->setText(utils::tr(QStringLiteral("paged.apply")));
    button->setAutoDefault(false);
    button->setIcon(QIcon());
    button->setEnabled(false);
    connect(button, &QPushButton::clicked, this, [this]() {
        if (m_apply()) {
            m_clean = m_state();
        }
        updateApply();
    });
    m_timer = new QTimer(this);
    m_timer->setSingleShot(true);
    m_timer->setInterval(0);
    connect(m_timer, &QTimer::timeout, this, &EditorFooter::updateApply);
    // Qualquer controle (inclusive os que não emitem sinal): reavalia depois da entrada do usuário.
    qApp->installEventFilter(this);
}

bool EditorFooter::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::Show:
        // O retrato "limpo" é o de quando o editor aparece, já todo montado.
        if (watched == m_dialog && !m_captured) {
            m_captured = true;
            m_timer->start();
        }
        break;
    case QEvent::MouseButtonRelease:
    case QEvent::KeyRelease:
    case QEvent::WindowActivate:
        if (auto *w = qobject_cast<QWidget *>(watched); w && (w == m_dialog || m_dialog->isAncestorOf(w))) {
            m_timer->start();
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void EditorFooter::updateApply()
{
    QPushButton *button = m_buttons->button(QDialogButtonBox::Apply);
    if (!button) {
        return;
    }
    if (m_clean.isNull()) {
        m_clean = m_state();
    }
    button->setEnabled(m_state() != m_clean);
}

} // namespace kai::ui
