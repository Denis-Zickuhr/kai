#include <QTest>
#include <QLineEdit>
#include <QToolButton>
#include <QApplication>
#include <QPushButton>
#include <QLabel>
#include <QCheckBox>
#include <QListWidget>
#include <QStackedWidget>
#include <QDialogButtonBox>
#include <QDialog>
#include <QComboBox>
#include <QSpinBox>
#include <QTableWidget>

#include "core/pipeline-model.h"
#include "ui/features/command-editor/parameter-editor-widget.h"
#include "ui/shared/section-nav.h"
#include "ui/features/command-editor/pipeline-step-dialog.h"
#include "ui/shared/collapsible-section-card.h"
#include "ui/features/command-editor/pipeline-steps-editor-widget.h"
#include "ui/features/command-editor/step-rows-editor.h"
#include <QCompleter>
#include "ui/shared/draggable-table-widget.h"
#include "ui/features/command-editor/command-editor-dialog.h"
#include "ui/features/collections/folder-editor-dialog.h"
#include "ui/shared/inline-code-field.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/dialog-frame.h"
#include "utils/translation-manager.h"

#include "ui/shared/working-dir-field.h"

using namespace kai::ui;
using namespace kai::core;

class TestCommandEditorDialog : public QObject {
    Q_OBJECT

private:
    // Troca de aba pelo item do nav lateral, como um clique real.
    static void selectTab(CommandEditorDialog &dialog, const QString &titleKey)
    {
        auto *nav = dialog.findChild<SectionNav *>();
        QVERIFY(nav);
        for (int i = 0; i < nav->count(); ++i) {
            if (nav->text(i) == kai::utils::tr(titleKey)) {
                nav->setCurrentRow(i);
                return;
            }
        }
        QFAIL(qPrintable(QStringLiteral("Aba '%1' não encontrada no nav lateral").arg(titleKey)));
    }
    static void selectConfigurationTab(CommandEditorDialog &dialog)
    {
        selectTab(dialog, QStringLiteral("command.tab.configuration"));
    }

private slots:
    // O "Aplicar" só acende com mudança, grava sem fechar e respeita a validação.
    void applySavesWithoutClosingOnlyWhenSomethingChanged()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Subir");
        existing.command = QStringLiteral("make up");
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        QList<Command> saved;
        dialog.setApplyHandler([&saved](const Command &c) {
            saved << c;
            return true;
        });
        dialog.show();
        auto *box = dialog.findChild<QDialogButtonBox *>();
        QPushButton *apply = box->button(QDialogButtonBox::Apply);
        QVERIFY(apply);
        QTest::qWait(20);
        QVERIFY(!apply->isEnabled());

        auto *nav = dialog.findChild<SectionNav *>();
        auto *cliPath = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        nav->setCurrentRow(0);
        cliPath->setText(QStringLiteral("subir"));
        QTest::keyClick(&dialog, Qt::Key_Shift); // a reavaliação segue a entrada do usuário
        QTRY_VERIFY(apply->isEnabled());
        apply->click();
        QCOMPARE(saved.size(), 1);
        QCOMPARE(saved.first().cliPath, QStringLiteral("subir"));
        QVERIFY(dialog.isVisible());
        QVERIFY(!apply->isEnabled());
    }

    void sectionsOfAGroupShareASheetAndSearchFiltersTheTree()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        dialog.show();
        auto *nav = dialog.findChild<SectionNav *>();
        auto *pages = dialog.findChild<QStackedWidget *>(QStringLiteral("sectionNavPages"));
        nav->setCurrentRow(0);
        QWidget *first = pages->currentWidget();
        auto *params = dialog.findChild<ParameterEditorWidget *>();
        QVERIFY(first->isAncestorOf(params)); // "Geral" e "Parâmetros" são o mesmo grupo
        nav->setSearchText(QStringLiteral("zzzznada"));
        QCOMPARE(pages->currentWidget()->objectName(), QStringLiteral("sectionEmpty"));
        nav->setSearchText(QString());
        QCOMPARE(pages->currentWidget(), first);
    }

    // Aba "Interface CLI": caminho de CLI + Descrição moram nela (a Descrição estava no card "Detalhe" da
    // Configuração, que some em HTTP) e selecioná-la os traz pra página atual.
    void cliFieldsLiveInsideCliInterfaceTab()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);

        // findChild<InlineCodeField*>() sem nome pegaria m_commandField (aba "Geral").
        auto *descriptionField = dialog.findChild<InlineCodeField *>(QStringLiteral("descriptionField"));
        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(descriptionField);
        QVERIFY(cliPathField);

        // objectName específico: o diálogo tem OUTRO QStackedWidget (Shell/HTTP, m_tabWidget).
        auto *stack = dialog.findChild<QStackedWidget *>(QStringLiteral("sectionNavPages"));
        QVERIFY(stack);
        QVERIFY2(!stack->currentWidget()->isAncestorOf(descriptionField),
            "Descrição não deveria estar na aba inicial ('Geral')");

        selectTab(dialog, QStringLiteral("editor.tab.cli"));
        QVERIFY(stack->currentWidget()->isAncestorOf(descriptionField));
        QVERIFY(stack->currentWidget()->isAncestorOf(cliPathField));
    }

    // Em HTTP a aba Configuração (só opções de Shell) some do nav; "Interface CLI" continua.
    void httpCommandHidesConfigurationButKeepsCliTab()
    {
        Command existingHttp;
        existingHttp.id = QStringLiteral("c1");
        existingHttp.name = QStringLiteral("API");
        existingHttp.type = CommandType::Http;
        existingHttp.description = QStringLiteral("Autentica na API");
        HttpConfig cfg;
        cfg.url = QStringLiteral("https://x/api");
        existingHttp.httpConfig = cfg;

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existingHttp);
        auto *nav = dialog.findChild<SectionNav *>();
        QVERIFY(nav);
        bool configurationVisible = false;
        bool cliVisible = false;
        for (int i = 0; i < nav->count(); ++i) {
            const QString text = nav->text(i);
            if (text == kai::utils::tr(QStringLiteral("command.tab.configuration"))) {
                configurationVisible = !nav->isRowHidden(i);
            }
            if (text == kai::utils::tr(QStringLiteral("editor.tab.cli"))) {
                cliVisible = !nav->isRowHidden(i);
            }
        }
        QVERIFY(!configurationVisible);
        QVERIFY(cliVisible);
        QCOMPARE(dialog.buildCommand().description, QStringLiteral("Autentica na API"));
    }

    // cli_path do formulário vai e volta via buildCommand(); comando existente abre já preenchido.
    void cliPathFieldRoundTripsThroughBuildCommand()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        cliPathField->setText(QStringLiteral("env"));
        QCOMPARE(dialog.buildCommand().cliPath, QStringLiteral("env"));
    }

    void existingCommandCliPathIsPrefilledOnEdit()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Subir ambiente");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("up.sh");
        existing.cliPath = QStringLiteral("env");

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        QCOMPARE(cliPathField->text(), QStringLiteral("env"));
    }

    // Editar um comando OCULTO não o torna visível: o formulário não tem o campo, mas o valor tem que sobreviver. O mesmo
    // para o que vem do menu da saída (compactar) e do histórico de uso dos parâmetros.
    void editingAHiddenCommandKeepsItHiddenAndTheFieldsTheFormDoesNotEdit()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Escondido");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("echo x");
        existing.hidden = true;
        existing.compactOutput = true;
        existing.paramUsageHistory.insert(QStringLiteral("env"), {QStringLiteral("prod"), QStringLiteral("dev")});

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        const Command saved = dialog.buildCommand();
        QVERIFY(saved.hidden);
        QVERIFY(saved.compactOutput);
        QCOMPARE(saved.paramUsageHistory, existing.paramUsageHistory);

        // Um comando visível continua visível (e um novo nasce visível).
        Command visible = existing;
        visible.hidden = false;
        QVERIFY(!CommandEditorDialog(QStringLiteral("f1"), {}, {}, nullptr, &visible).buildCommand().hidden);
        QVERIFY(!CommandEditorDialog(QStringLiteral("f1"), {}, {}, nullptr).buildCommand().hidden);
    }

    // "Executar no diretório de invocação" (aba Interface CLI): ida e volta
    // pelo formulário; desmarcado = default.
    void cliInvocationDirCheckRoundTrips()
    {
        CommandEditorDialog fresh(QStringLiteral("f1"), {}, {}, nullptr);
        auto *check = fresh.findChild<QCheckBox *>(QStringLiteral("cliInvocationDirCheck"));
        QVERIFY(check);
        QVERIFY(!check->isChecked());
        QCOMPARE(fresh.buildCommand().cliWorkingDir, CliWorkingDir::Default);
        check->setChecked(true);
        QCOMPARE(fresh.buildCommand().cliWorkingDir, CliWorkingDir::Invocation);

        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Git");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("git status");
        existing.cliWorkingDir = CliWorkingDir::Invocation;
        CommandEditorDialog editing(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        auto *editCheck = editing.findChild<QCheckBox *>(QStringLiteral("cliInvocationDirCheck"));
        QVERIFY(editCheck);
        QVERIFY(editCheck->isChecked());
        QCOMPARE(editing.buildCommand().cliWorkingDir, CliWorkingDir::Invocation);
    }

    // Diretório de trabalho com 3 estados (herdar / próprio / nenhum): ida e
    // volta pelo formulário, e o texto só vale no modo "próprio".
    void workingDirFieldRoundTripsAllThreeModes()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        auto *field = dialog.findChild<WorkingDirField *>(QStringLiteral("workingDirField"));
        QVERIFY(field);
        QCOMPARE(dialog.buildCommand().workingDirMode, WorkingDirMode::Inherit); // default
        QVERIFY(dialog.buildCommand().workingDir.isEmpty());

        field->setValue(WorkingDirMode::Custom, QStringLiteral("  api/v2 "));
        QCOMPARE(dialog.buildCommand().workingDirMode, WorkingDirMode::Custom);
        QCOMPARE(dialog.buildCommand().workingDir, QStringLiteral("api/v2"));

        field->setValue(WorkingDirMode::None, QStringLiteral("ignorado"));
        QCOMPARE(dialog.buildCommand().workingDirMode, WorkingDirMode::None);
        QVERIFY(dialog.buildCommand().workingDir.isEmpty());
    }

    void existingCommandWorkingDirModeIsPrefilledOnEdit()
    {
        for (const WorkingDirMode mode : {WorkingDirMode::Inherit, WorkingDirMode::Custom, WorkingDirMode::None}) {
            Command existing;
            existing.id = QStringLiteral("c1");
            existing.name = QStringLiteral("X");
            existing.type = CommandType::Command;
            existing.command = QStringLiteral("ls");
            existing.workingDirMode = mode;
            existing.workingDir = mode == WorkingDirMode::Custom ? QStringLiteral("/srv/app") : QString();
            CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
            const Command back = dialog.buildCommand();
            QCOMPARE(back.workingDirMode, mode);
            QCOMPARE(back.workingDir, existing.workingDir);
        }
    }

    void folderWorkingDirFieldRoundTrips()
    {
        FolderEditorDialog fresh({}, nullptr);
        auto *field = fresh.findChild<WorkingDirField *>(QStringLiteral("workingDirField"));
        QVERIFY(field);
        QCOMPARE(fresh.buildFolder().workingDirMode, WorkingDirMode::Inherit);
        field->setValue(WorkingDirMode::Custom, QStringLiteral("/work/app"));
        QCOMPARE(fresh.buildFolder().workingDirMode, WorkingDirMode::Custom);
        QCOMPARE(fresh.buildFolder().workingDir, QStringLiteral("/work/app"));

        Folder existing;
        existing.id = QStringLiteral("f9");
        existing.name = QStringLiteral("Sem wd");
        existing.workingDirMode = WorkingDirMode::None; // "o pai tem, mas esta não quer"
        FolderEditorDialog editing({existing}, nullptr, &existing);
        QCOMPARE(editing.buildFolder().workingDirMode, WorkingDirMode::None);
    }

    // Idem para pastas: editar uma pasta oculta não a torna visível.
    void editingAHiddenFolderKeepsItHidden()
    {
        Folder existing;
        existing.id = QStringLiteral("f8");
        existing.name = QStringLiteral("Escondida");
        existing.hidden = true;
        FolderEditorDialog editing({existing}, nullptr, &existing);
        QVERIFY(editing.buildFolder().hidden);
        Folder visible = existing;
        visible.hidden = false;
        FolderEditorDialog editingVisible({visible}, nullptr, &visible);
        QVERIFY(!editingVisible.buildFolder().hidden);
    }

    // Mesmo contrato de cli_path, agora em FolderEditorDialog.
    void folderCliPathFieldRoundTripsThroughBuildFolder()
    {
        FolderEditorDialog dialog({}, nullptr);
        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        cliPathField->setText(QStringLiteral("zephyr"));
        QCOMPARE(dialog.buildFolder().cliPath, QStringLiteral("zephyr"));
    }

    // O campo "Documentação" saiu do editor: o padrão é o README (ou o primeiro documento) do diretório da pasta.
    void folderEditorHasNoDocumentationField()
    {
        FolderEditorDialog dialog({}, nullptr);
        QVERIFY(!dialog.findChild<QLineEdit *>(QStringLiteral("descriptionPathField")));
        QVERIFY(!dialog.findChild<QToolButton *>(QStringLiteral("descriptionPathBrowse")));
    }

    // Tab até "Cancelar" não pode passar o gradiente de ação primária pra ele (autoDefault tornava o botão focado :default,
    // deixando "Salvar" cinza): o primário continua default, com kaiRole="primary", com o foco em qualquer outro botão.
    void dialogPrimaryButtonStaysDefaultWhenFocusMoves()
    {
        QDialog dialog;
        auto *box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
        stripDialogButtonIcons(box);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QPushButton *ok = box->button(QDialogButtonBox::Ok);
        QPushButton *cancel = box->button(QDialogButtonBox::Cancel);

        cancel->setFocus(Qt::TabFocusReason);
        QApplication::processEvents();
        QVERIFY(ok->isDefault());
        QVERIFY(!cancel->isDefault());
        QCOMPARE(ok->property("kaiRole").toString(), QStringLiteral("primary"));
        QVERIFY(!cancel->property("kaiRole").isValid());
    }

    // Descrição de CLI da pasta (campo novo, aba "Interface CLI"): ida e
    // volta, pré-preenchida ao editar, e desabilitada sem caminho de CLI
    // (sem caminho a pasta nem aparece na listagem do terminal).
    void folderCliDescriptionRoundTripsAndNeedsACliPath()
    {
        Folder existing;
        existing.id = QStringLiteral("f_api");
        existing.name = QStringLiteral("API");
        existing.cliPath = QStringLiteral("api");
        existing.cliDescription = QStringLiteral("Comandos da API");
        FolderEditorDialog dialog({existing}, nullptr, &existing);

        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        auto *descriptionField = dialog.findChild<QLineEdit *>(QStringLiteral("cliDescriptionField"));
        QVERIFY(cliPathField);
        QVERIFY(descriptionField);
        QCOMPARE(descriptionField->text(), QStringLiteral("Comandos da API"));
        QVERIFY(descriptionField->isEnabled());

        descriptionField->setText(QStringLiteral("Pagamentos"));
        QCOMPARE(dialog.buildFolder().cliDescription, QStringLiteral("Pagamentos"));

        cliPathField->clear();
        QVERIFY(!descriptionField->isEnabled());
    }

    // Abas com LISTA por trás (Headers, Parâmetros...) ganham "(N)" no rótulo do nav quando N>0; sem itens, sem "(0)".
    void navItemShowsCountSuffixOnlyWhenNonEmpty()
    {
        Command existingHttp;
        existingHttp.id = QStringLiteral("c1");
        existingHttp.name = QStringLiteral("API");
        existingHttp.type = CommandType::Http;
        HttpConfig cfg;
        cfg.url = QStringLiteral("https://x/api");
        cfg.headers = {HttpEntry{QStringLiteral("Authorization"), QStringLiteral("Bearer x"), true, false},
                       HttpEntry{QStringLiteral("Accept"), QStringLiteral("application/json"), true, false}};
        existingHttp.httpConfig = cfg;

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existingHttp);
        auto *nav = dialog.findChild<SectionNav *>();
        QVERIFY(nav);

        bool foundHeaders = false;
        bool foundParams = false;
        for (int i = 0; i < nav->count(); ++i) {
            const QString text = nav->text(i);
            if (text.startsWith(QStringLiteral("Request"))) {
                foundHeaders = true;
                QCOMPARE(text, QStringLiteral("Request (2)"));
            }
            if (text.startsWith(QStringLiteral("Parameters"))) {
                foundParams = true;
                // Sem parâmetros neste comando: rótulo limpo, sem "(0)".
                QCOMPARE(text, QStringLiteral("Parameters"));
            }
        }
        QVERIFY2(foundHeaders, "Aba 'Request' não encontrada no nav");
        QVERIFY2(foundParams, "Aba 'Parameters' não encontrada no nav");
    }

    void existingFolderCliPathIsPrefilledOnEdit()
    {
        Folder existing;
        existing.id = QStringLiteral("f1");
        existing.name = QStringLiteral("Zaphyr");
        existing.cliPath = QStringLiteral("zephyr");

        FolderEditorDialog dialog({existing}, nullptr, &existing);
        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        QCOMPARE(cliPathField->text(), QStringLiteral("zephyr"));
    }

    // Aba "Configuração" (ex-"Configurações Avançadas"): sem popup, os campos são editados AO VIVO nos membros e
    // buildCommand() reflete qualquer mudança na hora.
    void configurationTabFlagsAndCliPathReflectLiveInBuildCommand()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);

        auto *backgroundField = dialog.findChild<QCheckBox *>(
            QStringLiteral("adv_command.field.background"));
        QVERIFY(backgroundField);
        backgroundField->setChecked(true);

        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        cliPathField->setText(QStringLiteral("api"));

        const Command built = dialog.buildCommand();
        QVERIFY(built.isBackground);
        QCOMPARE(built.cliPath, QStringLiteral("api"));
    }

    // HTTP: a aba "Configuração" mostra SÓ o card de CLI Path; o container com working dir/flags do Shell some inteiro.
    void configurationTabInHttpModeHidesShellOnlyContainer()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);

        auto *cliPathField = dialog.findChild<QLineEdit *>(QStringLiteral("cliPathField"));
        QVERIFY(cliPathField);
        QVERIFY2(!cliPathField->isHidden(), "CLI Path deveria continuar visível em HTTP também");

        // isHidden() só reflete o flag do PRÓPRIO widget, não de um ancestral: checa o container que recebe
        // setVisible() em setExecutionMode(), não um campo várias camadas abaixo.
        auto *shellConfigContainer = dialog.findChild<QWidget *>(QStringLiteral("shellConfigContainer"));
        QVERIFY(shellConfigContainer);
        QVERIFY2(!shellConfigContainer->isHidden(), "Flags de Shell deveriam estar visíveis em modo Shell");

        for (auto *b : dialog.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("HTTP")) {
                b->click();
                break;
            }
        }

        QVERIFY2(!cliPathField->isHidden(), "CLI Path deveria continuar visível em HTTP");
        QVERIFY2(shellConfigContainer->isHidden(),
            "Flags de Shell (ex: 'Executar em background') não deveriam aparecer em modo HTTP");
    }
    static QCheckBox *adv(CommandEditorDialog &dialog, const char *labelKey)
    {
        return dialog.findChild<QCheckBox *>(QStringLiteral("adv_") + QString::fromLatin1(labelKey));
    }

    static QComboBox *languageCombo(CommandEditorDialog &d)
    {
        return d.findChild<QComboBox *>(QStringLiteral("commandLanguageCombo"));
    }
    static QLineEdit *interpreterField(CommandEditorDialog &d)
    {
        return d.findChild<QLineEdit *>(QStringLiteral("commandInterpreterField"));
    }
    static void chooseLanguage(CommandEditorDialog &d, CommandLanguage language)
    {
        QComboBox *combo = languageCombo(d);
        const int idx = combo->findData(commandLanguageToString(language));
        QVERIFY(idx >= 0);
        combo->setCurrentIndex(idx);
    }

    void newCommandIsNativeAndHidesTheInterpreter()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        QVERIFY(languageCombo(dialog));
        QVERIFY(interpreterField(dialog));
        QCOMPARE(languageCombo(dialog)->count(), 4); // nativa, python, node, php
        QVERIFY(interpreterField(dialog)->parentWidget()->isHidden());
        QCOMPARE(dialog.buildCommand().language, CommandLanguage::Native);
        QVERIFY(dialog.buildCommand().interpreter.isEmpty());
    }

    void languageAndInterpreterAreSavedOnTheCommand()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        chooseLanguage(dialog, CommandLanguage::Python);
        QVERIFY(!interpreterField(dialog)->parentWidget()->isHidden());
        interpreterField(dialog)->setText(QStringLiteral("  uv run python "));
        const Command python = dialog.buildCommand();
        QCOMPARE(python.language, CommandLanguage::Python);
        QCOMPARE(python.interpreter, QStringLiteral("uv run python"));

        // Voltar a Nativa não deixa um interpretador órfão no comando.
        chooseLanguage(dialog, CommandLanguage::Native);
        QVERIFY(interpreterField(dialog)->parentWidget()->isHidden());
        const Command native = dialog.buildCommand();
        QCOMPARE(native.language, CommandLanguage::Native);
        QVERIFY(native.interpreter.isEmpty());
    }

    void existingPythonCommandIsLoadedBackIntoTheEditor()
    {
        Command node;
        node.id = QStringLiteral("n1");
        node.name = QStringLiteral("Node thing");
        node.type = CommandType::Command;
        node.command = QStringLiteral("console.log(1)");
        node.language = CommandLanguage::Node;
        node.interpreter = QStringLiteral("~/.nvm/node");
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &node);
        QCOMPARE(languageCombo(dialog)->currentData().toString(), QStringLiteral("node"));
        QCOMPARE(interpreterField(dialog)->text(), QStringLiteral("~/.nvm/node"));
        QVERIFY(!interpreterField(dialog)->parentWidget()->isHidden());
        const Command built = dialog.buildCommand();
        QCOMPARE(built.language, CommandLanguage::Node);
        QCOMPARE(built.interpreter, QStringLiteral("~/.nvm/node"));
        QCOMPARE(built.command, QStringLiteral("console.log(1)"));
    }

    // O campo mostra o interpretador GLOBAL como placeholder e explica que o
    // {{VAR}} não vale em código.
    void interpreterPlaceholderAndHintExplainTheLanguage()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        chooseLanguage(dialog, CommandLanguage::Python);
        QVERIFY(interpreterField(dialog)->placeholderText().contains(QStringLiteral("python")));
        auto *hint = dialog.findChild<QLabel *>(QStringLiteral("commandLanguageHint"));
        QVERIFY(hint);
        QVERIFY(!hint->isHidden());
        QVERIFY2(hint->text().contains(QStringLiteral("os.environ")), qPrintable(hint->text()));
        chooseLanguage(dialog, CommandLanguage::Node);
        QVERIFY2(hint->text().contains(QStringLiteral("process.env")), qPrintable(hint->text()));
        chooseLanguage(dialog, CommandLanguage::Php);
        QVERIFY2(hint->text().contains(QStringLiteral("getenv")), qPrintable(hint->text()));
        QVERIFY(interpreterField(dialog)->placeholderText().contains(QStringLiteral("php")));
        chooseLanguage(dialog, CommandLanguage::Native);
        QVERIFY(hint->isHidden());
    }

    void interpretedLanguagesAreSavedAndLoadedBack()
    {
        for (CommandLanguage language : {CommandLanguage::Python, CommandLanguage::Node, CommandLanguage::Php}) {
            CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
            chooseLanguage(dialog, language);
            const Command built = dialog.buildCommand();
            QCOMPARE(built.language, language);

            Command existing;
            existing.id = QStringLiteral("s1");
            existing.name = QStringLiteral("Code thing");
            existing.type = CommandType::Command;
            existing.command = QStringLiteral("echo 1");
            existing.language = language;
            CommandEditorDialog reopened(QStringLiteral("f1"), {}, {}, nullptr, &existing);
            QCOMPARE(languageCombo(reopened)->currentData().toString(), commandLanguageToString(language));
        }
    }

    // Python/Node não têm `export`: "Exportar variáveis" fica desabilitado (com o
    // motivo), é gravado como desligado, e voltar a Nativa o devolve.
    void exportVariablesIsUnavailableForCodeLanguages()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);
        QCheckBox *capture = adv(dialog, "command.field.capture_env");
        QVERIFY(capture);
        capture->setChecked(true);
        QVERIFY(capture->isEnabled());
        const QString normalTip = capture->toolTip();

        chooseLanguage(dialog, CommandLanguage::Python);
        QVERIFY(!capture->isEnabled());
        QVERIFY(capture->toolTip() != normalTip);
        QVERIFY(!dialog.buildCommand().captureEnv);

        chooseLanguage(dialog, CommandLanguage::Native);
        QVERIFY(capture->isEnabled());
        QCOMPARE(capture->toolTip(), normalTip);
        QVERIFY(dialog.buildCommand().captureEnv); // a escolha anterior não foi apagada
    }

    void kipTabExplainsWhatIsInjectedForEachLanguage()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        auto *hint = dialog.findChild<QLabel *>(QStringLiteral("kipModuleHint"));
        QVERIFY(hint);
        // Nativo (shell POSIX): a função `kip`.
        QVERIFY(!hint->isHidden());
        QVERIFY(hint->text().contains(QStringLiteral("kip recv")));
        chooseLanguage(dialog, CommandLanguage::Python);
        QVERIFY(hint->text().contains(QStringLiteral("import kip")));
        chooseLanguage(dialog, CommandLanguage::Node);
        QVERIFY(hint->text().contains(QStringLiteral("require('kip')")));
        chooseLanguage(dialog, CommandLanguage::Php);
        QVERIFY(hint->text().contains(QStringLiteral("STDIN")));
    }

    // KIP é coisa de comando SHELL: o editor só o oferece no shell e um comando HTTP
    // (mesmo vindo de um arquivo editado à mão com "kip": true) nunca sai KIP.
    void kipIsOnlyOfferedAndSavedForShellCommands()
    {
        {
            CommandEditorDialog shell(QStringLiteral("f1"), {}, {}, nullptr);
            QCheckBox *kip = adv(shell, "command_editor.kip");
            QVERIFY(kip);
            auto *container = shell.findChild<QWidget *>(QStringLiteral("shellConfigContainer"));
            QVERIFY(container);
            QVERIFY(!container->isHidden());          // comando novo é shell: o cartão KIP existe
            QVERIFY(kip->isEnabled());
        }
        Command http;
        http.id = QStringLiteral("c1");
        http.name = QStringLiteral("API");
        http.type = CommandType::Http;
        HttpConfig cfg;
        cfg.url = QStringLiteral("https://x/api");
        http.httpConfig = cfg;
        http.kip = true;                 // arquivo editado à mão
        http.kipOpenInWindow = true;
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &http);
        auto *container = dialog.findChild<QWidget *>(QStringLiteral("shellConfigContainer"));
        QVERIFY(container);
        QVERIFY2(container->isHidden(), "a configuração KIP não pode aparecer num comando HTTP");
        const Command built = dialog.buildCommand();
        QVERIFY(!built.kip);
        QVERIFY(!built.kipOpenInWindow);
    }

    // As coisas do KIP têm aba PRÓPRIA no editor (só shell) em vez de um cartão
    // espremido na aba Configuração.
    void kipHasItsOwnTabForShellCommandsOnly()
    {
        auto navRow = [](CommandEditorDialog &dialog, const QString &title) {
            auto *nav = dialog.findChild<SectionNav *>();
            for (int i = 0; nav && i < nav->count(); ++i) {
                if (nav->text(i) == title) return i;
            }
            return -1;
        };
        const QString kipTitle = kai::utils::tr(QStringLiteral("command.tab.kip"));

        CommandEditorDialog shell(QStringLiteral("f1"), {}, {}, nullptr);
        auto *nav = shell.findChild<SectionNav *>();
        const int row = navRow(shell, kipTitle);
        QVERIFY2(row >= 0, "falta a aba KIP no editor");
        QVERIFY(!nav->isRowHidden(row));
        // O cartão saiu da aba Configuração: a caixa "Interface KIP" mora na aba nova.
        QCheckBox *kip = adv(shell, "command_editor.kip");
        QVERIFY(kip);
        auto *configuration = shell.findChild<QWidget *>(QStringLiteral("shellConfigContainer"));
        QVERIFY(configuration);
        QVERIFY(!configuration->isAncestorOf(kip));
        QVERIFY(!configuration->isAncestorOf(adv(shell, "command_editor.kip_window")));
        nav->setCurrentRow(row);
        QVERIFY(kip->isVisibleTo(&shell));

        Command http;
        http.id = QStringLiteral("c1");
        http.name = QStringLiteral("API");
        http.type = CommandType::Http;
        HttpConfig cfg;
        cfg.url = QStringLiteral("https://x/api");
        http.httpConfig = cfg;
        CommandEditorDialog httpDialog(QStringLiteral("f1"), {}, {}, nullptr, &http);
        auto *httpNav = httpDialog.findChild<SectionNav *>();
        const int httpRow = navRow(httpDialog, kipTitle);
        QVERIFY(httpRow >= 0);
        QVERIFY2(httpNav->isRowHidden(httpRow), "a aba KIP não existe para comandos HTTP");
    }

    // Pipeline (spec 13): terceiro modo do editor. Os passos sobrevivem a abrir e salvar, a aba Passos aparece e as abas
    // de shell/HTTP somem.
    void pipelineCommandKeepsItsStepsAndShowsTheStepsTab()
    {
        auto navRow = [](CommandEditorDialog &dialog, const QString &title) {
            auto *nav = dialog.findChild<SectionNav *>();
            for (int i = 0; nav && i < nav->count(); ++i) {
                if (nav->text(i).startsWith(title)) return i;
            }
            return -1;
        };
        PipelineStep a;
        a.id = QStringLiteral("build");
        a.run = QStringLiteral("steps/build");
        a.check = QStringLiteral("steps/is-built");
        a.onFail = QStringLiteral("goto:deploy");
        PipelineStep b;
        b.id = QStringLiteral("deploy");
        b.run = QStringLiteral("steps/deploy");
        b.retry.times = 2;
        Command pipeline;
        pipeline.id = QStringLiteral("p1");
        pipeline.name = QStringLiteral("Ship");
        pipeline.type = CommandType::Pipeline;
        pipeline.pipelineSteps = pipelineStepsToJson({a, b});

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &pipeline);
        auto *nav = dialog.findChild<SectionNav *>();
        QVERIFY(nav);
        const int steps = navRow(dialog, kai::utils::tr(QStringLiteral("command.tab.steps")));
        QVERIFY2(steps >= 0, "falta a aba Passos");
        QVERIFY(!nav->isRowHidden(steps));
        QVERIFY(nav->isRowHidden(navRow(dialog, kai::utils::tr(QStringLiteral("command.tab.kip")))));
        QVERIFY(nav->isRowHidden(navRow(dialog, kai::utils::tr(QStringLiteral("command.tab.configuration")))));

        const Command built = dialog.buildCommand();
        QCOMPARE(built.type, CommandType::Pipeline);
        QCOMPARE(built.pipelineSteps, pipeline.pipelineSteps);
        QVERIFY(!built.kip);
        QVERIFY(built.cronExpression.isEmpty());

        CommandEditorDialog fresh(QStringLiteral("f1"), {}, {}, nullptr);
        QVERIFY(fresh.findChild<SectionNav *>()->isRowHidden(navRow(fresh, kai::utils::tr(QStringLiteral("command.tab.steps")))));
    }

    // O formulário de passo é o irmão do de parâmetros: valida inline e só liga o OK sem pendências.
    void pipelineStepDialogStartsCollapsedExceptTheBasics()
    {
        PipelineStep step;
        step.id = QStringLiteral("a");
        step.run = QStringLiteral("x");
        PipelineStepDialog dialog(step, {}, {});
        const auto cards = dialog.findChildren<CollapsibleSectionCard *>();
        QCOMPARE(cards.size(), 7);
        int open = 0;
        for (const auto *card : cards) {
            open += card->isExpanded() ? 1 : 0;
        }
        QCOMPARE(open, 2);

        step.when = {ExecutionCondition{}};
        step.onFail = QStringLiteral("continue");
        PipelineStepDialog filled(step, {}, {});
        int openFilled = 0;
        for (const auto *card : filled.findChildren<CollapsibleSectionCard *>()) {
            openFilled += card->isExpanded() ? 1 : 0;
        }
        QCOMPARE(openFilled, 4);
    }

    void pipelineStepDialogValidatesAndRoundTrips()
    {
        PipelineStep step;
        step.id = QStringLiteral("deploy");
        step.run = QStringLiteral("steps/deploy");
        step.check = QStringLiteral("steps/is-deployed");
        step.ask = QJsonArray{QJsonObject{{"name", "token"}, {"type", "secret"}}};
        step.params.insert(QStringLiteral("TOKEN"), QStringLiteral("{{ask.token}}"));
        step.onFail = QStringLiteral("goto:rollback");
        step.retry = {2, 1, true};
        step.waitUntil = {QStringLiteral("steps/health"), 60, 5};
        PipelineCapture cap;
        cap.name = QStringLiteral("ID");
        cap.from = QStringLiteral("json");
        cap.path = QStringLiteral("data.id");
        step.capture << cap;

        PipelineStepDialog dialog(step, {QStringLiteral("build")}, {QStringLiteral("rollback")});
        QVERIFY(dialog.isValid());
        if (const QByteArray shots = qgetenv("KAI_TEST_SCREENSHOT_DIR"); !shots.isEmpty()) {
            dialog.show();
            QTest::qWait(80);
            dialog.grab().save(QString::fromLocal8Bit(shots) + QStringLiteral("/pipeline-step-dialog.png"));
        }
        const PipelineStep back = dialog.result();
        QCOMPARE(back.id, step.id);
        QCOMPARE(back.run, step.run);
        QCOMPARE(back.check, step.check);
        QCOMPARE(back.ask, step.ask);
        QCOMPARE(back.params, step.params);
        QCOMPARE(back.onFail, step.onFail);
        QCOMPARE(back.retry.times, 2);
        QVERIFY(back.retry.reask);
        QCOMPARE(back.waitUntil.timeoutSec, 60);
        QCOMPARE(back.capture.first().path, QStringLiteral("data.id"));

        auto *ok = dialog.findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok);
        dialog.findChild<QLineEdit *>(QStringLiteral("stepRunField"))->setText(QString());
        QVERIFY(!dialog.isValid());
        QVERIFY(!ok->isEnabled());
        dialog.findChild<QLineEdit *>(QStringLiteral("stepRunField"))->setText(QStringLiteral("x"));
        dialog.findChild<QLineEdit *>(QStringLiteral("stepIdField"))->setText(QStringLiteral("build")); // duplicado
        QVERIFY(!dialog.isValid());
        dialog.findChild<QLineEdit *>(QStringLiteral("stepIdField"))->setText(QStringLiteral("Bad Id"));
        QVERIFY(!dialog.isValid());
        dialog.findChild<QLineEdit *>(QStringLiteral("stepIdField"))->setText(QStringLiteral("deploy2"));
        QVERIFY(dialog.isValid());
        QVERIFY(ok->isEnabled());
    }

    void stepRowsEditorKeepsUnknownKeysAndListsAnswerNames()
    {
        StepRowsEditor ask(StepRowsEditor::Kind::Ask);
        ask.setAskFields(QJsonArray{QJsonObject{{"name", "token"}, {"type", "secret"}, {"group", "auth"}}});
        QCOMPARE(ask.names(), QStringList{QStringLiteral("token")});
        QCOMPARE(ask.askFields().first().toObject().value(QStringLiteral("group")).toString(), QStringLiteral("auth"));
        StepRowsEditor params(StepRowsEditor::Kind::Params);
        params.setParams({{QStringLiteral("TOKEN"), QStringLiteral("{{ask.token}}")}});
        QCOMPARE(params.params().value(QStringLiteral("TOKEN")), QStringLiteral("{{ask.token}}"));
    }

    void stepRunPickerSearchesByAnyPartOfTheName()
    {
        PipelineStep step;
        step.id = QStringLiteral("a");
        PipelineStepDialog dialog(step, {}, {}, {QStringLiteral("Demos/Pipeline/steps/Say hi")});
        auto *run = dialog.findChild<QLineEdit *>(QStringLiteral("stepRunField"));
        QVERIFY(run);
        auto *combo = qobject_cast<QComboBox *>(run->parentWidget());
        QVERIFY(combo && combo->completer());
        QCOMPARE(combo->completer()->filterMode(), Qt::MatchContains);
    }

    void pipelineStepsCanBeReorderedByDragging()
    {
        PipelineStepsEditorWidget editor;
        PipelineStep a, b, c;
        a.id = QStringLiteral("a"); a.run = QStringLiteral("A");
        b.id = QStringLiteral("b"); b.run = QStringLiteral("B");
        c.id = QStringLiteral("c"); c.run = QStringLiteral("C");
        editor.setSteps({a, b, c});
        auto *table = editor.findChild<DraggableTableWidget *>();
        QVERIFY(table);
        emit table->rowMoved(0, 3); // a vai para o fim
        QCOMPARE(editor.steps().at(0).id, QStringLiteral("b"));
        QCOMPARE(editor.steps().at(2).id, QStringLiteral("a"));
        emit table->rowMoved(2, 0); // a volta ao topo
        QCOMPARE(editor.steps().at(0).id, QStringLiteral("a"));
    }

    void kipTabListsRememberedAnswersAndCanForgetThem()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Wizard");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("wizard --kip");
        existing.kip = true;
        existing.kipLastValues.insert(QStringLiteral("env/target"), QStringLiteral("prod"));
        existing.kipLastValues.insert(QStringLiteral("opts/flags"), QJsonObject{{"force", true}});
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        auto *label = dialog.findChild<QLabel *>(QStringLiteral("kipRememberedLabel"));
        auto *forget = dialog.findChild<QPushButton *>(QStringLiteral("kipForgetButton"));
        QVERIFY(label && forget);
        QVERIFY(label->text().contains(QStringLiteral("2")));
        QVERIFY(forget->isEnabled());
        QCOMPARE(dialog.buildCommand().kipLastValues.size(), 2); // editar não perde as respostas

        forget->click();
        QVERIFY(!forget->isEnabled());
        QVERIFY(dialog.buildCommand().kipLastValues.isEmpty());
        QCOMPARE(label->text(), kai::utils::tr(QStringLiteral("command_editor.kip.remembered.none")));
    }

    void kipTabShortcutOpensTheExportableVariablesTab()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        auto *nav = dialog.findChild<SectionNav *>();
        auto *go = dialog.findChild<QPushButton *>(QStringLiteral("kipGoToVariablesButton"));
        QVERIFY(go);
        go->click();
        QCOMPARE(nav->text(nav->currentRow()), kai::utils::tr(QStringLiteral("command.tab.exportable_vars")));
    }

    void kipCheckboxAndOwnWindowAreSavedOnTheCommand()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);
        QCheckBox *kip = adv(dialog, "command_editor.kip");
        QCheckBox *window = adv(dialog, "command_editor.kip_window");
        QVERIFY(kip && window);
        // Janela própria só faz sentido com KIP ligado.
        QVERIFY(!window->isEnabled());
        QVERIFY(!dialog.buildCommand().kip);

        kip->setChecked(true);
        QVERIFY(window->isEnabled());
        window->setChecked(true);
        const Command built = dialog.buildCommand();
        QVERIFY(built.kip);
        QVERIFY(built.kipOpenInWindow);

        // Desligando o KIP, a janela própria não vaza para o comando salvo.
        kip->setChecked(false);
        const Command off = dialog.buildCommand();
        QVERIFY(!off.kip);
        QVERIFY(!off.kipOpenInWindow);
    }

    void kipAutoCloseIsSavedLoadedAndOnlyEnabledWithKip()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        QCheckBox *autoClose = adv(dialog, "command_editor.kip_auto_close");
        auto *delay = dialog.findChild<QSpinBox *>(QStringLiteral("kipAutoCloseDelay"));
        QVERIFY(autoClose && delay);
        QVERIFY(!autoClose->isEnabled());                   // sem KIP não tem o que fechar
        adv(dialog, "command_editor.kip")->setChecked(true);
        QVERIFY(autoClose->isEnabled());
        QVERIFY(!delay->isEnabled());                       // o atraso só vale marcado
        autoClose->setChecked(true);
        QVERIFY(delay->isEnabled());
        delay->setValue(5);
        const Command saved = dialog.buildCommand();
        QVERIFY(saved.kipAutoCloseWindow);
        QCOMPARE(saved.kipAutoCloseDelaySec, 5);

        CommandEditorDialog reopened(QStringLiteral("f1"), {}, {}, nullptr, &saved);
        QVERIFY(adv(reopened, "command_editor.kip_auto_close")->isChecked());
        QCOMPARE(reopened.findChild<QSpinBox *>(QStringLiteral("kipAutoCloseDelay"))->value(), 5);

        // Desligar o KIP antes de salvar não deixa o auto-fechar para trás.
        adv(dialog, "command_editor.kip")->setChecked(false);
        QVERIFY(!dialog.buildCommand().kipAutoCloseWindow);
    }

    void kipDisablesTheFeaturesThatCompeteForStdio()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);
        const QVector<const char *> excluded = {
            "command.field.background", "command_editor.interactive_terminal", "command_editor.formatted_output",
            "command.field.capture_env", "command_editor.open_last_link",
            "command.field.autorun", "command.field.cron_notify_on_run"};
        for (const char *key : excluded) {
            QVERIFY2(adv(dialog, key), key);
            QVERIFY2(adv(dialog, key)->isEnabled(), key);
        }
        auto *cron = dialog.findChild<QLineEdit *>(QString());
        Q_UNUSED(cron);

        adv(dialog, "command_editor.kip")->setChecked(true);
        for (const char *key : excluded) {
            QVERIFY2(!adv(dialog, key)->isEnabled(), key);
            QVERIFY2(!adv(dialog, key)->toolTip().isEmpty(), key); // diz POR QUÊ
        }
        // "Ignorar código de saída" e "ocultar ao executar" continuam valendo.
        QVERIFY(adv(dialog, "command_editor.ignore_exit_code")->isEnabled());
        QVERIFY(adv(dialog, "command_editor.hide_on_run")->isEnabled());

        // Desligar devolve tudo (e o tooltip original de cada controle).
        adv(dialog, "command_editor.kip")->setChecked(false);
        for (const char *key : excluded) {
            QVERIFY2(adv(dialog, key)->isEnabled(), key);
        }
        QVERIFY(adv(dialog, "command_editor.interactive_terminal")->toolTip()
                == kai::utils::tr(QStringLiteral("command_editor.interactive_terminal.tip")));
    }

    void savingWithKipOnStoresTheCompetingFeaturesAsOff()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.folderId = QStringLiteral("f1");
        existing.name = QStringLiteral("Wizard");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("wizard --kip");
        existing.interactiveTerminal = true;
        existing.formattedOutput = true;
        existing.openLastLink = true;
        existing.isBackground = true;
        existing.captureEnv = true;
        existing.autoRun = true;
        existing.autoRunDelaySec = 5;
        existing.cronExpression = QStringLiteral("* * * * *");
        OutputResponder responder;
        responder.name = QStringLiteral("yes");
        responder.pattern = QStringLiteral("\\?");
        responder.response = QStringLiteral("y");
        existing.responders << responder;
        existing.kip = true;

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        const Command built = dialog.buildCommand();
        QVERIFY(built.kip);
        QVERIFY(!built.interactiveTerminal);
        QVERIFY(!built.formattedOutput);
        QVERIFY(!built.openLastLink);
        QVERIFY(!built.isBackground);
        QVERIFY(!built.captureEnv);
        QVERIFY(!built.autoRun);
        QCOMPARE(built.autoRunDelaySec, 0);
        QVERIFY(built.cronExpression.isEmpty());
        QVERIFY(built.responders.isEmpty());
    }

    void kipKeepsTheDeclaredExportableVariablesEditable()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.folderId = QStringLiteral("f1");
        existing.name = QStringLiteral("Login");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("login --kip");
        existing.kip = true;
        existing.declaredEnvVars << DeclaredEnvVar{QStringLiteral("TOKEN")};

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        // A aba segue disponível no nav (o título ganha "(N)" com itens).
        auto *nav = dialog.findChild<SectionNav *>();
        QVERIFY(nav);
        bool tabAvailable = false;
        for (int i = 0; i < nav->count(); ++i) {
            if (nav->text(i).startsWith(kai::utils::tr(QStringLiteral("command.tab.exportable_vars")))) {
                tabAvailable = !nav->isRowHidden(i);
            }
        }
        QVERIFY(tabAvailable);
        const Command built = dialog.buildCommand();
        QCOMPARE(built.declaredEnvVars.size(), 1);
        QCOMPARE(built.declaredEnvVars.first().name, QStringLiteral("TOKEN"));
        QVERIFY(built.kip);
    }

    void editingKeepsTheRememberedKipAnswers()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.folderId = QStringLiteral("f1");
        existing.name = QStringLiteral("Wizard");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("wizard --kip");
        existing.kip = true;
        existing.kipLastValues.insert(QStringLiteral("env/target"), QStringLiteral("prod"));
        existing.kipLastValues.insert(QStringLiteral("opts/flags"), QJsonObject{{"force", true}});

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        QCOMPARE(dialog.buildCommand().kipLastValues, existing.kipLastValues);
    }

    void loadingAnExistingKipCommandChecksTheBoxesAndAppliesExclusions()
    {
        Command existing;
        existing.id = QStringLiteral("c1");
        existing.folderId = QStringLiteral("f1");
        existing.name = QStringLiteral("Wizard");
        existing.type = CommandType::Command;
        existing.command = QStringLiteral("wizard --kip");
        existing.kip = true;
        existing.kipOpenInWindow = true;

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        selectConfigurationTab(dialog);
        QVERIFY(adv(dialog, "command_editor.kip")->isChecked());
        QVERIFY(adv(dialog, "command_editor.kip_window")->isChecked());
        QVERIFY(!adv(dialog, "command_editor.interactive_terminal")->isEnabled());
    }

    void httpCommandsNeverCarryKip()
    {
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        selectConfigurationTab(dialog);
        adv(dialog, "command_editor.kip")->setChecked(true);
        for (auto *b : dialog.findChildren<QPushButton *>()) {
            if (b->text() == QStringLiteral("HTTP")) {
                b->click();
                break;
            }
        }
        const Command built = dialog.buildCommand();
        QCOMPARE(built.type, CommandType::Http);
        QVERIFY(!built.kip);
        QVERIFY(!built.kipOpenInWindow);
    }

    // Ao abrir, o campo de comando nascia estreito e o combo "Linguagem" colado ao rótulo: com a moldura própria (redimensiona
    // no primeiro Show) um adjustSize() na página não era desfeito pelo QStackedLayout.
    void commandFieldFillsCardWidthOnFirstShow()
    {
        installDialogFrames();
        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog));
        QTest::qWait(50);

        InlineCodeField *field = nullptr;
        for (auto *candidate : dialog.findChildren<InlineCodeField *>(QStringLiteral("inlineCodeField"))) {
            if (candidate->isVisible()) {
                field = candidate;
                break;
            }
        }
        QVERIFY(field);
        auto *stack = dialog.findChild<QStackedWidget *>(QStringLiteral("execModeStack"));
        QVERIFY(stack);
        QVERIFY2(stack->currentWidget()->width() >= stack->width() - 2,
                 qPrintable(QStringLiteral("página %1px, pilha %2px")
                                .arg(stack->currentWidget()->width()).arg(stack->width())));
        QVERIFY2(field->width() >= stack->width() - 8,
                 qPrintable(QStringLiteral("campo %1px, pilha %2px")
                                .arg(field->width()).arg(stack->width())));
    }

    static HttpEntry httpRow(const QString &name, const QString &value, bool enabled = true, bool file = false)
    {
        return HttpEntry{name, value, enabled, file};
    }

    void httpFormRoundTripsTheWholeRequestConfiguration()
    {
        HttpConfig cfg;
        cfg.setMethodName(QStringLiteral("PROPFIND"));
        cfg.url = QStringLiteral("https://x/{{ID}}");
        cfg.headers = {httpRow(QStringLiteral("A"), QStringLiteral("1")), httpRow(QStringLiteral("B"), QStringLiteral("2"), false)};
        cfg.queryParams = {httpRow(QStringLiteral("page"), QStringLiteral("3"))};
        cfg.auth.type = HttpAuthType::ApiKey;
        cfg.auth.keyName = QStringLiteral("X-Key");
        cfg.auth.keyValue = QStringLiteral("{{K}}");
        cfg.auth.keyInQuery = true;
        cfg.bodyType = HttpBodyType::Multipart;
        cfg.formFields = {httpRow(QStringLiteral("t"), QStringLiteral("v")), httpRow(QStringLiteral("doc"), QStringLiteral("/tmp/a"), true, true)};
        cfg.options.followRedirects = false;
        cfg.options.verifyTls = false;
        cfg.options.proxy = QStringLiteral("none");
        cfg.options.timeoutSec = 33;
        cfg.responseFile = QStringLiteral("/tmp/out.bin");
        ExecutionCondition assertion;
        assertion.left = QStringLiteral("{{RESPONSE_STATUS}}");
        assertion.op = QStringLiteral("eq");
        assertion.right = QStringLiteral("200");
        cfg.assertions = {assertion};

        Command existing;
        existing.id = QStringLiteral("c1");
        existing.name = QStringLiteral("Req");
        existing.folderId = QStringLiteral("f1");
        existing.type = CommandType::Http;
        existing.httpConfig = cfg;

        CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
        const HttpConfig back = *dialog.buildCommand().httpConfig;
        QCOMPARE(back.methodName(), QStringLiteral("PROPFIND"));
        QCOMPARE(back.url, cfg.url);
        QCOMPARE(back.headers, cfg.headers);
        QCOMPARE(back.queryParams, cfg.queryParams);
        QCOMPARE(back.auth.type, HttpAuthType::ApiKey);
        QCOMPARE(back.auth.keyName, QStringLiteral("X-Key"));
        QVERIFY(back.auth.keyInQuery);
        QCOMPARE(back.bodyType, HttpBodyType::Multipart);
        QCOMPARE(back.formFields, cfg.formFields);
        QCOMPARE(back.options.followRedirects.value_or(true), false);
        QCOMPARE(back.options.verifyTls.value_or(true), false);
        QCOMPARE(back.options.proxy.value_or(QString()), QStringLiteral("none"));
        QCOMPARE(back.options.timeoutSec.value_or(0), 33);
        QVERIFY(!back.options.maxRedirects.has_value());
        QCOMPARE(back.responseFile, cfg.responseFile);
        QCOMPARE(back.assertions.size(), 1);
        QCOMPARE(back.assertions.first().right, QStringLiteral("200"));
    }

    void rawAndJsonBodiesKeepTheirTextAndType()
    {
        for (const HttpBodyType type : {HttpBodyType::Raw, HttpBodyType::Json, HttpBodyType::Xml, HttpBodyType::GraphQl}) {
            HttpConfig cfg;
            cfg.url = QStringLiteral("https://x");
            cfg.bodyType = type;
            cfg.body = QStringLiteral("body-text");
            cfg.graphqlVariables = QStringLiteral("{\"a\": 1}");
            Command existing;
            existing.id = QStringLiteral("c1");
            existing.name = QStringLiteral("Req");
            existing.folderId = QStringLiteral("f1");
            existing.type = CommandType::Http;
            existing.httpConfig = cfg;
            CommandEditorDialog dialog(QStringLiteral("f1"), {}, {}, nullptr, &existing);
            const HttpConfig back = *dialog.buildCommand().httpConfig;
            QCOMPARE(back.bodyType, type);
            QCOMPARE(back.body, cfg.body);
            QCOMPARE(back.graphqlVariables, cfg.graphqlVariables);
        }
    }

    // Headers das pastas aparecem numa lista própria; desmarcar um grava uma linha desligada no comando, e reabrir
    // o comando mostra o herdado desmarcado (sem uma linha própria sobrando).
    void inheritedHeadersCanBeTurnedOffPerCommand()
    {
        Folder root;
        root.id = QStringLiteral("r");
        root.name = QStringLiteral("Root");
        root.httpDefaults.headers = {httpRow(QStringLiteral("Accept"), QStringLiteral("*/*")),
                                     httpRow(QStringLiteral("X-Trace"), QStringLiteral("on"))};
        root.httpDefaults.auth.type = HttpAuthType::Bearer;
        Folder child;
        child.id = QStringLiteral("c");
        child.name = QStringLiteral("Child");
        child.parentId.emplace(QStringLiteral("r"));

        Command fresh;
        fresh.id = QStringLiteral("cmd");
        fresh.name = QStringLiteral("Req");
        fresh.folderId = QStringLiteral("c");
        fresh.type = CommandType::Http;
        HttpConfig cfg;
        cfg.url = QStringLiteral("https://x");
        fresh.httpConfig = cfg;

        {
            CommandEditorDialog dialog(QStringLiteral("c"), {}, {root, child}, nullptr, &fresh);
            auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("inheritedHeadersTable"));
            QVERIFY(table);
            QCOMPARE(table->rowCount(), 2);
            QCOMPARE(table->item(0, 2)->text(), QStringLiteral("Root"));
            // Nada desmarcado: o comando não ganha linhas.
            QVERIFY(dialog.buildCommand().httpConfig->headers.isEmpty());

            for (int row = 0; row < table->rowCount(); ++row) {
                if (table->item(row, 1)->text() == QStringLiteral("X-Trace")) {
                    table->cellWidget(row, 0)->findChild<QCheckBox *>()->setChecked(false);
                }
            }
            const HttpConfig saved = *dialog.buildCommand().httpConfig;
            QCOMPARE(saved.headers.size(), 1);
            QCOMPARE(saved.headers.first().name, QStringLiteral("X-Trace"));
            QVERIFY(!saved.headers.first().enabled);
            fresh.httpConfig = saved;
        }

        CommandEditorDialog reopened(QStringLiteral("c"), {}, {root, child}, nullptr, &fresh);
        auto *table = reopened.findChild<QTableWidget *>(QStringLiteral("inheritedHeadersTable"));
        QVERIFY(table);
        for (int row = 0; row < table->rowCount(); ++row) {
            const bool checked = table->cellWidget(row, 0)->findChild<QCheckBox *>()->isChecked();
            QCOMPARE(checked, table->item(row, 1)->text() != QStringLiteral("X-Trace"));
        }
        // E o comando continua com uma única linha desligada, não duas.
        QCOMPARE(reopened.buildCommand().httpConfig->headers.size(), 1);
    }

    void folderEditorKeepsTheHttpDefaults()
    {
        Folder existing;
        existing.id = QStringLiteral("f1");
        existing.name = QStringLiteral("Api");
        existing.httpDefaults.headers = {httpRow(QStringLiteral("Accept"), QStringLiteral("*/*")),
                                         httpRow(QStringLiteral("X-Off"), QString(), false)};
        existing.httpDefaults.auth.type = HttpAuthType::Basic;
        existing.httpDefaults.auth.username = QStringLiteral("u");
        existing.httpDefaults.auth.password = QStringLiteral("{{P}}");
        existing.httpDefaults.options.timeoutSec = 12;
        existing.httpDefaults.options.useCookies = false;

        FolderEditorDialog dialog({existing}, nullptr, &existing);
        const HttpDefaults back = dialog.buildFolder().httpDefaults;
        QCOMPARE(back.headers, existing.httpDefaults.headers);
        QCOMPARE(back.auth.type, HttpAuthType::Basic);
        QCOMPARE(back.auth.username, QStringLiteral("u"));
        QCOMPARE(back.auth.password, QStringLiteral("{{P}}"));
        QCOMPARE(back.options.timeoutSec.value_or(0), 12);
        QCOMPARE(back.options.useCookies.value_or(true), false);

        // Sem nada definido a pasta não ganha a chave.
        Folder plain;
        plain.id = QStringLiteral("f2");
        plain.name = QStringLiteral("Plain");
        FolderEditorDialog plainDialog({plain}, nullptr, &plain);
        QVERIFY(plainDialog.buildFolder().httpDefaults.isEmpty());
    }
};

QTEST_MAIN(TestCommandEditorDialog)
#include "test_command_editor_dialog.moc"
