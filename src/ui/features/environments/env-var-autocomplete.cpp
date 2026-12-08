#include "ui/features/environments/env-var-autocomplete.h"
#include "ui/shared/fuzzy-search.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointer>
#include <QRegularExpression>
#include <QTextCursor>
#include <QVBoxLayout>

namespace kai::ui {

namespace {

enum class TriggerKind { Var, Conditional, Manual };

// Snippet de bloco condicional oferecido no trigger "{%" (o "{%" digitado não entra em `prefix`);
// commitSelection põe o cursor logo após `prefix`, pronto para digitar a condição.
struct ConditionalSnippet {
    QString label;  // mostrado no popup
    QString prefix; // ex: "if " — vem logo depois do "{%" já digitado
    QString suffix; // ex: " %}\n{% endif %}"
};

QVector<ConditionalSnippet> conditionalSnippets()
{
    return {
        {utils::tr(QStringLiteral("template.autocomplete.if")),
         QStringLiteral(" if "), QStringLiteral(" %}\n{% endif %}")},
        {utils::tr(QStringLiteral("template.autocomplete.if_else")),
         QStringLiteral(" if "), QStringLiteral(" %}\n\n{% else %}\n\n{% endif %}")},
    };
}

// Item do Ctrl+Espaço: `text` entra no lugar da palavra digitada; o trecho [selectFrom, selectFrom+selectLen) fica
// selecionado para ser sobrescrito.
struct ManualSnippet {
    QString label;
    QString text;
    int selectFrom = -1;
    int selectLen = 0;
};

QVector<ManualSnippet> manualSnippets(const QStringList &vars, bool markers, bool conditionals)
{
    QVector<ManualSnippet> all;
    if (markers) {
        const QString name = utils::tr(QStringLiteral("autocomplete.marker.label"));
        const auto add = [&all, &name](const QString &key, const QString &verb, const QString &value) {
            const QString head = QStringLiteral("[KAI:%1 ").arg(verb);
            all.append({utils::tr(key), head + name + QLatin1Char('|') + value + QLatin1Char(']'),
                        int(head.size()), int(name.size())});
        };
        add(QStringLiteral("autocomplete.marker.run"), QStringLiteral("run"), QStringLiteral("echo ok"));
        add(QStringLiteral("autocomplete.marker.link"), QStringLiteral("link"), QStringLiteral("https://"));
        add(QStringLiteral("autocomplete.marker.copy"), QStringLiteral("copy"), QStringLiteral("text"));
        add(QStringLiteral("autocomplete.marker.send"), QStringLiteral("send"), QStringLiteral("y"));
        add(QStringLiteral("autocomplete.marker.send_input"), QStringLiteral("send"),
            QStringLiteral("{?%1}").arg(name));
        add(QStringLiteral("autocomplete.marker.send_options"), QStringLiteral("send"),
            QStringLiteral("{?%1=a,b,c}").arg(name));
    }
    for (const QString &var : vars) {
        all.append({QStringLiteral("{{%1}}").arg(var), QStringLiteral("{{%1}}").arg(var)});
    }
    if (conditionals) {
        for (const ConditionalSnippet &s : conditionalSnippets()) {
            const QString head = QStringLiteral("{%") + s.prefix;
            all.append({s.label, head + s.suffix, int(head.size()), 0});
        }
    }
    return all;
}

// Acha o trigger ativo antes do cursor: "{{" (variável) ou, com `supportConditionals`, "{%"; vale o mais
// recente que não foi fechado nem interrompido por espaço/quebra de linha. false = popup fechado.
bool findActiveTrigger(const QString &text, int cursorPos, bool supportConditionals,
                       int *triggerStart, QString *query, TriggerKind *kind)
{
    const int varOpenIdx = text.lastIndexOf(QStringLiteral("{{"), cursorPos - 1);
    const int condOpenIdx = supportConditionals
        ? text.lastIndexOf(QStringLiteral("{%"), cursorPos - 1) : -1;

    const bool useConditional = condOpenIdx > varOpenIdx;
    const int openIdx = useConditional ? condOpenIdx : varOpenIdx;
    if (openIdx < 0) {
        return false;
    }
    const QString closeToken = useConditional ? QStringLiteral("%}") : QStringLiteral("}}");
    const int afterOpen = openIdx + 2;
    if (afterOpen > cursorPos) {
        return false;
    }
    const QString between = text.mid(afterOpen, cursorPos - afterOpen);
    if (between.contains(closeToken)) {
        return false; // já fechado antes do cursor: trigger não está mais ativo
    }
    if (between.contains(QLatin1Char(' ')) || between.contains(QLatin1Char('\n'))
        || between.contains(QLatin1Char('\t'))) {
        return false; // usuário "saiu" do nome da variável/palavra-chave
    }
    *triggerStart = afterOpen;
    *query = between;
    *kind = useConditional ? TriggerKind::Conditional : TriggerKind::Var;
    return true;
}

// Popup leve sem foco (Qt::ToolTip + WA_ShowWithoutActivating): o campo nunca perde o foco; Up/Down/
// Enter/Escape são tratados pelo eventFilter do campo (EnvVarAutocompleteController).
class VarAutocompletePopup : public QWidget {
    Q_OBJECT

public:
    explicit VarAutocompletePopup(QWidget *parent)
        : QWidget(parent, Qt::ToolTip)
    {
        setAttribute(Qt::WA_ShowWithoutActivating);
        setFocusPolicy(Qt::NoFocus);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        m_list = new QListWidget(this);
        m_list->setFocusPolicy(Qt::NoFocus);
        m_list->setUniformItemSizes(true);
        m_list->setFrameShape(QFrame::NoFrame);
        layout->addWidget(m_list);

        using namespace kai::utils;
        setStyleSheet(QStringLiteral(
            "QListWidget {"
            " background-color: %1; color: %2; border: 1px solid %3;"
            " border-radius: %4px; outline: none; padding: 1px; font-size: %7pt; }"
            "QListWidget::item { padding: 0px 6px; border-radius: %5px; }"
            "QListWidget::item:selected { background-color: %6; color: %2; }")
            .arg(tokens::surface2(), tokens::fg(), tokens::borderColor())
            .arg(tokens::radiusSm() + 1).arg(tokens::radiusSm())
            .arg(tokens::selBg())
            .arg(tokens::fontSizeSmallPt()));

        connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
            emit itemChosen(item->text());
        });
    }

    void setItems(const QStringList &items)
    {
        m_list->clear();
        m_list->addItems(items);
        if (!items.isEmpty()) {
            m_list->setCurrentRow(0);
        }
        const int rowH = m_list->sizeHintForRow(0) > 0 ? m_list->sizeHintForRow(0) : 20;
        const int visibleRows = qMin(items.size(), 6);
        m_list->setFixedHeight(visibleRows * rowH + 4);
        setFixedWidth(qMax(140, m_list->sizeHintForColumn(0) + 20));
        adjustSize();
    }

    void moveSelection(int delta)
    {
        const int count = m_list->count();
        if (count == 0) {
            return;
        }
        int row = m_list->currentRow();
        row = (row + delta + count) % count;
        m_list->setCurrentRow(row);
    }

    QString currentText() const
    {
        QListWidgetItem *item = m_list->currentItem();
        return item ? item->text() : QString();
    }

signals:
    void itemChosen(const QString &text);

private:
    QListWidget *m_list = nullptr;
};

// Adapta QPlainTextEdit e QLineEdit atrás de poucos callbacks, evitando duplicar a lógica.
struct FieldAdapter {
    std::function<QString()> text;
    std::function<int()> cursorPos;
    // Substitui text[start:end) por `insertText`; cursorOffset < 0 = fim do texto inserido ({{var}}),
    // senão posição explícita (snippet condicional).
    std::function<void(int start, int end, const QString &insertText, int cursorOffset)> replaceRange;
    std::function<void(int start, int length)> select;
    // Ponto global (canto inferior-esquerdo do cursor) para ancorar o popup.
    std::function<QPoint()> cursorGlobalPoint;
};

class EnvVarAutocompleteController : public QObject {
    Q_OBJECT

public:
    EnvVarAutocompleteController(QWidget *field, FieldAdapter adapter,
                                  std::function<QStringList()> provider,
                                  bool supportConditionals, bool actionMarkers = false)
        : QObject(field)
        , m_field(field)
        , m_adapter(std::move(adapter))
        , m_provider(std::move(provider))
        , m_supportConditionals(supportConditionals)
        , m_actionMarkers(actionMarkers)
    {
        m_popup = new VarAutocompletePopup(field->window());
        connect(m_popup, &VarAutocompletePopup::itemChosen, this,
                &EnvVarAutocompleteController::commitSelection);
        field->installEventFilter(this);
    }

public slots:
    void onTextChanged()
    {
        refresh();
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched == m_field && event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->key() == Qt::Key_Space && ke->modifiers() == Qt::ControlModifier) {
                openManual();
                return true;
            }
        }
        if (watched == m_field && event->type() == QEvent::FocusOut) {
            m_popup->hide();
        }
        if (watched == m_field && m_popup->isVisible() && event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            switch (ke->key()) {
            case Qt::Key_Down:
                m_popup->moveSelection(1);
                return true;
            case Qt::Key_Up:
                m_popup->moveSelection(-1);
                return true;
            case Qt::Key_Return:
            case Qt::Key_Enter:
            case Qt::Key_Tab:
                commitSelection(m_popup->currentText());
                return true;
            case Qt::Key_Escape:
                m_manual = false;
                m_popup->hide();
                return true;
            default:
                break;
            }
        }
        return QObject::eventFilter(watched, event);
    }

private:
    void openManual()
    {
        // Dentro de um "{{" ou "{%" o Ctrl+Espaço só reabre a lista daquele trigger.
        int start = 0;
        QString query;
        TriggerKind kind = TriggerKind::Var;
        if (findActiveTrigger(m_adapter.text(), m_adapter.cursorPos(), m_supportConditionals, &start, &query, &kind)) {
            m_manual = false;
            refresh();
            return;
        }
        const QString text = m_adapter.text();
        start = m_adapter.cursorPos();
        while (start > 0 && (text.at(start - 1).isLetterOrNumber()
                             || QStringLiteral("_[{:%").contains(text.at(start - 1)))) {
            --start;
        }
        m_manual = true;
        m_triggerStart = start;
        refresh();
    }

    void refreshManual()
    {
        const int cursor = m_adapter.cursorPos();
        if (cursor < m_triggerStart) {
            m_manual = false;
            m_popup->hide();
            return;
        }
        const QString query = m_adapter.text().mid(m_triggerStart, cursor - m_triggerStart);
        // "[KAI:se" filtra por "se": o prefixo do marcador não ajuda a escolher.
        QString needle = query;
        needle.remove(QRegularExpression(QStringLiteral("^[\\[{%]*(?:KAI:?)?"), QRegularExpression::CaseInsensitiveOption));
        m_manualItems = manualSnippets(m_provider ? m_provider() : QStringList(), m_actionMarkers, m_supportConditionals);
        QStringList haystack;
        for (const ManualSnippet &s : std::as_const(m_manualItems)) {
            haystack << s.label + QStringLiteral("  ") + s.text.section(QLatin1Char('|'), 0, 0);
        }
        QStringList labels;
        for (const FuzzyMatchResult &r : FuzzyMatcher::search(needle, haystack)) {
            labels << r.text.section(QStringLiteral("  "), 0, 0);
        }
        if (labels.isEmpty() || query.contains(QLatin1Char('\n')) || query.contains(QLatin1Char(' '))) {
            m_manual = false;
            m_popup->hide();
            return;
        }
        m_triggerKind = TriggerKind::Manual;
        showPopup(labels);
    }

    void showPopup(const QStringList &items)
    {
        m_popup->setItems(items);
        m_popup->move(m_adapter.cursorGlobalPoint());
        m_popup->show();
    }

    void refresh()
    {
        if (m_manual) {
            refreshManual();
            return;
        }
        int triggerStart = 0;
        QString query;
        TriggerKind kind = TriggerKind::Var;
        if (!findActiveTrigger(m_adapter.text(), m_adapter.cursorPos(), m_supportConditionals,
                &triggerStart, &query, &kind)) {
            m_popup->hide();
            return;
        }
        m_triggerStart = triggerStart;
        m_triggerKind = kind;

        QStringList filtered;
        if (kind == TriggerKind::Conditional) {
            QStringList labels;
            for (const ConditionalSnippet &s : conditionalSnippets()) {
                labels << s.label;
            }
            // Query vazio (acabou de digitar "{%") já devolve tudo.
            for (const FuzzyMatchResult &r : FuzzyMatcher::search(query, labels)) {
                filtered << r.text;
            }
        } else {
            const QStringList vars = m_provider ? m_provider() : QStringList();
            for (const FuzzyMatchResult &r : FuzzyMatcher::search(query, vars)) {
                filtered << r.text;
            }
        }
        if (filtered.isEmpty()) {
            m_popup->hide();
            return;
        }
        showPopup(filtered);
    }

    void commitSelection(const QString &chosenLabel)
    {
        if (chosenLabel.isEmpty()) {
            m_popup->hide();
            return;
        }
        // blockSignals: a edição programática não pode disparar onTextChanged->refresh() com cursor/texto inconsistentes.
        m_field->blockSignals(true);
        if (m_triggerKind == TriggerKind::Manual) {
            for (const ManualSnippet &s : std::as_const(m_manualItems)) {
                if (s.label == chosenLabel) {
                    m_adapter.replaceRange(m_triggerStart, m_adapter.cursorPos(), s.text, -1);
                    if (s.selectFrom >= 0) {
                        m_adapter.select(m_triggerStart + s.selectFrom, s.selectLen);
                    }
                    break;
                }
            }
        } else if (m_triggerKind == TriggerKind::Conditional) {
            for (const ConditionalSnippet &s : conditionalSnippets()) {
                if (s.label == chosenLabel) {
                    const QString full = s.prefix + s.suffix;
                    m_adapter.replaceRange(m_triggerStart, m_adapter.cursorPos(), full, s.prefix.size());
                    break;
                }
            }
        } else {
            m_adapter.replaceRange(m_triggerStart, m_adapter.cursorPos(),
                chosenLabel + QStringLiteral("}}"), -1);
        }
        m_field->blockSignals(false);
        m_manual = false;
        m_popup->hide();
    }

    QPointer<QWidget> m_field;
    FieldAdapter m_adapter;
    std::function<QStringList()> m_provider;
    bool m_supportConditionals = false;
    VarAutocompletePopup *m_popup = nullptr;
    int m_triggerStart = 0;
    TriggerKind m_triggerKind = TriggerKind::Var;
    bool m_actionMarkers = false;
    bool m_manual = false;
    QVector<ManualSnippet> m_manualItems;
};

} // namespace

void attachEnvVarAutocomplete(QPlainTextEdit *field, std::function<QStringList()> availableVarsProvider,
                               bool supportConditionals, bool actionMarkers)
{
    if (!field) {
        return;
    }
    FieldAdapter adapter;
    adapter.text = [field]() { return field->toPlainText(); };
    adapter.cursorPos = [field]() { return field->textCursor().position(); };
    adapter.replaceRange = [field](int start, int end, const QString &insertText, int cursorOffset) {
        QTextCursor tc = field->textCursor();
        tc.setPosition(start);
        tc.setPosition(end, QTextCursor::KeepAnchor);
        tc.insertText(insertText);
        if (cursorOffset >= 0) {
            tc.setPosition(start + cursorOffset);
        }
        field->setTextCursor(tc);
    };
    adapter.select = [field](int start, int length) {
        QTextCursor tc = field->textCursor();
        tc.setPosition(start);
        tc.setPosition(start + length, QTextCursor::KeepAnchor);
        field->setTextCursor(tc);
    };
    adapter.cursorGlobalPoint = [field]() {
        const QRect r = field->cursorRect();
        return field->viewport()->mapToGlobal(r.bottomLeft());
    };

    auto *controller = new EnvVarAutocompleteController(field, adapter, std::move(availableVarsProvider),
                                                          supportConditionals, actionMarkers);
    QObject::connect(field, &QPlainTextEdit::textChanged, controller,
                      &EnvVarAutocompleteController::onTextChanged);
}

void attachEnvVarAutocomplete(QLineEdit *field, std::function<QStringList()> availableVarsProvider,
                               bool supportConditionals)
{
    if (!field) {
        return;
    }
    FieldAdapter adapter;
    adapter.text = [field]() { return field->text(); };
    adapter.cursorPos = [field]() { return field->cursorPosition(); };
    adapter.replaceRange = [field](int start, int end, const QString &insertText, int cursorOffset) {
        QString t = field->text();
        t.remove(start, end - start);
        t.insert(start, insertText);
        field->setText(t);
        field->setCursorPosition(start + (cursorOffset >= 0 ? cursorOffset : insertText.size()));
    };
    adapter.select = [field](int start, int length) {
        field->setCursorPosition(start);
        if (length > 0) {
            field->setSelection(start, length);
        }
    };
    adapter.cursorGlobalPoint = [field]() {
        // QLineEdit::cursorRect() é protected: aproxima pela largura do texto até o cursor (ignora scroll
        // horizontal; basta para URL/Default).
        const QFontMetrics fm(field->font());
        const int textX = fm.horizontalAdvance(field->text().left(field->cursorPosition()));
        const QPoint local(textX + 4, field->height());
        return field->mapToGlobal(local);
    };

    auto *controller = new EnvVarAutocompleteController(field, adapter, std::move(availableVarsProvider),
                                                          supportConditionals);
    QObject::connect(field, &QLineEdit::textChanged, controller,
                      [controller](const QString &) { controller->onTextChanged(); });
}

} // namespace kai::ui

#include "env-var-autocomplete.moc"
