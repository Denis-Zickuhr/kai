#include <QTest>
#include <QTemporaryDir>
#include <QPushButton>
#include <QSignalSpy>
#include <QLabel>
#include <QToolButton>

#include "core/config-manager.h"
#include "core/boot-state.h"
#include "ui/shared/help-dialog.h"
#include "ui/shared/whats-new.h"
#include "ui/main-window.h"
#include "ui/shared/welcome-screen.h"
#include "ui/shared/action-group-container.h"
#include "ui/features/output/terminal-drawer.h"
#include "ui/features/command-editor/command-tree-widget.h"
#include "utils/design-tokens.h"

using namespace kai::ui;
using kai::core::ConfigManager;
using kai::core::CommandsData;
using kai::core::Folder;
using kai::core::Command;

// Tela de boas-vindas: aparece com 0 comandos e 0 pastas (instalação limpa, não "pasta selecionada vazia") e some
// ao criar o primeiro item, via MainWindow::updateWelcomeScreenVisibility().
class TestWelcomeScreen : public QObject {
    Q_OBJECT

private slots:
    // Troca de tema: a tela montava todo o estilo na construção (accent de fallback, o roxo do Dracula) e não o
    // acompanhava depois. applyTheme() refaz com o accent atual, e os botões seguem ligados aos sinais.
    void welcomeScreenFollowsTheAccentAfterAThemeChange()
    {
        namespace tk = kai::utils::tokens;
        tk::publishTheme({{QStringLiteral("bg"), QStringLiteral("#101010")},
                          {QStringLiteral("fg"), QStringLiteral("#eeeeee")},
                          {QStringLiteral("accent_color"), QStringLiteral("#ff2244")}});
        WelcomeScreen welcome;
        auto anyStyleHas = [&welcome](const QString &hex) {
            for (QWidget *child : welcome.findChildren<QWidget *>()) {
                if (child->styleSheet().contains(hex, Qt::CaseInsensitive)) {
                    return true;
                }
            }
            return false;
        };
        QVERIFY(anyStyleHas(QStringLiteral("#ff2244")));

        tk::publishTheme({{QStringLiteral("bg"), QStringLiteral("#101010")},
                          {QStringLiteral("fg"), QStringLiteral("#eeeeee")},
                          {QStringLiteral("accent_color"), QStringLiteral("#22cc88")}});
        QVERIFY2(anyStyleHas(QStringLiteral("#ff2244")), "sem applyTheme o estilo continua no accent antigo");
        welcome.applyTheme();
        QVERIFY(anyStyleHas(QStringLiteral("#22cc88")));
        QVERIFY(!anyStyleHas(QStringLiteral("#ff2244")));

        QSignalSpy folderSpy(&welcome, &WelcomeScreen::newFolderRequested);
        QSignalSpy commandSpy(&welcome, &WelcomeScreen::newCommandRequested);
        const auto buttons = welcome.findChildren<QPushButton *>();
        QVERIFY(buttons.size() >= 2);
        buttons.at(0)->click();
        buttons.at(1)->click();
        QCOMPARE(folderSpy.count(), 1);
        QCOMPARE(commandSpy.count(), 1);
        tk::publishTheme({});
    }

    void freshInstallShowsWelcomeScreenAndHidesTree()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *welcome = window.findChild<WelcomeScreen *>();
        auto *tree = window.findChild<CommandTreeWidget *>();
        QVERIFY(welcome != nullptr);
        QVERIFY(tree != nullptr);

        QVERIFY(welcome->isVisible());
        QVERIFY(!tree->isVisible());
    }

    // Na tela de boas-vindas nada além dela aparece (nem Saída, lista ou barras de ação); fechar devolve tudo.
    void welcomeScreenHidesOutputListAndActionBars()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *welcome = window.findChild<WelcomeScreen *>();
        auto *tree = window.findChild<CommandTreeWidget *>();
        auto *drawer = window.findChild<TerminalDrawer *>();
        QVERIFY(welcome != nullptr && tree != nullptr && drawer != nullptr);

        QVERIFY(welcome->isVisible());
        QVERIFY(!tree->isVisible());
        QVERIFY2(!drawer->isVisible(), "a Saída deve ficar oculta na tela de boas-vindas");
        for (auto *bar : window.findChildren<ActionGroupContainer *>()) {
            QVERIFY2(!bar->isVisible(), "barras de ação devem ficar ocultas na tela de boas-vindas");
        }

        emit welcome->closeRequested();
        QTest::qWait(30);
        QVERIFY(!welcome->isVisible());
        QVERIFY(tree->isVisible());
        QVERIFY(drawer->isVisible());
    }

    void addingAFolderSwitchesBackToTheTree()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

        // Persiste uma pasta antes de construir a janela: reloadCommandTree() no boot (via loadConfig()) já reflete o novo
        // estado, sem simular o diálogo modal.
        ConfigManager config;
        CommandsData data;
        Folder folder;
        folder.id = QStringLiteral("f_1");
        folder.name = QStringLiteral("Minha Pasta");
        data.folders << folder;
        QVERIFY(config.saveCommands(data));

        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *welcome = window.findChild<WelcomeScreen *>();
        auto *tree = window.findChild<CommandTreeWidget *>();
        QVERIFY(welcome != nullptr);
        QVERIFY(tree != nullptr);

        QVERIFY(!welcome->isVisible());
        QVERIFY(tree->isVisible());
    }

    void nonEmptyFolderWithNoCommandsStillShowsTree()
    {
        // Uma pasta vazia num app já usado não reexibe a tela; só a ausência total de pastas e comandos conta como recém-bootado.
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

        ConfigManager config;
        CommandsData data;
        Folder folder;
        folder.id = QStringLiteral("f_empty");
        folder.name = QStringLiteral("Pasta Vazia");
        data.folders << folder;
        QVERIFY(config.saveCommands(data));

        MainWindow window;
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *welcome = window.findChild<WelcomeScreen *>();
        QVERIFY(welcome != nullptr);
        QVERIFY(!welcome->isVisible());
    }

    void versionBumpRules()
    {
        using kai::core::hasVersionBump;
        QVERIFY(!hasVersionBump({}, QStringLiteral("1.1.0"), false)); // instalação limpa
        QVERIFY(hasVersionBump({}, QStringLiteral("1.1.0"), true));   // já usava o Kai
        QVERIFY(hasVersionBump({QStringLiteral("1.1.0-beta.2")}, QStringLiteral("1.1.0"), true));
        QVERIFY(!hasVersionBump({QStringLiteral("1.1.0")}, QStringLiteral("1.1.0"), true));
        QVERIFY(!hasVersionBump({QStringLiteral("1.1.0")}, QStringLiteral("1.0.0"), true)); // downgrade
    }

    // Bump: abre nas novidades sem mostrar a janela; a versão só é registrada quando a tela aparece.
    void versionBumpShowsWhatsNewOnceSeen()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());
        qputenv("XDG_CONFIG_HOME", tempDir.path().toUtf8());

        ConfigManager config;
        CommandsData data;
        Folder folder;
        folder.id = QStringLiteral("f_1");
        folder.name = QStringLiteral("Pasta");
        data.folders << folder;
        QVERIFY(config.saveCommands(data));
        const QString statePath = kai::core::bootStatePath(config.configDirPath());
        QVERIFY(kai::core::saveBootState(statePath, {QStringLiteral("1.0.0")}));

        MainWindow window;
        window.announceVersion(QStringLiteral("1.1.0"));
        QVERIFY(!window.isVisible());
        QCOMPARE(kai::core::loadBootState(statePath).lastBootVersion, QStringLiteral("1.0.0"));

        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *welcome = window.findChild<WelcomeScreen *>();
        QVERIFY(welcome && welcome->isVisible() && welcome->isUpdateMode());
        QCOMPARE(kai::core::loadBootState(statePath).lastBootVersion, QStringLiteral("1.1.0"));

        emit welcome->closeRequested();
        QVERIFY(!welcome->isVisible());

        MainWindow again;
        again.announceVersion(QStringLiteral("1.1.0"));
        again.show();
        QVERIFY(QTest::qWaitForWindowExposed(&again));
        QVERIFY(!again.findChild<WelcomeScreen *>()->isVisible());
    }

    void highlightsLinkToExistingHelpTopics()
    {
        const QStringList topics = helpTopicIds();
        for (const ReleaseNotes &release : releaseNotes()) {
            for (const ReleaseHighlight &h : release.highlights) {
                QVERIFY2(topics.contains(h.helpTopic), qPrintable(h.helpTopic));
            }
        }
        WelcomeScreen welcome;
        QSignalSpy spy(&welcome, &WelcomeScreen::helpRequested);
        auto *link = welcome.findChild<QLabel *>(QStringLiteral("welcomeHelpLink"));
        QVERIFY(link);
        emit link->linkActivated(releaseNotes().first().highlights.first().helpTopic);
        QCOMPARE(spy.count(), 1);
    }

    // O botão "+ Nova Pasta" do passo 1 dispara o mesmo sinal que o da toolbar (verificado na origem, WelcomeScreen).
    void newFolderButtonEmitsSignal()
    {
        WelcomeScreen welcome;
        QSignalSpy spy(&welcome, &WelcomeScreen::newFolderRequested);
        auto *button = welcome.findChild<QPushButton *>();
        QVERIFY(button != nullptr);
        button->click();
        QCOMPARE(spy.count(), 1);
    }
};

QTEST_MAIN(TestWelcomeScreen)
#include "test_welcome_screen.moc"
