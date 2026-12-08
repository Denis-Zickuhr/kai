#include "ui/features/command-editor/responder-dialog.h"

#include "engine/output-responder-matcher.h"
#include "ui/features/http/http-ui.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

namespace kai::ui {

namespace tk = utils::tokens;

ResponderDialog::ResponderDialog(const core::OutputResponder &r, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(utils::tr(QStringLiteral("responders.edit_row")));
    setSizeGripEnabled(true);
    setMinimumWidth(480);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(tk::space(4), tk::space(4), tk::space(4), tk::space(3));
    outer->setSpacing(tk::space(3));
    const auto field = [this, outer](const char *key, QWidget *widget) {
        outer->addWidget(layout_helpers::wrapWithLabel(this, utils::tr(QString::fromLatin1(key)), widget));
    };

    m_name = new QLineEdit(r.name, this);
    m_name->setPlaceholderText(utils::tr(QStringLiteral("responders.field.name.placeholder")));
    field("responders.field.name", m_name);

    // Os placeholders de condição e resposta são exemplos de sintaxe, não prosa: não traduzir (AGENTS.md §8).
    m_pattern = new QLineEdit(r.pattern, this);
    m_pattern->setObjectName(QStringLiteral("responderPattern"));
    m_pattern->setPlaceholderText(QStringLiteral("Continue\\? \\[y/N\\]"));
    field("responders.field.pattern", m_pattern);

    auto *responseRow = new QWidget(this);
    makeTransparentHost(responseRow, QStringLiteral("responderResponseRow"));
    auto *responseLayout = new QHBoxLayout(responseRow);
    responseLayout->setContentsMargins(0, 0, 0, 0);
    responseLayout->setSpacing(tk::space(2));
    m_response = new QLineEdit(r.response, responseRow);
    m_response->setObjectName(QStringLiteral("responderResponse"));
    m_response->setPlaceholderText(QStringLiteral("y"));
    responseLayout->addWidget(m_response, 1);
    auto *insertButton = new QToolButton(responseRow);
    insertButton->setObjectName(QStringLiteral("responderInsert"));
    insertButton->setText(utils::tr(QStringLiteral("responders.insert")));
    insertButton->setPopupMode(QToolButton::InstantPopup);
    insertButton->setToolButtonStyle(Qt::ToolButtonTextOnly);
    insertButton->setCursor(Qt::PointingHandCursor);
    insertButton->setMenu(buildInsertMenu());
    responseLayout->addWidget(insertButton);
    field("responders.field.response", responseRow);

    m_sample = new QPlainTextEdit(this);
    m_sample->setObjectName(QStringLiteral("responderSample"));
    m_sample->setPlaceholderText(utils::tr(QStringLiteral("responders.test.placeholder")));
    m_sample->setFixedHeight(tk::controlHeight() * 2);
    field("responders.test", m_sample);
    m_result = new QLabel(this);
    m_result->setObjectName(QStringLiteral("responderResult"));
    m_result->setTextFormat(Qt::PlainText);
    m_result->setWordWrap(true);
    outer->addWidget(m_result);

    const auto toggle = [this](const char *key, bool checked) {
        auto *check = new QCheckBox(utils::tr(QString::fromLatin1(key)), this);
        check->setProperty("kaiRole", QStringLiteral("switch"));
        check->setChecked(checked);
        return check;
    };
    m_enabled = toggle("responders.field.enabled", r.enabled);
    outer->addWidget(m_enabled);
    m_asAction = toggle("responders.field.as_action", r.asAction);
    m_asAction->setObjectName(QStringLiteral("responderAsAction"));
    m_asAction->setToolTip(utils::tr(QStringLiteral("responders.field.as_action.tip")));
    outer->addWidget(m_asAction);

    auto *limitRow = new QHBoxLayout();
    m_limit = toggle("responders.field.limit", r.limitTriggers);
    m_limit->setToolTip(utils::tr(QStringLiteral("responders.field.limit.tip")));
    m_max = new QSpinBox(this);
    m_max->setRange(1, engine::OutputResponderMatcher::kSanityCap);
    m_max->setValue(r.maxTriggers);
    m_max->setToolTip(utils::tr(QStringLiteral("responders.field.max.tip")));
    m_max->setVisible(r.limitTriggers);
    connect(m_limit, &QCheckBox::toggled, m_max, &QWidget::setVisible);
    limitRow->addWidget(m_limit);
    limitRow->addWidget(m_max);
    limitRow->addStretch(1);
    outer->addLayout(limitRow);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    stripDialogButtonIcons(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    outer->addWidget(buttons);

    for (QLineEdit *edit : {m_pattern, m_response}) {
        connect(edit, &QLineEdit::textChanged, this, &ResponderDialog::updateTest);
    }
    connect(m_sample, &QPlainTextEdit::textChanged, this, &ResponderDialog::updateTest);
    updateTest();
    centerOnParent(this);
}

QMenu *ResponderDialog::buildInsertMenu()
{
    auto *menu = new QMenu(this);
    // "sintaxe   o que faz": o menu é o guia da resposta.
    const auto add = [this](QMenu *into, const QString &syntax, const char *key, int selectFrom, int selectLen,
                            bool needsAction) {
        const QString label = syntax + QStringLiteral("    ") + utils::tr(QString::fromLatin1(key));
        into->addAction(label, this, [this, syntax, selectFrom, selectLen, needsAction]() {
            insert(syntax, selectFrom, selectLen);
            if (needsAction) {
                m_asAction->setChecked(true); // caixa e chips só existem como ação
            }
        });
    };
    add(menu, QStringLiteral("\\1"), "responders.insert.group", -1, 0, false);
    add(menu, QStringLiteral("{{VAR}}"), "responders.insert.variable", 2, 3, false);
    menu->addSeparator();
    const QString name = utils::tr(QStringLiteral("autocomplete.marker.label"));
    add(menu, QStringLiteral("{?%1}").arg(name), "responders.insert.text_box", 2, int(name.size()), true);
    add(menu, QStringLiteral("{?%1=a,b,c}").arg(name), "responders.insert.choices", int(name.size()) + 3, 5, true);
    menu->addSeparator();
    QMenu *keys = menu->addMenu(utils::tr(QStringLiteral("responders.insert.keys")));
    add(keys, QStringLiteral("{enter}"), "responders.key.enter", -1, 0, false);
    add(keys, QStringLiteral("{down}"), "responders.key.down", -1, 0, false);
    add(keys, QStringLiteral("{up}"), "responders.key.up", -1, 0, false);
    add(keys, QStringLiteral("{space}"), "responders.key.space", -1, 0, false);
    add(keys, QStringLiteral("{tab}"), "responders.key.tab", -1, 0, false);
    add(keys, QStringLiteral("{esc}"), "responders.key.esc", -1, 0, false);
    keys->addSeparator();
    add(keys, QStringLiteral("{down:2}{enter}"), "responders.key.pick_third", 6, 1, false);
    add(keys, QStringLiteral("{space}{down}{space}{enter}"), "responders.key.mark_two", -1, 0, false);
    return menu;
}

void ResponderDialog::insert(const QString &text, int selectFrom, int selectLen)
{
    m_response->insert(text);
    if (selectFrom >= 0) {
        m_response->setSelection(m_response->cursorPosition() - int(text.size()) + selectFrom, selectLen);
    }
    m_response->setFocus();
}

void ResponderDialog::updateTest()
{
    QString message;
    QString color = tk::mutedFg();
    const QString pattern = m_pattern->text();
    if (!pattern.isEmpty() && !QRegularExpression(pattern).isValid()) {
        message = utils::tr(QStringLiteral("responders.test.invalid"));
        color = tk::errorFg();
    } else if (!pattern.isEmpty() && !m_sample->toPlainText().isEmpty()) {
        core::OutputResponder probe;
        probe.name = QStringLiteral("test");
        probe.pattern = pattern;
        probe.response = m_response->text();
        const auto replies = engine::OutputResponderMatcher({probe}).feed(m_sample->toPlainText());
        if (replies.isEmpty()) {
            message = utils::tr(QStringLiteral("responders.test.no_match"));
            color = tk::warningFg();
        } else {
            message = utils::tr(QStringLiteral("responders.test.sends")).arg(replies.first().text);
            color = tk::successFg();
        }
    }
    m_result->setStyleSheet(QStringLiteral("QLabel { background: transparent; color: %1; }").arg(color));
    m_result->setText(message);
    m_result->setVisible(!message.isEmpty());
}

core::OutputResponder ResponderDialog::responder() const
{
    core::OutputResponder r;
    r.name = m_name->text().trimmed();
    r.enabled = m_enabled->isChecked();
    r.pattern = m_pattern->text();
    r.response = m_response->text();
    r.asAction = m_asAction->isChecked();
    r.limitTriggers = m_limit->isChecked();
    r.maxTriggers = m_max->value();
    return r;
}

} // namespace kai::ui
