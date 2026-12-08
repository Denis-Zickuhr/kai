#include "engine/output-responder-matcher.h"

#include "utils/logger.h"

namespace kai::engine {

namespace {
constexpr const char *kLogTag = "OutputResponder";
}

OutputResponderMatcher::OutputResponderMatcher(const QVector<core::OutputResponder> &responders,
                                               core::EnvironmentManager *envManager)
    : m_envManager(envManager)
{
    m_rules.reserve(responders.size());
    for (const core::OutputResponder &r : responders) {
        Rule rule;
        rule.spec = r;
        if (r.enabled && !r.name.trimmed().isEmpty() && !r.pattern.isEmpty()) {
            rule.regex = QRegularExpression(r.pattern);
            rule.valid = rule.regex.isValid();
            if (!rule.valid) {
                utils::Logger::warning(kLogTag,
                    QStringLiteral("Responsor com regex inválida ignorado: '%1' (%2).")
                        .arg(r.pattern, rule.regex.errorString()));
            }
        }
        m_rules.append(rule);
    }
}

QString OutputResponderMatcher::expandGroups(const QString &response,
                                             const QRegularExpressionMatch &match)
{
    QString out;
    out.reserve(response.size());
    for (int i = 0; i < response.size(); ++i) {
        const QChar c = response.at(i);
        // \1..\9 = grupo capturado; \\ = barra literal.
        if (c == QLatin1Char('\\') && i + 1 < response.size()) {
            const QChar next = response.at(i + 1);
            if (next.isDigit() && next != QLatin1Char('0')) {
                const int g = next.digitValue();
                out += match.captured(g); // vazio se o grupo não existe
                ++i;
                continue;
            }
            if (next == QLatin1Char('\\')) {
                out += QLatin1Char('\\');
                ++i;
                continue;
            }
        }
        out += c;
    }
    return out;
}

QVector<OutputResponderMatcher::Reply> OutputResponderMatcher::feed(const QString &chunk)
{
    QVector<Reply> replies;
    if (m_rules.isEmpty()) {
        return replies;
    }

    // A condição casa com o texto que se lê: sem cores e movimentos de cursor, que prompts de lista usam à vontade.
    static const QRegularExpression ansi(
        QStringLiteral("\x1b\\[[0-9;?]*[ -/]*[@-~]|\x1b\\][^\x07\x1b]*(?:\x07|\x1b\\\\)"));
    m_buffer += QString(chunk).remove(ansi);

    // Uma regra pode casar mais de uma vez (vários prompts no buffer): repete enquanto alguma casar numa posição nova.
    bool progressed = true;
    while (progressed) {
        progressed = false;
        int earliestEnd = -1;
        int bestRule = -1;
        QRegularExpressionMatch bestMatch;

        for (int i = 0; i < m_rules.size(); ++i) {
            Rule &rule = m_rules[i];
            if (!rule.valid) {
                continue;
            }
            // Como ação não há laço a conter (só um clique responde): o teto vale só se pedido.
            const int cap = rule.spec.limitTriggers ? qMin(rule.spec.maxTriggers, kSanityCap)
                : rule.spec.asAction ? -1 : kSanityCap;
            if (cap >= 0 && rule.fired >= cap) {
                continue;
            }
            const QRegularExpressionMatch m = rule.regex.match(m_buffer, m_scanFrom);
            if (!m.hasMatch()) {
                continue;
            }
            // O casamento que termina mais cedo vence, para responder os prompts na ordem de aparição.
            const int end = m.capturedEnd(0);
            if (earliestEnd < 0 || end < earliestEnd) {
                earliestEnd = end;
                bestRule = i;
                bestMatch = m;
            }
        }

        if (bestRule >= 0) {
            Rule &rule = m_rules[bestRule];
            Reply reply;
            reply.text = expandGroups(rule.spec.response, bestMatch);
            // {{VAR}} depois dos grupos, cuja sintaxe é diferente e não conflita.
            if (m_envManager) {
                reply.text = m_envManager->interpolate(reply.text);
            }
            reply.ruleIndex = bestRule;
            reply.asAction = rule.spec.asAction;
            reply.name = rule.spec.name;
            replies.append(reply);
            rule.fired += 1;
            // Avança o cursor; max() protege contra regex de largura zero (evita loop).
            m_scanFrom = qMax(earliestEnd, m_scanFrom + 1);
            progressed = true;
        }
    }

    // Só a cauda fica; o cursor acompanha.
    if (m_buffer.size() > kMaxBuffer) {
        const int drop = m_buffer.size() - kMaxBuffer;
        m_buffer.remove(0, drop);
        m_scanFrom = qMax(0, m_scanFrom - drop);
    }

    return replies;
}

} // namespace kai::engine
