#include <QTest>

#include <QApplication>
#include <QListWidget>
#include <QToolButton>
#include <QSignalSpy>
#include <QTabWidget>
#include <QTreeWidget>

#include "ui/features/command-editor/command-tree-widget.h"

using namespace kai::core;
using namespace kai::ui;

namespace {

Folder folder(const QString &id, const QString &name, const QString &icon = QStringLiteral("folder"))
{
    Folder f;
    f.id = id;
    f.name = name;
    f.icon = icon;
    return f;
}

Command command(const QString &id, const QString &folderId)
{
    Command c;
    c.id = id;
    c.name = id;
    c.type = CommandType::Command;
    c.command = QStringLiteral("echo ") + id;
    c.folderId = folderId;
    return c;
}

} // namespace

// Pastas raiz como cards: a grade, entrar, voltar, e o que a seleção vale em cada lado.
class TestFolderCards : public QObject {
    Q_OBJECT

private:
    static void fill(CommandTreeWidget &w)
    {
        w.setFolderCards(true);
        w.setData({folder(QStringLiteral("dev"), QStringLiteral("Dev")),
                   folder(QStringLiteral("infra"), QStringLiteral("Infraestrutura de producao"), QStringLiteral("cog"))},
                  {command(QStringLiteral("build"), QStringLiteral("dev")),
                   command(QStringLiteral("deploy"), QStringLiteral("infra"))});
        w.resize(420, 320);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
    }
    static QListWidget *cards(CommandTreeWidget &w) { return w.findChild<QListWidget *>(QStringLiteral("folderCards")); }
    static QWidget *bar(CommandTreeWidget &w) { return w.findChild<QWidget *>(QStringLiteral("folderPathBar")); }
    // A barra é refeita a cada navegação: o botão vivo é o visível.
    static QToolButton *button(CommandTreeWidget &w, const char *name)
    {
        for (QToolButton *b : w.findChildren<QToolButton *>(QLatin1String(name))) {
            if (b->isVisible()) {
                return b;
            }
        }
        return nullptr;
    }
    static void click(QListWidget *grid, int row)
    {
        QTest::mouseClick(grid->viewport(), Qt::LeftButton, {}, grid->visualItemRect(grid->item(row)).center());
    }
    static void open(QListWidget *grid, int row)
    {
        click(grid, row);
        QTest::mouseDClick(grid->viewport(), Qt::LeftButton, {}, grid->visualItemRect(grid->item(row)).center());
    }
    static void nested(CommandTreeWidget &w)
    {
        Folder sub = folder(QStringLiteral("api"), QStringLiteral("API"));
        sub.parentId = QStringLiteral("dev");
        w.setFolderCards(true);
        w.setData({folder(QStringLiteral("dev"), QStringLiteral("Dev")), sub},
                  {command(QStringLiteral("build"), QStringLiteral("dev")), command(QStringLiteral("serve"), QStringLiteral("api"))});
        w.resize(420, 420);
        w.show();
        QVERIFY(QTest::qWaitForWindowExposed(&w));
    }

private slots:

    void homeShowsOneCardPerRootAndSelectsNothing()
    {
        CommandTreeWidget w;
        fill(w);
        QVERIFY(w.isCardsHome());
        QCOMPARE(cards(w)->count(), 2);
        QVERIFY(cards(w)->isVisible());
        QVERIFY(!w.findChild<QTabWidget *>()->isVisible());
        QVERIFY(w.currentSelectionId().isEmpty());
    }

    void oneClickSelectsTwoEnter()
    {
        CommandTreeWidget w;
        fill(w);
        QListWidget *grid = cards(w);
        QSignalSpy selection(&w, &CommandTreeWidget::selectionChanged);
        click(grid, 1);
        QVERIFY(w.isCardsHome());
        QCOMPARE(w.currentSelectionId(), QStringLiteral("infra"));
        QVERIFY(w.currentSelectionIsFolder());
        QCOMPARE(selection.last().at(0).toString(), QStringLiteral("infra"));

        open(grid, 1);
        QVERIFY(!w.isCardsHome());
        QCOMPARE(w.currentSelectionId(), QStringLiteral("deploy"));
        QVERIFY(bar(w)->isVisible());
        QVERIFY(!w.findChild<QTabWidget *>()->isVisible());

        QTest::mouseClick(button(w, "folderPathBack"), Qt::LeftButton);
        QVERIFY(w.isCardsHome());
        QCOMPARE(w.currentSelectionId(), QStringLiteral("infra"));
        QCOMPARE(grid->currentRow(), 1);
    }

    void itemsAreCardsThatRunOnDoubleClick()
    {
        CommandTreeWidget w;
        fill(w);
        QListWidget *grid = cards(w);
        open(grid, 0);
        QSignalSpy run(&w, &CommandTreeWidget::commandActivated);
        QCOMPARE(grid->item(0)->text(), QStringLiteral("build"));
        click(grid, 0);
        QCOMPARE(run.count(), 0);
        open(grid, 0);
        QCOMPARE(run.count(), 1);
    }

    void keyboardEntersAndBackspaceReturns()
    {
        CommandTreeWidget w;
        fill(w);
        w.activateWindow();
        w.focusFirstVisibleItem();
        QTest::keyClick(cards(w), Qt::Key_Return);
        QCOMPARE(w.currentSelectionId(), QStringLiteral("build"));
        QTest::keyClick(cards(w), Qt::Key_Backspace);
        QVERIFY(w.isCardsHome());
    }

    void goingToAnItemOpensItsCardAndReloadKeepsIt()
    {
        CommandTreeWidget w;
        fill(w);
        QVERIFY(w.selectCommand(QStringLiteral("deploy")));
        QVERIFY(!w.isCardsHome());
        w.setData({folder(QStringLiteral("dev"), QStringLiteral("Dev")),
                   folder(QStringLiteral("infra"), QStringLiteral("Infra"))},
                  {command(QStringLiteral("deploy"), QStringLiteral("infra"))});
        QCOMPARE(w.currentSelectionId(), QStringLiteral("deploy"));
        // A pasta aberta excluída: volta para a grade.
        w.setData({folder(QStringLiteral("dev"), QStringLiteral("Dev"))}, {});
        QVERIFY(w.isCardsHome());
        QCOMPARE(cards(w)->count(), 1);
    }

    void foldersAndItemsShareTheGrid()
    {
        CommandTreeWidget w;
        nested(w);
        QListWidget *grid = cards(w);
        open(grid, 0);
        QCOMPARE(grid->count(), 2); // a subpasta primeiro, depois o comando
        QCOMPARE(grid->item(0)->text(), QStringLiteral("API"));
        QCOMPARE(grid->item(1)->text(), QStringLiteral("build"));

        open(grid, 0);
        QCOMPARE(w.currentFolderId(), QStringLiteral("api"));
        QCOMPARE(w.currentSelectionId(), QStringLiteral("serve"));

        // Voltar sobe um nível e marca a pasta de onde se veio.
        QTest::mouseClick(button(w, "folderPathBack"), Qt::LeftButton);
        QCOMPARE(w.currentFolderId(), QStringLiteral("dev"));
        QCOMPARE(w.currentSelectionId(), QStringLiteral("api"));
        QVERIFY(w.currentSelectionIsFolder());
    }

    void droppingAnItemOnAFolderMovesIt()
    {
        CommandTreeWidget w;
        nested(w);
        QListWidget *grid = cards(w);
        open(grid, 0);
        QSignalSpy moved(&w, &CommandTreeWidget::structureChanged);
        const QPoint from = grid->visualItemRect(grid->item(1)).center();
        const QPoint to = grid->visualItemRect(grid->item(0)).center();
        QTest::mousePress(grid->viewport(), Qt::LeftButton, {}, from);
        QTest::mouseRelease(grid->viewport(), Qt::LeftButton, {}, to);
        QCOMPARE(moved.count(), 1);
        const auto placements = moved.first().first().value<QVector<TreeNodePlacement>>();
        const auto build = std::find_if(placements.cbegin(), placements.cend(),
                                        [](const TreeNodePlacement &p) { return p.id == QStringLiteral("build"); });
        QVERIFY(build != placements.cend());
        QCOMPARE(build->parentId, QStringLiteral("api"));
    }

    void goingToANestedItemOpensItsFolderAndSurvivesReload()
    {
        CommandTreeWidget w;
        nested(w);
        QVERIFY(w.selectCommand(QStringLiteral("serve")));
        QCOMPARE(w.currentFolderId(), QStringLiteral("api"));
        Folder sub = folder(QStringLiteral("api"), QStringLiteral("API"));
        sub.parentId = QStringLiteral("dev");
        w.setData({folder(QStringLiteral("dev"), QStringLiteral("Dev")), sub},
                  {command(QStringLiteral("serve"), QStringLiteral("api"))});
        QCOMPARE(w.currentFolderId(), QStringLiteral("api"));
        QCOMPARE(w.currentSelectionId(), QStringLiteral("serve"));
    }

    void searchHidesCardsWithoutMatches()
    {
        CommandTreeWidget w;
        fill(w);
        w.setFilterQuery(QStringLiteral("deploy"));
        QVERIFY(cards(w)->item(0)->isHidden());
        QVERIFY(!cards(w)->item(1)->isHidden());
        w.setFilterQuery(QString());
        QVERIFY(!cards(w)->item(0)->isHidden());
    }

    void turningItOffBringsTheTabsBack()
    {
        CommandTreeWidget w;
        fill(w);
        w.setFolderCards(false);
        QVERIFY(!cards(w)->isVisible());
        QVERIFY(w.findChild<QTabWidget *>()->tabBar()->isVisible());
    }
};

QTEST_MAIN(TestFolderCards)
#include "test_folder_cards.moc"
