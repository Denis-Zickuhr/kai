#include "core/store-html.h"

#include <QRegularExpression>
#include <QSet>

namespace kai::core {

namespace {

const QSet<QString> &allowedTags()
{
    static const QSet<QString> tags{
        QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("blockquote"), QStringLiteral("br"),
        QStringLiteral("caption"), QStringLiteral("center"), QStringLiteral("code"), QStringLiteral("dd"),
        QStringLiteral("del"), QStringLiteral("div"), QStringLiteral("dl"), QStringLiteral("dt"), QStringLiteral("em"),
        QStringLiteral("h1"), QStringLiteral("h2"), QStringLiteral("h3"), QStringLiteral("h4"), QStringLiteral("h5"),
        QStringLiteral("h6"), QStringLiteral("hr"), QStringLiteral("i"), QStringLiteral("img"), QStringLiteral("kbd"),
        QStringLiteral("li"), QStringLiteral("ol"), QStringLiteral("p"), QStringLiteral("pre"), QStringLiteral("s"),
        QStringLiteral("small"), QStringLiteral("span"), QStringLiteral("strong"), QStringLiteral("sub"),
        QStringLiteral("sup"), QStringLiteral("table"), QStringLiteral("tbody"), QStringLiteral("td"),
        QStringLiteral("th"), QStringLiteral("thead"), QStringLiteral("tr"), QStringLiteral("u"), QStringLiteral("ul")};
    return tags;
}

bool safeUrl(const QString &url, bool image)
{
    static const QRegularExpression scheme(QStringLiteral("^\\s*([A-Za-z][A-Za-z0-9+.-]*):"));
    const QRegularExpressionMatch m = scheme.match(url);
    if (!m.hasMatch()) return !url.contains(QLatin1Char('&')); // relativo; entidade poderia esconder um esquema
    const QString name = m.captured(1).toLower();
    return !image && (name == QLatin1String("http") || name == QLatin1String("https") || name == QLatin1String("mailto"));
}

QString rebuildTag(const QString &slash, const QString &name, const QString &attributes)
{
    if (!allowedTags().contains(name)) return QString();
    if (!slash.isEmpty()) return QStringLiteral("</%1>").arg(name);
    QString out = QLatin1Char('<') + name;
    static const QRegularExpression attribute(
        QStringLiteral(R"re(([A-Za-z-]+)\s*=\s*(?:"([^"]*)"|'([^']*)'|([^\s"'>/]+)))re"));
    for (auto it = attribute.globalMatch(attributes); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        const QString key = m.captured(1).toLower();
        const QString value = m.captured(2) + m.captured(3) + m.captured(4);
        const bool allowed = (key == QLatin1String("href") && name == QLatin1String("a") && safeUrl(value, false))
            || (key == QLatin1String("src") && name == QLatin1String("img") && safeUrl(value, true))
            || key == QLatin1String("alt") || key == QLatin1String("title") || key == QLatin1String("align")
            || key == QLatin1String("width") || key == QLatin1String("height") || key == QLatin1String("colspan")
            || key == QLatin1String("rowspan");
        if (allowed) {
            QString escaped = value;
            escaped.replace(QLatin1Char('"'), QStringLiteral("&quot;")).replace(QLatin1Char('<'), QStringLiteral("&lt;"));
            out += QStringLiteral(" %1=\"%2\"").arg(key, escaped);
        }
    }
    return out + QLatin1Char('>');
}

QString sanitizeSegment(QString text)
{
    static const QRegularExpression comments(QStringLiteral("<!--.*?(-->|$)"),
                                             QRegularExpression::DotMatchesEverythingOption);
    text.remove(comments);
    static const QRegularExpression blocks(
        QStringLiteral(R"(<(script|style|iframe|object|embed|svg|math|template|noscript)\b.*?(</\1\s*>|$))"),
        QRegularExpression::DotMatchesEverythingOption | QRegularExpression::CaseInsensitiveOption);
    text.remove(blocks);
    // Uma tag, ou um "<!"/"<?" (declaração); "<http://...>" (autolink do Markdown) e "a < b" não casam.
    static const QRegularExpression tag(
        QStringLiteral(R"re(<(/?)([A-Za-z][A-Za-z0-9-]*)((?:\s+(?:[^<>"']|"[^"]*"|'[^']*')*)?)/?>|<[!?][^>]*>)re"));
    QString out;
    qsizetype last = 0;
    for (auto it = tag.globalMatch(text); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out += text.mid(last, m.capturedStart() - last);
        out += rebuildTag(m.captured(1), m.captured(2).toLower(), m.captured(3));
        last = m.capturedEnd();
    }
    return out + text.mid(last);
}

} // namespace

QString sanitizeStoreHtml(const QString &source)
{
    static const QRegularExpression code(QStringLiteral(R"((^```.*?^```[ \t]*$|`[^`\n]+`))"),
                                         QRegularExpression::DotMatchesEverythingOption
                                             | QRegularExpression::MultilineOption);
    QString out;
    qsizetype last = 0;
    for (auto it = code.globalMatch(source); it.hasNext();) {
        const QRegularExpressionMatch m = it.next();
        out += sanitizeSegment(source.mid(last, m.capturedStart() - last));
        out += m.captured(0);
        last = m.capturedEnd();
    }
    return out + sanitizeSegment(source.mid(last));
}

} // namespace kai::core
