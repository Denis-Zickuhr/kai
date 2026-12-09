#include "core/terminal-actions.h"

#include <QRegularExpression>

namespace kai::core {
namespace {

constexpr int kMaxMarkerLength = 4096;
const QString kPrefix = QStringLiteral("[KAI:");

// Posição do `]` que fecha o `[` em `open`, contando colchetes aninhados (`[ -f x ]` dentro de um run); -1 se a
// linha acaba antes.
int matchingBracket(const QString &text, int open)
{
    int depth = 0;
    for (int i = open; i < text.size(); ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('\n')) {
            return -1;
        }
        if (c == QLatin1Char('[')) {
            ++depth;
        } else if (c == QLatin1Char(']') && --depth == 0) {
            return i;
        }
    }
    return -1;
}

const QRegularExpression &inputRe()
{
    static const QRegularExpression re(QStringLiteral(R"(\{\?([^{}\n]+)\})"));
    return re;
}

} // namespace

bool expandReplyKeys(QString &text, const QString &enter)
{
    // `{{down}}` é uma variável, não a tecla.
    static const QRegularExpression re(
        QStringLiteral(R"((?<!\{)\{(enter|up|down|left|right|space|tab|esc)(?::(\d{1,2}))?\}(?!\}))"));
    QString out;
    int from = 0;
    bool found = false;
    for (auto it = re.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const QString key = match.captured(1);
        const QString sequence = key == QLatin1String("enter") ? enter
            : key == QLatin1String("up") ? QStringLiteral("\x1b[A")
            : key == QLatin1String("down") ? QStringLiteral("\x1b[B")
            : key == QLatin1String("right") ? QStringLiteral("\x1b[C")
            : key == QLatin1String("left") ? QStringLiteral("\x1b[D")
            : key == QLatin1String("space") ? QStringLiteral(" ")
            : key == QLatin1String("tab") ? QStringLiteral("\t") : QStringLiteral("\x1b");
        const int times = match.captured(2).isEmpty() ? 1 : match.captured(2).toInt();
        out += text.mid(from, match.capturedStart() - from) + sequence.repeated(times);
        from = match.capturedEnd();
        found = true;
    }
    if (found) {
        text = out + text.mid(from);
    }
    return found;
}

QVector<ActionInput> actionInputSpecs(const QString &payload)
{
    QVector<ActionInput> specs;
    QStringList seen;
    for (auto it = inputRe().globalMatch(payload); it.hasNext();) {
        const QString body = it.next().captured(1);
        ActionInput input;
        input.name = body.section(QLatin1Char('='), 0, 0).trimmed();
        if (input.name.isEmpty() || seen.contains(input.name)) {
            continue;
        }
        const QStringList options = body.section(QLatin1Char('='), 1).split(QLatin1Char(','), Qt::SkipEmptyParts);
        for (const QString &option : options) {
            const int mark = option.indexOf(QLatin1String("::"));
            const QString value = (mark < 0 ? option : option.left(mark)).trimmed();
            const QString label = mark < 0 ? QString() : option.mid(mark + 2).trimmed();
            if (!value.isEmpty() && input.options.size() < kMaxActionOptions) {
                input.options << value;
                input.labels << (label.isEmpty() ? value : label);
            }
        }
        seen << input.name;
        specs << input;
    }
    return specs;
}

QStringList actionInputs(const QString &payload)
{
    QStringList names;
    for (const ActionInput &input : actionInputSpecs(payload)) {
        names << input.name;
    }
    return names;
}

QString fillActionInputs(const QString &payload, const QStringList &names, const QStringList &values)
{
    QString out;
    int from = 0;
    for (auto it = inputRe().globalMatch(payload); it.hasNext();) {
        const QRegularExpressionMatch match = it.next();
        const int index = names.indexOf(match.captured(1).section(QLatin1Char('='), 0, 0).trimmed());
        if (index < 0) {
            continue;
        }
        out += payload.mid(from, match.capturedStart() - from) + values.value(index);
        from = match.capturedEnd();
    }
    return out + payload.mid(from);
}

bool TerminalActionScanner::parseMarker(const QString &inner, TerminalAction &out)
{
    const QString body = inner.trimmed();
    const int space = body.indexOf(QLatin1Char(' '));
    if (space <= 0) {
        return false;
    }
    const QString head = body.left(space).toLower();
    const QString verb = head.section(QLatin1Char(':'), 0, 0);
    const QString modifier = head.section(QLatin1Char(':'), 1);
    if (head.contains(QLatin1Char(':')) && modifier != QLatin1String("once") && modifier != QLatin1String("keep")) {
        return false;
    }
    const int bar = body.indexOf(QLatin1Char('|'), space);
    if (bar < 0) {
        return false;
    }
    TerminalAction action;
    if (verb == QLatin1String("run")) {
        action.kind = TerminalAction::Kind::Run;
    } else if (verb == QLatin1String("link")) {
        action.kind = TerminalAction::Kind::Link;
    } else if (verb == QLatin1String("copy")) {
        action.kind = TerminalAction::Kind::Copy;
    } else if (verb == QLatin1String("send")) {
        action.kind = TerminalAction::Kind::Send;
    } else {
        return false;
    }
    action.ephemeral = modifier.isEmpty() ? action.kind == TerminalAction::Kind::Send
                                          : modifier == QLatin1String("once");
    action.label = body.mid(space + 1, bar - space - 1).trimmed();
    action.payload = body.mid(bar + 1).trimmed();
    if (action.label.isEmpty() || action.payload.isEmpty()) {
        return false;
    }
    out = action;
    return true;
}

QString TerminalActionScanner::feed(const QString &chunk, QVector<TerminalAction> &found)
{
    const QString text = m_pending + chunk;
    m_pending.clear();
    QString shown;
    int from = 0;
    while (from < text.size()) {
        const int start = text.indexOf(kPrefix, from);
        if (start < 0) {
            // Final do pedaço pode ser o começo de um prefixo ("[KA"): retém para a próxima.
            int keep = 0;
            for (int n = qMin(kPrefix.size() - 1, text.size() - from); n > 0; --n) {
                if (kPrefix.startsWith(text.mid(text.size() - n))) {
                    keep = n;
                    break;
                }
            }
            shown += text.mid(from, text.size() - from - keep);
            m_pending = text.right(keep);
            return shown;
        }
        shown += text.mid(from, start - from);
        const int end = matchingBracket(text, start);
        if (end < 0) {
            const int newline = text.indexOf(QLatin1Char('\n'), start);
            if (newline < 0 && text.size() - start < kMaxMarkerLength) {
                m_pending = text.mid(start); // marcador cortado: espera o resto da linha
                return shown;
            }
            // Passou da linha (ou do limite) sem fechar: é texto comum.
            const int stop = newline < 0 ? text.size() : newline;
            shown += text.mid(start, stop - start);
            from = stop;
            continue;
        }
        TerminalAction action;
        if (parseMarker(text.mid(start + kPrefix.size(), end - start - kPrefix.size()), action)) {
            found.append(action);
            // Linha que só tinha o marcador some inteira, sem deixar linha em branco.
            from = end + 1;
            const bool lineStart = shown.isEmpty() || shown.endsWith(QLatin1Char('\n'));
            if (lineStart && from < text.size() && text.at(from) == QLatin1Char('\n')) {
                ++from;
            } else if (lineStart && from + 1 < text.size() && text.at(from) == QLatin1Char('\r')
                       && text.at(from + 1) == QLatin1Char('\n')) {
                from += 2;
            }
        } else {
            shown += text.mid(start, end + 1 - start);
            from = end + 1;
        }
    }
    return shown;
}

QString TerminalActionScanner::flush()
{
    const QString rest = m_pending;
    m_pending.clear();
    return rest;
}

} // namespace kai::core
