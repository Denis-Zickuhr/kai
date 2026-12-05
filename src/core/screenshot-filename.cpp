#include "core/screenshot-filename.h"

#include <QLocale>
#include <QRegularExpression>
#include <QStringList>

namespace kai::core {

namespace {

const QString kDefaultPattern = QStringLiteral("screenshot-%Y-%m-%d_%H-%M-%S");

QString expandDate(const QString &pattern, const QDateTime &when)
{
    const QLocale c = QLocale::c();
    const QDate date = when.date();
    const QTime time = when.time();
    const auto two = [](int n) { return QStringLiteral("%1").arg(n, 2, 10, QLatin1Char('0')); };
    QString out;
    for (int i = 0; i < pattern.size(); ++i) {
        const QChar ch = pattern.at(i);
        if (ch != QLatin1Char('%') || i + 1 >= pattern.size()) {
            out += ch;
            continue;
        }
        const QChar token = pattern.at(++i);
        switch (token.unicode()) {
        case 'Y': out += QString::number(date.year()); break;
        case 'y': out += two(date.year() % 100); break;
        case 'm': out += two(date.month()); break;
        case 'd': out += two(date.day()); break;
        case 'H': out += two(time.hour()); break;
        case 'M': out += two(time.minute()); break;
        case 'S': out += two(time.second()); break;
        case 'j': out += QStringLiteral("%1").arg(date.dayOfYear(), 3, 10, QLatin1Char('0')); break;
        case 'a': out += c.dayName(date.dayOfWeek(), QLocale::ShortFormat); break;
        case 'b': out += c.monthName(date.month(), QLocale::ShortFormat); break;
        case 'p': out += time.hour() < 12 ? QStringLiteral("AM") : QStringLiteral("PM"); break;
        case '%': out += QLatin1Char('%'); break;
        default: out += QLatin1Char('%'); out += token; break;
        }
    }
    return out;
}

QString safeSegment(QString segment)
{
    static const QString forbidden = QStringLiteral("<>:\"\\|?*");
    for (QChar &c : segment) {
        if (c.unicode() < 32 || forbidden.contains(c)) c = QLatin1Char('_');
    }
    segment = segment.trimmed();
    while (segment.endsWith(QLatin1Char('.'))) segment.chop(1);
    static const QRegularExpression reserved(QStringLiteral("^(CON|PRN|AUX|NUL|COM[0-9]|LPT[0-9])(\\..*)?$"),
                                             QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(segment).hasMatch()) segment.prepend(QLatin1Char('_'));
    return segment.left(120);
}

} // namespace

QString expandScreenshotFilename(const QString &pattern, const QDateTime &when, const ScreenshotFilenameContext &context)
{
    const auto expand = [&](const QString &source) {
        QString text = expandDate(source, when);
        QString screen = context.screen;
        screen.replace(QLatin1Char('/'), QLatin1Char('_'));
        screen.replace(QLatin1Char('\\'), QLatin1Char('_'));
        text.replace(QStringLiteral("{mode}"), context.mode);
        text.replace(QStringLiteral("{screen}"), screen);
        text.replace(QStringLiteral("{w}"), QString::number(context.width));
        text.replace(QStringLiteral("{h}"), QString::number(context.height));
        QStringList parts;
        const QStringList raw = text.split(QLatin1Char('/'), Qt::SkipEmptyParts);
        for (const QString &part : raw) {
            if (part.trimmed() == QLatin1String("..") || part.trimmed() == QLatin1String(".")) continue;
            const QString safe = safeSegment(part);
            if (!safe.isEmpty()) parts << safe;
        }
        return parts.join(QLatin1Char('/'));
    };
    const QString result = expand(pattern);
    return result.isEmpty() ? expand(kDefaultPattern) : result;
}

QString uniqueScreenshotPath(const QString &basePath, const QString &extension,
                             const std::function<bool(const QString &)> &exists)
{
    const QString suffix = QLatin1Char('.') + extension;
    QString candidate = basePath + suffix;
    for (int n = 2; exists(candidate) && n < 10000; ++n) {
        candidate = QStringLiteral("%1_%2%3").arg(basePath).arg(n).arg(suffix);
    }
    return candidate;
}

} // namespace kai::core
