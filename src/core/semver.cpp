#include "core/semver.h"

#include <QRegularExpression>

#include <algorithm>

namespace kai::core {

namespace {

// Identificadores de pré-release: numéricos < alfanuméricos; numéricos comparam como número.
int comparePre(const QStringList &a, const QStringList &b)
{
    if (a.isEmpty() != b.isEmpty()) {
        return a.isEmpty() ? 1 : -1; // estável > pré-release
    }
    const int n = std::min(a.size(), b.size());
    for (int i = 0; i < n; ++i) {
        bool aNum = false;
        bool bNum = false;
        const qlonglong an = a[i].toLongLong(&aNum);
        const qlonglong bn = b[i].toLongLong(&bNum);
        if (aNum && bNum) {
            if (an != bn) return an < bn ? -1 : 1;
        } else if (aNum != bNum) {
            return aNum ? -1 : 1;
        } else if (a[i] != b[i]) {
            return a[i] < b[i] ? -1 : 1;
        }
    }
    if (a.size() == b.size()) return 0;
    return a.size() < b.size() ? -1 : 1;
}

} // namespace

std::optional<SemVer> SemVer::parse(const QString &text)
{
    static const QRegularExpression re(
        QStringLiteral(R"(^v?(\d+)\.(\d+)\.(\d+)(?:-([0-9A-Za-z.-]+))?(?:\+[0-9A-Za-z.-]+)?$)"));
    const QRegularExpressionMatch m = re.match(text.trimmed());
    if (!m.hasMatch()) {
        return std::nullopt;
    }
    SemVer v;
    v.major = m.captured(1).toInt();
    v.minor = m.captured(2).toInt();
    v.patch = m.captured(3).toInt();
    if (!m.captured(4).isEmpty()) {
        v.pre = m.captured(4).split(QLatin1Char('.'), Qt::SkipEmptyParts);
    }
    return v;
}

int compareVersions(const QString &a, const QString &b)
{
    const auto va = SemVer::parse(a);
    const auto vb = SemVer::parse(b);
    if (!va || !vb) {
        return va ? 1 : (vb ? -1 : 0);
    }
    if (va->major != vb->major) return va->major < vb->major ? -1 : 1;
    if (va->minor != vb->minor) return va->minor < vb->minor ? -1 : 1;
    if (va->patch != vb->patch) return va->patch < vb->patch ? -1 : 1;
    return comparePre(va->pre, vb->pre);
}

} // namespace kai::core
