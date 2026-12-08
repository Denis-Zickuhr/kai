#include <QApplication>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

#include "ui/features/output/actions-overlay.h"

using namespace kai;

class TestActionsOverlay : public QObject {
    Q_OBJECT

private slots:
    void sitsAboveTheFooterAndSendsWhatWasTyped()
    {
        qRegisterMetaType<core::TerminalAction>("kai::core::TerminalAction");
        QWidget host;
        host.resize(600, 700);
        QWidget footer(&host);
        footer.setGeometry(0, 650, 600, 50);
        ui::ActionsOverlay overlay(&host);
        overlay.setFooter(&footer);
        host.show();
        overlay.showCommand(QStringLiteral("c"));
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Send, QStringLiteral("Nome"), QStringLiteral("{?Nome}")});
        QTest::qWait(20);
        QVERIFY(overlay.geometry().bottom() < footer.y());
        QVERIFY(overlay.geometry().bottom() > footer.y() - 40);
        QVERIFY(overlay.geometry().right() > host.width() - 40);

        auto *field = overlay.findChild<QLineEdit *>(QStringLiteral("actionsInput"));
        QVERIFY(field);
        QTest::keyClicks(field, QStringLiteral("Ana"));
        // Uma ação nova reconstrói a caixa sem apagar o digitado.
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Send, QStringLiteral("Sim"), QStringLiteral("y")});
        QTest::qWait(20);
        QSignalSpy spy(&overlay, &ui::ActionsOverlay::actionTriggered);
        const auto buttons = overlay.findChildren<QToolButton *>(QStringLiteral("actionsRowButton"));
        for (QToolButton *button : buttons) {
            if (button->isVisible() && button->text() == QLatin1String("Nome")) {
                button->click();
            }
        }
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(3).toStringList(), QStringList{QStringLiteral("Ana")});
    }

    void aSingleChoiceActsOnTheChip()
    {
        QWidget host;
        ui::ActionsOverlay overlay(&host);
        host.show();
        overlay.showCommand(QStringLiteral("c"));
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Send, QStringLiteral("Env"), QStringLiteral("{?Env=dev,prod}"), true});
        QSignalSpy spy(&overlay, &ui::ActionsOverlay::actionTriggered);
        const auto chips = overlay.findChildren<QToolButton *>(QStringLiteral("actionsChip"));
        QCOMPARE(chips.size(), 2);
        // Com o tema do app (botões com min-height) o chip continua inteiro dentro da linha.
        qApp->setStyleSheet(QStringLiteral("QToolButton { min-height: 44px; }"));
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Copy, QStringLiteral("Copy"), QStringLiteral("x")});
        QTest::qWait(30);
        for (QToolButton *chip : overlay.findChildren<QToolButton *>(QStringLiteral("actionsChip"))) {
            if (chip->isVisible()) {
                QVERIFY2(chip->parentWidget()->rect().contains(chip->geometry()), "chip cortado");
            }
        }
        qApp->setStyleSheet(QString());
        overlay.findChildren<QToolButton *>(QStringLiteral("actionsChip")).last()->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(3).toStringList(), QStringList{QStringLiteral("prod")});
        QCOMPARE(overlay.actionCount(QStringLiteral("c")), 1);
    }

    void answeringRemovesEphemeralActions()
    {
        using Kind = core::TerminalAction::Kind;
        QWidget host;
        ui::ActionsOverlay overlay(&host);
        host.show();
        overlay.showCommand(QStringLiteral("c"));
        const auto add = [&overlay](Kind kind, const char *label, bool ephemeral) {
            overlay.addAction(QStringLiteral("c"), {}, {}, {kind, QString::fromLatin1(label), QStringLiteral("x"), ephemeral});
        };
        add(Kind::Send, "Yes", true);
        add(Kind::Send, "No", true);
        add(Kind::Send, "Again", false);
        add(Kind::Copy, "Copy", false);

        // Clicar numa resposta leva junto a alternativa.
        for (QToolButton *button : overlay.findChildren<QToolButton *>(QStringLiteral("actionsRowButton"))) {
            if (button->text() == QLatin1String("Yes")) {
                button->click();
                break;
            }
        }
        QCOMPARE(overlay.actionCount(QStringLiteral("c")), 2);

        // Responder digitando também.
        add(Kind::Send, "Yes", true);
        overlay.consumeReplies(QStringLiteral("c"), {});
        QCOMPARE(overlay.actionCount(QStringLiteral("c")), 2);

        // Fim do processo: nem a :keep fica.
        overlay.closeReplies(QStringLiteral("c"), {});
        QCOMPARE(overlay.actionCount(QStringLiteral("c")), 1);
    }
};

QTEST_MAIN(TestActionsOverlay)
#include "test_actions_overlay.moc"
