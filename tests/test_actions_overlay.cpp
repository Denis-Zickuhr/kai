#include <QApplication>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTest>
#include <QToolButton>

#include "ui/features/output/actions-overlay.h"
#include "ui/features/output/hook-progress-overlay.h"
#include "utils/translation-manager.h"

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

    void collapsedButtonIsNotClippedByTheTheme()
    {
        qApp->setStyleSheet(QStringLiteral("QToolButton { min-height: 44px; min-width: 44px; padding: 7px 12px; }"));
        QWidget host;
        host.resize(600, 500);
        ui::ActionsOverlay overlay(&host);
        host.show();
        overlay.showCommand(QStringLiteral("c"));
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Copy, QStringLiteral("Copy"), QStringLiteral("x")});
        auto *button = overlay.findChild<QToolButton *>(QStringLiteral("actionsCollapsedButton"));
        for (QToolButton *any : overlay.findChildren<QToolButton *>()) {
            if (any->toolTip() == utils::tr(QStringLiteral("actions_overlay.collapse"))) {
                any->click();
            }
        }
        QTest::qWait(30);
        QVERIFY(button->isVisible());
        const bool inside = overlay.rect().contains(button->geometry());
        qApp->setStyleSheet(QString());
        QVERIFY2(inside, "botão recolhido cortado");
    }

    void overlaysOnTheSameStoreShowTheSameActions()
    {
        QWidget main;
        QWidget detached;
        ui::ActionsOverlay first(&main);
        first.showCommand(QStringLiteral("c"));
        first.addAction(QStringLiteral("c"), {}, {},
                        {core::TerminalAction::Kind::Send, QStringLiteral("Nome"), QStringLiteral("{?Nome}"), true});
        // A janela nasce depois: já mostra o que existe.
        ui::ActionsOverlay second(&detached, first.store());
        detached.show();
        second.showCommand(QStringLiteral("c"));
        auto *field = second.findChild<QLineEdit *>(QStringLiteral("actionsInput"));
        QVERIFY(field);
        main.show();
        QTest::keyClicks(first.findChild<QLineEdit *>(QStringLiteral("actionsInput")), QStringLiteral("Ana"));
        QCOMPARE(field->text(), QStringLiteral("Ana"));
        first.consumeReplies(QStringLiteral("c"), {});
        QVERIFY(second.isHidden());
    }

    void hookBoxesOnTheSameStoreShowTheSameRun()
    {
        QWidget main;
        QWidget detached;
        ui::HookProgressOverlay first(&main);
        first.showCommand(QStringLiteral("c"));
        first.setHookState(QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("Hook"),
                           engine::PipelineStage::PreHooks, engine::HookState::Running, false, true);
        ui::HookProgressOverlay second(&detached, first.store());
        detached.show();
        second.showCommand(QStringLiteral("c"));
        QVERIFY(!second.isHidden());
        QVERIFY(second.isExpanded());
        first.reset(QStringLiteral("c"));
        QVERIFY(second.isHidden());
    }

    void hookBoxStaysOpenAfterTheHooksFinish()
    {
        QWidget host;
        ui::HookProgressOverlay overlay(&host);
        overlay.showCommand(QStringLiteral("c"));
        overlay.setHookState(QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("Hook"),
                             engine::PipelineStage::PreHooks, engine::HookState::Running, false, true);
        overlay.setHookState(QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("Hook"),
                             engine::PipelineStage::PreHooks, engine::HookState::Done, false, true);
        overlay.finishRun(QStringLiteral("c"));
        QTest::qWait(3200); // o antigo recolhimento automático era de 3 s
        QVERIFY(overlay.isExpanded());
    }

    void cleanupHookLeadsToItsCommand()
    {
        QWidget host;
        ui::HookProgressOverlay overlay(&host);
        overlay.showCommand(QStringLiteral("c"));
        overlay.setHookState(QStringLiteral("c"), QStringLiteral("h"), QStringLiteral("Limpar"),
                             engine::PipelineStage::Cleanup, engine::HookState::Detached, false, false);
        QSignalSpy spy(&overlay, &ui::HookProgressOverlay::commandRequested);
        auto *open = overlay.findChild<QToolButton *>(QStringLiteral("hookOpenButton"));
        QVERIFY(open && open->isEnabled());
        open->click();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("h"));
    }

    void chipsShowTheLabelAndSendTheValue()
    {
        QWidget host;
        ui::ActionsOverlay overlay(&host);
        host.show();
        overlay.showCommand(QStringLiteral("c"));
        overlay.addAction(QStringLiteral("c"), {}, {},
                          {core::TerminalAction::Kind::Send, QStringLiteral("Env"),
                           QStringLiteral("{?Env=dev::Desenvolvimento,redis:7}"), true});
        QSignalSpy spy(&overlay, &ui::ActionsOverlay::actionTriggered);
        const auto chips = overlay.findChildren<QToolButton *>(QStringLiteral("actionsChip"));
        QCOMPARE(chips.size(), 2);
        QCOMPARE(chips.at(0)->text(), QStringLiteral("Desenvolvimento"));
        QCOMPARE(chips.at(1)->text(), QStringLiteral("redis:7"));
        chips.at(0)->click();
        QCOMPARE(spy.at(0).at(3).toStringList(), QStringList{QStringLiteral("dev")});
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
