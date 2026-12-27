#include "ui/features/settings/theme-creator-dialog.h"
#include "ui/features/settings/theme-picker.h"
#include "utils/theme-manager.h"
#include <QTest>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
#include <QComboBox>
#include <QSpinBox>

#include "ui/features/settings/settings-dialog.h"
#include "core/config-manager.h"

using namespace kai::ui;

// Importar tema por arquivo copia o tema para a pasta de temas. Chama SettingsDialog::importThemeFromPath()
// direto (um QFileDialog real não automatiza em offscreen), a mesma lógica do botão "Importar tema...".
class TestSettingsThemeImport : public QObject {
    Q_OBJECT

private slots:
    void importCopiesFileIntoThemesDirAndUpdatesCombo()
    {
        QTemporaryDir themesDir;
        QVERIFY(themesDir.isValid());
        QTemporaryDir sourceDir;
        QVERIFY(sourceDir.isValid());

        // Tema "base" já instalado + o arquivo a importar (fora da pasta de temas, como um download).
        const QString existingThemePath = QDir(themesDir.path()).filePath(QStringLiteral("dracula.json"));
        QFile existingTheme(existingThemePath);
        QVERIFY(existingTheme.open(QIODevice::WriteOnly));
        existingTheme.write("{\"schema_version\":1}");
        existingTheme.close();

        const QString sourcePath = QDir(sourceDir.path()).filePath(QStringLiteral("my-custom-theme.json"));
        QFile sourceFile(sourcePath);
        QVERIFY(sourceFile.open(QIODevice::WriteOnly));
        sourceFile.write("{\"schema_version\":1,\"name\":\"My Custom Theme\"}");
        sourceFile.close();

        kai::core::SettingsData settings;
        settings.activeTheme = QStringLiteral("dracula");
        kai::core::CommandsData commandsData;
        QVector<kai::core::Collection> collections;
        SettingsDialog dialog(settings, {QStringLiteral("dracula")}, themesDir.path(),
            commandsData, collections, [] {}, [] {});

        const QString imported = dialog.importThemeFromPath(sourcePath, /*overwriteExisting=*/false);
        QCOMPARE(imported, QStringLiteral("my-custom-theme"));

        QVERIFY(QFile::exists(QDir(themesDir.path()).filePath(QStringLiteral("my-custom-theme.json"))));

        auto *picker = dialog.findChild<kai::ui::ThemePicker *>();
        QVERIFY(picker);
        QCOMPARE(picker->currentTheme(), QStringLiteral("my-custom-theme"));
    }

    // Criar tema: grava o arquivo com as cores escolhidas; nome já usado ou inválido é recusado.
    void theCreatorWritesANewThemeAndRefusesTakenNames()
    {
        QTemporaryDir dir;
        QFile base(dir.filePath(QStringLiteral("base.json")));
        QVERIFY(base.open(QIODevice::WriteOnly));
        base.write("{\"name\":\"base\",\"schema_version\":8,\"variables\":{\"bg\":\"#101010\",\"fg\":\"#eeeeee\","
                   "\"surface\":\"#222222\"},\"components\":{}}");
        base.close();

        for (const QString &taken : {QStringLiteral("base"), QStringLiteral("../x"), QString()}) {
            kai::ui::ThemeCreatorDialog refused(dir.path(), QStringLiteral("base"));
            refused.setThemeName(taken);
            refused.accept();
            QVERIFY(refused.createdTheme().isEmpty());
        }

        kai::ui::ThemeCreatorDialog dialog(dir.path(), QStringLiteral("base"));
        dialog.setThemeName(QStringLiteral("Meu tema"));
        auto colors = dialog.colors();
        colors.ansi[1] = QColor(QStringLiteral("#ff0011"));
        dialog.setColors(colors);
        dialog.accept();
        QCOMPARE(dialog.createdTheme(), QStringLiteral("Meu tema"));
        const auto path = dir.filePath(QStringLiteral("Meu tema.json"));
        auto variables = kai::utils::ThemeManager::readVariables(path);
        QCOMPARE(variables.value(QStringLiteral("ansi_red")), QStringLiteral("#ff0011"));
        QCOMPARE(variables.value(QStringLiteral("surface")), QStringLiteral("#222222")); // só o terminal mudou

        kai::ui::ThemeCreatorDialog recolored(dir.path(), QStringLiteral("base"));
        recolored.setThemeName(QStringLiteral("claro"));
        colors = recolored.colors();
        colors.background = QColor(QStringLiteral("#ffffff"));
        colors.foreground = QColor(QStringLiteral("#000000"));
        recolored.setColors(colors);
        recolored.accept();
        variables = kai::utils::ThemeManager::readVariables(dir.filePath(QStringLiteral("claro.json")));
        QVERIFY(QColor(variables.value(QStringLiteral("surface"))).lightness() > 200); // o app acompanha
    }

    // Saída preta num tema de app claro/escuro: mudar o texto não pode derivar o app inteiro do preto da saída.
    void theOutputColorDoesNotDriveTheRestOfTheApp()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        QFile base(dir.filePath(QStringLiteral("base.json")));
        QVERIFY(base.open(QIODevice::WriteOnly));
        base.write("{\"name\":\"base\",\"variables\":{\"bg\":\"#808080\",\"fg\":\"#ffffff\",\"terminal_bg\":\"#000000\"}}");
        base.close();

        kai::ui::ThemeCreatorDialog dialog(dir.path(), QStringLiteral("base"));
        dialog.setThemeName(QStringLiteral("novo"));
        auto colors = dialog.colors();
        colors.foreground = QColor(QStringLiteral("#eeeeee"));
        dialog.setColors(colors);
        dialog.accept();
        const auto variables = kai::utils::ThemeManager::readVariables(dir.filePath(QStringLiteral("novo.json")));
        QCOMPARE(variables.value(QStringLiteral("bg")), QStringLiteral("#808080"));
        QCOMPARE(variables.value(QStringLiteral("terminal_bg")), QStringLiteral("#000000"));
    }

    void importFailsSilentlyWhenSourceDoesNotExist()
    {
        QTemporaryDir themesDir;
        QVERIFY(themesDir.isValid());

        kai::core::SettingsData settings;
        kai::core::CommandsData commandsData;
        QVector<kai::core::Collection> collections;
        SettingsDialog dialog(settings, {}, themesDir.path(), commandsData, collections, [] {}, [] {});

        const QString imported = dialog.importThemeFromPath(QStringLiteral("/tmp/does-not-exist-kai-test.json"), true);
        QVERIFY(imported.isEmpty());
    }

    void importWithoutOverwriteFlagRefusesCollision()
    {
        QTemporaryDir themesDir;
        QVERIFY(themesDir.isValid());
        QTemporaryDir sourceDir;
        QVERIFY(sourceDir.isValid());

        const QString destPath = QDir(themesDir.path()).filePath(QStringLiteral("clash.json"));
        QFile existing(destPath);
        QVERIFY(existing.open(QIODevice::WriteOnly));
        existing.write("{\"schema_version\":1}");
        existing.close();

        const QString sourcePath = QDir(sourceDir.path()).filePath(QStringLiteral("clash.json"));
        QFile source(sourcePath);
        QVERIFY(source.open(QIODevice::WriteOnly));
        source.write("{\"schema_version\":2}");
        source.close();

        kai::core::SettingsData settings;
        kai::core::CommandsData commandsData;
        QVector<kai::core::Collection> collections;
        SettingsDialog dialog(settings, {}, themesDir.path(), commandsData, collections, [] {}, [] {});

        // Sem overwriteExisting=true, uma colisão de nome não mexe no arquivo instalado.
        const QString imported = dialog.importThemeFromPath(sourcePath, false);
        QVERIFY(imported.isEmpty());

        QFile destFile(destPath);
        QVERIFY(destFile.open(QIODevice::ReadOnly));
        QCOMPARE(destFile.readAll(), QByteArray("{\"schema_version\":1}"));
    }

    // Regressão: buildSettings() construía um core::SettingsData novo e não preservava outputLineNumbers/outputWrap/
    // outputTimestamps/outputAutoScroll/outputCompact/outputFontSize (editados só no menu do painel de Saída), então
    // salvar qualquer mudança nesta tela os zerava.
    void buildSettingsPreservesOutputViewOptionsNotEditedHere()
    {
        QTemporaryDir themesDir;
        QVERIFY(themesDir.isValid());

        kai::core::SettingsData settings;
        settings.outputLineNumbers = true;
        settings.outputWrap = true;
        settings.outputTimestamps = true;
        settings.outputAutoScroll = false;
        settings.outputCompact = true;
        settings.outputFontSize = 14;
        kai::core::CommandsData commandsData;
        QVector<kai::core::Collection> collections;
        SettingsDialog dialog(settings, {}, themesDir.path(), commandsData, collections, [] {}, [] {});

        const kai::core::SettingsData rebuilt = dialog.buildSettings();
        QCOMPARE(rebuilt.outputLineNumbers, true);
        QCOMPARE(rebuilt.outputWrap, true);
        QCOMPARE(rebuilt.outputTimestamps, true);
        QCOMPARE(rebuilt.outputAutoScroll, false);
        QCOMPARE(rebuilt.outputCompact, true);
        QCOMPARE(rebuilt.outputFontSize, 14);
    }

    // Tamanho máximo do log configurável (padrão 1 MB).
    void buildSettingsReadsMaxLogSizeFromField()
    {
        QTemporaryDir themesDir;
        QVERIFY(themesDir.isValid());

        kai::core::SettingsData settings;
        QCOMPARE(settings.outputMaxLogSizeKb, 1024);

        kai::core::CommandsData commandsData;
        QVector<kai::core::Collection> collections;
        SettingsDialog dialog(settings, {}, themesDir.path(), commandsData, collections, [] {}, [] {});

        dialog.ensurePage(QStringLiteral("processes"));
        // Vários QSpinBox no diálogo: localiza pelo range (64..65536 KB) para não depender de um objectName interno.
        QSpinBox *maxLogField = nullptr;
        for (QSpinBox *sb : dialog.findChildren<QSpinBox *>()) {
            if (sb->minimum() == 64 && sb->maximum() == 64 * 1024) { maxLogField = sb; break; }
        }
        QVERIFY(maxLogField != nullptr);
        QCOMPARE(maxLogField->value(), 1024);

        maxLogField->setValue(4096);
        const kai::core::SettingsData rebuilt = dialog.buildSettings();
        QCOMPARE(rebuilt.outputMaxLogSizeKb, 4096);
    }
};

QTEST_MAIN(TestSettingsThemeImport)
#include "test_settings_theme_import.moc"
