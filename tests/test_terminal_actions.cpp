#include <QTest>

#include "core/terminal-actions.h"

using namespace kai::core;

class TestTerminalActions : public QObject {
    Q_OBJECT

private slots:
    void parsesTheThreeVerbs()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        const QString shown = scanner.feed(
            QStringLiteral("a\n[KAI:run Aprovar|echo aprovado]\n[KAI:link Pasta|file:///tmp/x]\n[KAI:copy Token|abc]\nb\n"), found);
        QCOMPARE(shown, QStringLiteral("a\nb\n"));
        QCOMPARE(found.size(), 3);
        QCOMPARE(found.at(0).kind, TerminalAction::Kind::Run);
        QCOMPARE(found.at(0).label, QStringLiteral("Aprovar"));
        QCOMPARE(found.at(0).payload, QStringLiteral("echo aprovado"));
        QCOMPARE(found.at(1).kind, TerminalAction::Kind::Link);
        QCOMPARE(found.at(2).kind, TerminalAction::Kind::Copy);
    }

    void sendVerbAndInputs()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        scanner.feed(QStringLiteral("[KAI:send Nome|{?Nome} {{ENV}} {?Idade} {?Nome}]\n"), found);
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.at(0).kind, TerminalAction::Kind::Send);
        const QStringList names = actionInputs(found.at(0).payload);
        QCOMPARE(names, QStringList({QStringLiteral("Nome"), QStringLiteral("Idade")}));
        QCOMPARE(fillActionInputs(found.at(0).payload, names, {QStringLiteral("{?Idade}"), QStringLiteral("7")}),
                 QStringLiteral("{?Idade} {{ENV}} 7 {?Idade}"));
    }

    void optionsAreCappedAtThree()
    {
        const QString payload = QStringLiteral("{?Env=dev, staging,prod,extra} {?Ticket}");
        const auto specs = actionInputSpecs(payload);
        QCOMPARE(specs.size(), 2);
        QCOMPARE(specs.at(0).name, QStringLiteral("Env"));
        QCOMPARE(specs.at(0).options, QStringList({QStringLiteral("dev"), QStringLiteral("staging"), QStringLiteral("prod")}));
        QVERIFY(specs.at(1).options.isEmpty());
        QCOMPARE(fillActionInputs(payload, actionInputs(payload), {QStringLiteral("prod"), QStringLiteral("7")}),
                 QStringLiteral("prod 7"));
    }

    void onceAndKeepModifiers()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        const QString shown = scanner.feed(QStringLiteral(
            "[KAI:send A|y]\n[KAI:send:keep B|y]\n[KAI:run C|ls]\n[KAI:run:once D|ls]\n[KAI:run:nope E|ls]\n"), found);
        QCOMPARE(shown, QStringLiteral("[KAI:run:nope E|ls]\n"));
        QCOMPARE(found.size(), 4);
        QVERIFY(found.at(0).ephemeral);
        QVERIFY(!found.at(1).ephemeral);
        QVERIFY(!found.at(2).ephemeral);
        QVERIFY(found.at(3).ephemeral);
    }

    void nestedBracketsStayInThePayload()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        scanner.feed(QStringLiteral("[KAI:run Check|[ -f a ] && echo ok]\n"), found);
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.at(0).payload, QStringLiteral("[ -f a ] && echo ok"));
    }

    void markerSplitAcrossChunks()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        QString shown = scanner.feed(QStringLiteral("x [KA"), found);
        shown += scanner.feed(QStringLiteral("I:run Go|echo "), found);
        shown += scanner.feed(QStringLiteral("hi] y\n"), found);
        QCOMPARE(shown, QStringLiteral("x  y\n"));
        QCOMPARE(found.size(), 1);
        QCOMPARE(found.at(0).payload, QStringLiteral("echo hi"));
    }

    void invalidMarkersStayAsText()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        const QString in = QStringLiteral("[KAI:nope X|y]\n[KAI:run |y]\n[KAI:run X]\n[KAI:run unclosed\nend\n");
        QCOMPARE(scanner.feed(in, found), in);
        QVERIFY(found.isEmpty());
    }

    void plainTextAndPartialPrefixAreFlushed()
    {
        TerminalActionScanner scanner;
        QVector<TerminalAction> found;
        QCOMPARE(scanner.feed(QStringLiteral("hello [K"), found), QStringLiteral("hello "));
        QCOMPARE(scanner.flush(), QStringLiteral("[K"));
        QVERIFY(found.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestTerminalActions)
#include "test_terminal_actions.moc"
