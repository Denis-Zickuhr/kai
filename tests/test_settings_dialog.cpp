// O modelo de páginas das Configurações: árvore, busca, navegação, Aplicar/OK/Cancelar, Reset e validação.

#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QGroupBox>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTemporaryDir>
#include <QTest>

#include "core/config-manager.h"
#include "ui/app-stylesheet.h"
#include "ui/features/settings/settings-dialog.h"
#include "ui/features/settings/tabs/ai-tab.h"
#include "ui/features/settings/tabs/screenshot-tab.h"
#include "ui/features/settings/tabs/shortcuts-tab.h"
#include "ui/shared/paged-dialog/page-tree.h"
#include "ui/shared/paged-dialog/search-highlight.h"
#include "ui/shared/search-line-edit.h"
#include "ui/shared/shortcut-capture-field.h"
#include "utils/design-tokens.h"
#include "utils/theme-manager.h"
#include "utils/translation-manager.h"

using namespace kai::ui;
using namespace kai::core;

namespace {

struct Fixture {
    QTemporaryDir themes;
    CommandsData commands;
    QVector<Collection> collections;
    std::unique_ptr<SettingsDialog> dialog;
    QList<SettingsDialog::Changes> applied;

    explicit Fixture(const SettingsData &settings = SettingsData())
    {
        dialog = std::make_unique<SettingsDialog>(settings, QStringList{QStringLiteral("dracula")}, themes.path(),
                                                  commands, collections, []() {}, []() {});
        dialog->setApplyHandler([this](const SettingsDialog::Changes &c) {
            applied << c;
            return true;
        });
        dialog->openPage(QStringLiteral("system"));
    }

    // Um controle de uma página (cria a página se preciso).
    template <class T> T *field(const char *page, const char *name) const
    {
        return dialog->ensurePage(QLatin1String(page))->findChild<T *>(QLatin1String(name));
    }
    QCheckBox *smart() const { return field<QCheckBox>("treebehavior", "smartFocusField"); }
    QSpinBox *timeout() const { return field<QSpinBox>("processes", "gracefulStopTimeoutField"); }

    QPushButton *button(const char *name) const { return dialog->findChild<QPushButton *>(QLatin1String(name)); }
    PageTree *tree() const { return dialog->findChild<PageTree *>(); }
    QString currentTreeId() const { return tree()->currentIndex().data(page_tree::kIdRole).toString(); }
    // Só as páginas (folhas), em qualquer nível.
    QStringList visibleTreeIds(const QModelIndex &parent = {}) const
    {
        QStringList out;
        const auto *model = tree()->model();
        for (int i = 0; i < model->rowCount(parent); ++i) {
            const QModelIndex index = model->index(i, 0, parent);
            if (index.data(page_tree::kGroupRole).toBool()) {
                out << visibleTreeIds(index);
            } else {
                out << index.data(page_tree::kIdRole).toString();
            }
        }
        return out;
    }
    void show()
    {
        dialog->show();
        QVERIFY(QTest::qWaitForWindowExposed(dialog.get()));
    }
};

} // namespace

class TestSettingsDialog : public QObject {
    Q_OBJECT

    QTemporaryDir m_config;

private slots:
    void initTestCase()
    {
        qputenv("XDG_CONFIG_HOME", m_config.path().toUtf8());
        kai::utils::TranslationManager::instance().loadLanguage(QStringLiteral("pt"));
    }

    void cleanup()
    {
        QFile::remove(ConfigManager().configDirPath() + QStringLiteral("/settings-ui.json"));
    }

    void pagesAreOnlyCreatedWhenVisited()
    {
        Fixture f;
        QVERIFY(f.dialog->page(QStringLiteral("system"))->widget());
        QVERIFY(!f.dialog->page(QStringLiteral("kip"))->widget());
        // As do mesmo grupo aparecem juntas: já nascem com a primeira.
        QVERIFY(f.dialog->page(QStringLiteral("notifications"))->widget());
        f.dialog->openPage(QStringLiteral("kip"));
        QWidget *kip = f.dialog->page(QStringLiteral("kip"))->widget();
        QVERIFY(kip);
        f.dialog->openPage(QStringLiteral("system"));
        f.dialog->openPage(QStringLiteral("kip"));
        QCOMPARE(f.dialog->page(QStringLiteral("kip"))->widget(), kip); // mantida em memória
    }

    void applyFollowsRealChangesInAnyPageAndSwitchingNeverDiscards()
    {
        Fixture f;
        f.show();
        QPushButton *apply = f.button("dialogApply");
        QTRY_VERIFY(!apply->isEnabled());
        QVERIFY(!f.button("pageReset")->isVisible());

        f.dialog->openPage(QStringLiteral("treebehavior"));
        const bool smart = f.smart()->isChecked();
        f.smart()->setChecked(!smart);
        QTRY_VERIFY(apply->isEnabled());
        QTRY_VERIFY(f.button("pageReset")->isVisible());

        f.dialog->openPage(QStringLiteral("notifications"));
        QTRY_VERIFY(!f.button("pageReset")->isVisible()); // esta página não mudou...
        QVERIFY(apply->isEnabled());                      // ...mas há pendência em outra
        f.dialog->openPage(QStringLiteral("treebehavior"));
        QCOMPARE(f.smart()->isChecked(), !smart);

        f.smart()->setChecked(smart); // desfeito à mão
        QTRY_VERIFY(!apply->isEnabled());
        QVERIFY(f.applied.isEmpty());
    }

    void applyWritesOnlyTheModifiedPagesOverWhatIsSavedAndStaysOpen()
    {
        Fixture f;
        SettingsData onDisk;
        onDisk.activeEnvironmentId = QStringLiteral("mudou-pela-bandeja");
        onDisk.kip.handshakeTimeoutSec = 33;
        f.dialog->setBaselineSource([onDisk]() { return onDisk; });
        f.show();
        f.dialog->openPage(QStringLiteral("kip")); // aberta e sem mudança: não pode sobrescrever
        f.timeout()->setValue(42);
        QTRY_VERIFY(f.button("dialogApply")->isEnabled());
        f.button("dialogApply")->click();

        QCOMPARE(f.applied.size(), 1);
        QCOMPARE(f.applied.first().after.gracefulStopTimeoutSec, 42);
        QCOMPARE(f.applied.first().after.kip.handshakeTimeoutSec, 33);
        QCOMPARE(f.applied.first().after.activeEnvironmentId, QStringLiteral("mudou-pela-bandeja"));
        QVERIFY(!f.applied.first().ai);
        QVERIFY(!f.applied.first().providers);
        QVERIFY(f.dialog->isVisible());
        QVERIFY(!f.button("dialogApply")->isEnabled());
    }

    void okAppliesAndClosesAndCancelDiscardsWithoutAsking()
    {
        {
            Fixture f;
            f.show();
            f.timeout()->setValue(42);
            f.button("dialogCancel")->click();
            QVERIFY(!f.dialog->isVisible());
            QVERIFY(f.applied.isEmpty());
        }
        Fixture f;
        f.show();
        f.timeout()->setValue(42);
        f.button("dialogOk")->click();
        QVERIFY(!f.dialog->isVisible());
        QCOMPARE(f.applied.size(), 1);
        QCOMPARE(f.dialog->result(), int(QDialog::Accepted));
    }

    void okWithNothingModifiedJustCloses()
    {
        Fixture f;
        f.show();
        f.button("dialogOk")->click();
        QVERIFY(!f.dialog->isVisible());
        QVERIFY(f.applied.isEmpty());
    }

    void aFailedSaveKeepsEverythingPending()
    {
        Fixture f;
        f.dialog->setApplyHandler([](const SettingsDialog::Changes &) { return false; });
        f.show();
        f.timeout()->setValue(42);
        f.button("dialogOk")->click();
        QVERIFY(f.dialog->isVisible());
        QVERIFY(f.dialog->hasPendingChanges());
    }

    void aValidationErrorOpensThePageWithTheProblemAndSavesNothing()
    {
        Fixture f;
        f.show();
        auto *field = f.field<ShortcutCaptureField>("captureshortcuts", "screenshotHotkey_gui");
        QVERIFY(field);
        f.timeout()->setValue(42);
        field->setKeySequenceString(SettingsData().globalHotkey);
        f.button("dialogOk")->click();
        QVERIFY(f.dialog->isVisible());
        QVERIFY(f.applied.isEmpty());
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("captureshortcuts"));
        auto *error = f.dialog->findChild<QLabel *>(QStringLiteral("pageError"));
        QVERIFY(error->isVisible());
        QVERIFY(error->text().contains(SettingsData().globalHotkey));
    }

    void resetRevertsOnlyTheCurrentPage()
    {
        Fixture f;
        f.show();
        const int timeout = f.timeout()->value();
        f.timeout()->setValue(timeout + 5);
        f.dialog->openPage(QStringLiteral("kip"));
        f.dialog->ensurePage(QStringLiteral("kip"))->findChild<QSpinBox *>()->stepUp();
        f.button("pageReset")->click();
        QVERIFY(!f.dialog->page(QStringLiteral("kip"))->isModified());
        QVERIFY(f.dialog->page(QStringLiteral("processes"))->isModified());
        f.dialog->openPage(QStringLiteral("processes"));
        f.button("pageReset")->click();
        QCOMPARE(f.timeout()->value(), timeout);
        QVERIFY(!f.dialog->hasPendingChanges());
    }

    void searchFiltersTheTreeHighlightsAndEscClearsBeforeClosing()
    {
        Fixture f;
        f.show();
        const QStringList all = f.visibleTreeIds();
        QCOMPARE(all.size(), 29);

        // Acentos, maiúsculas e prefixo; "notificacoes" só existe na página Notificações e nas que a citam.
        f.dialog->setSearchText(QStringLiteral("NOTIFICAC"));
        QVERIFY(f.visibleTreeIds().contains(QStringLiteral("notifications")));
        QVERIFY(f.visibleTreeIds().size() < all.size());
        QCOMPARE(f.currentTreeId(), f.visibleTreeIds().first());
        QCOMPARE(f.dialog->currentPageId(), f.visibleTreeIds().first());

        // Termos combinam com E.
        f.dialog->setSearchText(QStringLiteral("kip janela"));
        QCOMPARE(f.visibleTreeIds(), QStringList{QStringLiteral("kip")});
        QWidget *kip = f.dialog->page(QStringLiteral("kip"))->widget();
        auto *highlight = kip->findChild<SearchHighlight *>();
        QVERIFY(highlight && highlight->isVisible());
        QVERIFY(!highlight->matches().isEmpty());

        f.dialog->setSearchText(QStringLiteral("zzzznada"));
        QVERIFY(f.visibleTreeIds().isEmpty());
        QVERIFY(f.dialog->findChild<QLabel *>(QStringLiteral("pageEmpty"))->isVisible());

        auto *search = f.dialog->findChild<SearchLineEdit *>();
        search->setFocus();
        QTest::keyClick(search, Qt::Key_Escape);
        QVERIFY(search->text().isEmpty());
        QVERIFY(f.dialog->isVisible());
        QCOMPARE(f.visibleTreeIds(), all);
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("kip"));
        QTest::keyClick(f.dialog.get(), Qt::Key_Escape);
        QVERIFY(!f.dialog->isVisible());
    }

    // Um controle novo sem chave em settingsSearchKeys() ficaria invisível para a busca.
    void everyControlTextOfEveryPageIsSearchable()
    {
        Fixture f;
        QStringList missing;
        for (const QString &id : f.dialog->pageIds()) {
            if (id == QStringLiteral("storage")) {
                continue; // lista itens do usuário
            }
            QWidget *page = f.dialog->ensurePage(id);
            QString haystack = f.dialog->page(id)->title() + QLatin1Char('\n')
                + f.dialog->page(id)->searchableStrings().join(QLatin1Char('\n'));
            haystack = foldSearchText(haystack);
            QStringList texts;
            for (const QCheckBox *box : page->findChildren<QCheckBox *>()) {
                texts << box->text();
            }
            for (const QGroupBox *group : page->findChildren<QGroupBox *>()) {
                texts << group->title();
            }
            for (const QString &text : std::as_const(texts)) {
                if (!text.isEmpty() && !haystack.contains(foldSearchText(text))) {
                    missing << id + QStringLiteral(": ") + text;
                }
            }
        }
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(QLatin1Char('\n'))));
    }

    void treeKeyboardAndGroupSelection()
    {
        Fixture f;
        f.show();
        PageTree *tree = f.tree();
        tree->setFocus();
        QCOMPARE(f.currentTreeId(), QStringLiteral("system"));
        QTest::keyClick(tree, Qt::Key_Down);
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("window"));
        QTest::keyClick(tree, Qt::Key_Left); // sobe ao grupo
        QCOMPARE(f.currentTreeId(), QStringLiteral("application"));
        QTest::keyClick(tree, Qt::Key_Left); // recolhe
        QVERIFY(!tree->isExpanded(tree->currentIndex()));
        QTest::keyClick(tree, Qt::Key_Right); // expande
        QVERIFY(tree->isExpanded(tree->currentIndex()));
        QTest::keyClick(tree, Qt::Key_Right); // desce ao primeiro filho
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("system"));

        // Clicar no nome de um grupo abre o primeiro filho.
        const QModelIndex group = tree->model()->index(1, 0);
        QTest::mouseClick(tree->viewport(), Qt::LeftButton, Qt::NoModifier, tree->visualRect(group).center());
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("theme"));
        QCOMPARE(f.currentTreeId(), QStringLiteral("theme"));
    }

    void subgroupsShowTheWholePathAndOpenTheirFirstPage()
    {
        Fixture f;
        f.show();
        f.dialog->openPage(QStringLiteral("aimcp"));
        QTest::qWait(20); // o caminho anterior sai e o novo aparece na volta do laço de eventos
        QStringList crumbs;
        QPushButton *aiCrumb = nullptr;
        for (QPushButton *crumb : f.dialog->findChildren<QPushButton *>(QStringLiteral("pageCrumb"))) {
            if (crumb->isVisible()) {
                crumbs << crumb->text();
                aiCrumb = crumb;
            }
        }
        QCOMPARE(crumbs, (QStringList{kai::utils::tr(QStringLiteral("settings.nav.integrations")),
                                      kai::utils::tr(QStringLiteral("settings.group.ai"))}));
        QVERIFY(f.tree()->isExpanded(f.tree()->currentIndex().parent()));
        QVERIFY(f.tree()->isExpanded(f.tree()->currentIndex().parent().parent()));
        aiCrumb->click();
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("aiproviders"));
    }

    // Páginas irmãs escrevem no mesmo objeto: uma não pode apagar o que a outra mudou.
    void splitPagesMergeTheirPartsOfTheSameSettings()
    {
        Fixture f;
        f.show();
        f.field<QCheckBox>("capture", "screenshotEnabled")->setChecked(false);
        f.field<QLineEdit>("capturesave", "screenshotPattern")->setText(QStringLiteral("x-%Y"));
        f.field<QSpinBox>("aiassistant", "aiMaxStepsField")->setValue(7);
        f.field<QCheckBox>("aimcp", "aiMcpEnableField")->setChecked(true);
        f.field<QCheckBox>("outputview", "outputWrapField")->setChecked(true);
        QVERIFY(f.dialog->applyChanges());
        QCOMPARE(f.applied.size(), 1);
        const SettingsDialog::Changes &c = f.applied.first();
        QVERIFY(!c.after.screenshot.enabled);
        QCOMPARE(c.after.screenshot.filenamePattern, QStringLiteral("x-%Y"));
        QVERIFY(c.after.outputWrap);
        QVERIFY(c.ai);
        QCOMPARE(c.ai->maxAgentSteps, 7);
        QVERIFY(c.ai->mcpEnabled);
    }

    void pagesOfAGroupShareOneSheetAndTheTreeFollowsTheScroll()
    {
        Fixture f;
        f.dialog->resize(900, 520);
        f.show();
        QScrollArea *sheet = nullptr;
        for (QScrollArea *area : f.dialog->findChildren<QScrollArea *>(QStringLiteral("pageScroll"))) {
            if (area->isVisible()) {
                sheet = area;
            }
        }
        QVERIFY(sheet);
        QStringList titles;
        for (const QLabel *title : sheet->findChildren<QLabel *>(QStringLiteral("pageSectionTitle"))) {
            QVERIFY(title->isVisible());
            titles << title->text();
        }
        QCOMPARE(titles.size(), 5); // todo o grupo Aplicativo
        QScrollBar *bar = sheet->verticalScrollBar();
        QTRY_VERIFY(bar->maximum() > 0);
        QCOMPARE(bar->value(), 0);

        // Clicar na árvore leva à seção, na mesma folha.
        f.dialog->openPage(QStringLiteral("documents"));
        QTRY_VERIFY(bar->value() > 0);
        QVERIFY(sheet->isVisible());
        QCOMPARE(f.currentTreeId(), QStringLiteral("documents"));

        // Rolar à mão muda a página atual (e a seleção da árvore), sem encher o histórico.
        bar->setValue(0);
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("system"));
        QCOMPARE(f.currentTreeId(), QStringLiteral("system"));
        bar->setValue(bar->maximum());
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("notifications"));
        f.dialog->goBack();
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("system"));
    }

    void captureSwitchDisablesTheOtherCapturePages()
    {
        Fixture f;
        QWidget *pattern = f.field<QLineEdit>("capturesave", "screenshotPattern");
        QVERIFY(pattern->isEnabledTo(f.dialog.get()));
        f.field<QCheckBox>("capture", "screenshotEnabled")->setChecked(false);
        QVERIFY(!pattern->isEnabledTo(f.dialog->page(QStringLiteral("capturesave"))->widget()));
        // Uma página criada depois já nasce desativada.
        QWidget *editor = f.dialog->ensurePage(QStringLiteral("captureeditor"));
        QVERIFY(!editor->findChild<QGroupBox *>()->isEnabled());
    }

    // Clique no título recolhe a seção ou o grupo; a busca reabre.
    void sectionsAndGroupsCollapseAndSearchOpensThemAgain()
    {
        Fixture f;
        f.show();
        f.dialog->resize(1000, 700);
        f.dialog->openPage(QStringLiteral("window"));
        QWidget *content = f.dialog->ensurePage(QStringLiteral("window"));
        QGroupBox *group = content->findChild<QGroupBox *>();
        QVERIFY(group);
        QTRY_VERIFY(group->height() > 60);
        const int open = group->height();
        QTest::mouseClick(group, Qt::LeftButton, Qt::NoModifier, QPoint(40, 8));
        QTRY_VERIFY(group->height() < open / 2);

        QWidget *body = content->parentWidget();
        QWidget *header = body->parentWidget()->findChild<QWidget *>(QStringLiteral("pageSectionHeader"),
                                                                    Qt::FindDirectChildrenOnly);
        QVERIFY(header);
        QTest::mouseClick(header, Qt::LeftButton, Qt::NoModifier, QPoint(8, header->height() - 6));
        QTRY_VERIFY(!body->isVisible());

        f.dialog->setSearchText(group->title());
        QTRY_VERIFY(body->isVisible());
        QTRY_VERIFY(group->height() > 60);
    }

    void historyGoesBackAndForward()
    {
        Fixture f;
        f.dialog->openPage(QStringLiteral("kip"));
        f.dialog->openPage(QStringLiteral("store"));
        f.dialog->goBack();
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("kip"));
        QCOMPARE(f.currentTreeId(), QStringLiteral("kip"));
        f.dialog->goForward();
        QCOMPARE(f.dialog->currentPageId(), QStringLiteral("store"));
    }

    void foldStateLastPageAndSizeAreRemembered()
    {
        {
            Fixture f;
            f.show();
            f.dialog->resize(900, 600);
            f.tree()->collapse(f.tree()->model()->index(2, 0));
            f.dialog->openPage(QStringLiteral("shortcuts"));
            f.dialog->reject();
        }
        CommandsData commands;
        QVector<Collection> collections;
        QTemporaryDir themes;
        SettingsDialog dialog(SettingsData(), {QStringLiteral("dracula")}, themes.path(), commands, collections,
                              []() {}, []() {});
        QCOMPARE(dialog.currentPageId(), QStringLiteral("shortcuts"));
        auto *tree = dialog.findChild<PageTree *>();
        QVERIFY(!tree->isExpanded(tree->model()->index(2, 0)));
        dialog.show();
        QCOMPARE(dialog.size(), QSize(900, 600));
    }

    // Só com KAI_TEST_SCREENSHOT_DIR: cada página nos três estilos de canto, mais busca, erro e árvore sem foco.
    void screenshotsForManualReview()
    {
        const QString dir = QString::fromLocal8Bit(qgetenv("KAI_TEST_SCREENSHOT_DIR"));
        if (dir.isEmpty()) {
            QSKIP("defina KAI_TEST_SCREENSHOT_DIR para gerar as imagens");
        }
        const auto saved = kai::utils::tokens::effects();
        for (int corner : {0, 1, 2}) {
            auto effects = saved;
            effects.cornerStyle = corner;
            kai::utils::tokens::setEffects(effects);
            QFile::remove(ConfigManager().configDirPath() + QStringLiteral("/settings-ui.json"));
            // O mesmo QSS que o app usa: o tema (a partir do repositório) e o do design system.
            kai::utils::ThemeManager theme;
            QVERIFY(theme.loadThemeFromFile(QStringLiteral("assets/themes/dracula.json")));
            Fixture f;
            f.dialog->setStyleSheet(kai::ui::themeStyleSheet(theme.currentTheme().qss));
            f.dialog->resize(980, 660);
            f.show();
            const auto shot = [&](const QString &name) {
                QTest::qWait(80);
                f.dialog->grab().save(QStringLiteral("%1/c%2-%3.png").arg(dir).arg(corner).arg(name));
            };
            if (corner == 2) {
                for (const QString &id : f.dialog->pageIds()) {
                    f.dialog->openPage(id);
                    shot(id);
                }
            }
            f.dialog->openPage(QStringLiteral("treebehavior"));
            f.tree()->setFocus();
            f.smart()->setChecked(!f.smart()->isChecked());
            shot(QStringLiteral("0-modified"));
            f.dialog->setSearchText(QStringLiteral("kip janela"));
            shot(QStringLiteral("1-search"));
            f.dialog->setSearchText(QStringLiteral("zzzz"));
            shot(QStringLiteral("2-empty"));
            f.dialog->setSearchText(QString());
            f.field<ShortcutCaptureField>("captureshortcuts", "screenshotHotkey_gui")
                ->setKeySequenceString(SettingsData().globalHotkey);
            f.dialog->applyChanges();
            shot(QStringLiteral("3-error"));
        }
        kai::utils::tokens::setEffects(saved);
    }
};

QTEST_MAIN(TestSettingsDialog)
#include "test_settings_dialog.moc"
