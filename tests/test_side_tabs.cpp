#include <QTest>

#include <QFontMetrics>
#include <QTabBar>
#include <QTabWidget>
#include <QVBoxLayout>

#include "ui/shared/panel-metrics.h"
#include "ui/shared/flat-tab-bar.h"
#include "ui/shared/tab-bar-style.h"
#include "ui/shared/tab-strip-background.h"

using namespace kai::ui;

class TestSideTabs : public QObject {
    Q_OBJECT

private slots:
    // Abas laterais: o texto fica na horizontal ao lado do ícone, então a guia é mais larga que alta (girado, o Qt
    // faria a coluna estreita e cortaria o nome em "An…").
    void sideTabsKeepTextHorizontal()
    {
        FlatTabWidget tabs;
        tabs.setTabPosition(QTabWidget::West);
        tabs.addTab(new QWidget, QStringLiteral("Dotfiles"));
        tabs.addTab(new QWidget, QStringLiteral("Analytics"));
        QTabBar *bar = tabs.tabBar();
        bar->setStyleSheet(flatTabBarQss(30, QTabWidget::West));
        tabs.resize(400, 300);
        tabs.show();
        QVERIFY(QTest::qWaitForWindowExposed(&tabs));

        const int textWidth = QFontMetrics(bar->font()).horizontalAdvance(QStringLiteral("Analytics"));
        QVERIFY2(bar->width() >= textWidth, qPrintable(QStringLiteral("bar %1 < text %2").arg(bar->width()).arg(textWidth)));
        QVERIFY(bar->tabRect(0).width() > bar->tabRect(0).height());
        QVERIFY(bar->tabRect(1).height() < 60);
    }

    // Faixa de abas embaixo: encostada no fundo da moldura, os cantos de baixo seguem o raio (não ficam quadrados).
    void bottomStripRoundsItsBottomCorners()
    {
        QWidget card;
        card.setObjectName(QStringLiteral("panelCard"));
        auto *layout = new QVBoxLayout(&card);
        const int inset = panelFrameInset();
        layout->setContentsMargins(inset, inset, inset, inset);
        auto *tabs = new QTabWidget(&card);
        tabs->setTabPosition(QTabWidget::South);
        tabs->addTab(new QWidget, QStringLiteral("Projetos"));
        layout->addWidget(tabs);
        auto *strip = new TabStripBackground(tabs, tabs->tabBar());
        card.resize(300, 200);
        card.show();
        QVERIFY(QTest::qWaitForWindowExposed(&card));
        QCoreApplication::processEvents();

        QVERIFY(panelInnerRadius() > 1);
        const QImage image = strip->grab().toImage();
        QCOMPARE(image.pixelColor(0, image.height() - 1).alpha(), 0); // canto de baixo arredondado
        QVERIFY(image.pixelColor(0, 0).alpha() > 0);                   // o de cima segue reto
    }
};

QTEST_MAIN(TestSideTabs)
#include "test_side_tabs.moc"
