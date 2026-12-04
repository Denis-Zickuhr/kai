#include <QtTest>

#include "core/semver.h"

using kai::core::compareVersions;
using kai::core::SemVer;

class TestSemver : public QObject {
    Q_OBJECT

private slots:
    void parsesCoreAndPrerelease()
    {
        const auto v = SemVer::parse(QStringLiteral("v1.2.3-beta.4+build.5"));
        QVERIFY(v.has_value());
        QCOMPARE(v->major, 1);
        QCOMPARE(v->minor, 2);
        QCOMPARE(v->patch, 3);
        QCOMPARE(v->pre, (QStringList{QStringLiteral("beta"), QStringLiteral("4")}));
        QVERIFY(!SemVer::parse(QStringLiteral("1.2")).has_value());
    }

    void ordersVersions()
    {
        QVERIFY(compareVersions(QStringLiteral("1.1.0-beta.10"), QStringLiteral("1.1.0-beta.9")) > 0);
        QVERIFY(compareVersions(QStringLiteral("1.1.0-beta.3"), QStringLiteral("1.1.0")) < 0);
        QVERIFY(compareVersions(QStringLiteral("1.2.0"), QStringLiteral("1.10.0")) < 0);
        QCOMPARE(compareVersions(QStringLiteral("1.0.0"), QStringLiteral("v1.0.0")), 0);
        QVERIFY(compareVersions(QStringLiteral("junk"), QStringLiteral("0.0.1")) < 0);
    }
};

QTEST_GUILESS_MAIN(TestSemver)
#include "test_semver.moc"
