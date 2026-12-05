#pragma once

#include <QJsonObject>
#include <QMap>
#include <QString>

namespace kai::core {

// Preferências da captura de tela (settings.json, objeto "screenshot"). Pessoais: nunca vão para o YAML de projeto;
// o export de configurações as leva sem `saveDir`.
struct ScreenshotSettings {
    bool enabled = true;
    QString defaultMode = QStringLiteral("current"); // "current" | "all"
    int delaySec = 0;
    bool hideKaiWindows = false;
    // Atalhos globais por id ("gui", "gui_current", "gui_all", "screen", "full", "ocr"). Nenhum vem ligado.
    QMap<QString, QString> hotkeys;

    QString saveDir; // vazio = perguntar no primeiro salvar
    QString filenamePattern = QStringLiteral("screenshot-%Y-%m-%d_%H-%M-%S");
    QString format = QStringLiteral("png"); // "png" | "jpg"
    int jpgQuality = 90;

    QString primaryAction = QStringLiteral("save"); // "copy" | "save" | "copy_and_save" | "ask"
    bool copyPathAfterSave = false;
    bool notify = true;
    int historySize = 20;

    bool useThemeColor = true;
    QString color = QStringLiteral("#e5484d");
    int thickness = 3;

    bool showHints = true;
    bool showMagnifier = true;
    bool sidePanelOpen = false;
    int dimOpacity = 45; // %
    bool rememberSelection = false;

    static constexpr int kMaxDelaySec = 30;
    static constexpr int kMaxThickness = 40;
    static constexpr int kMaxHistory = 100;
    static constexpr int kMaxDim = 90;

    static QStringList hotkeyIds();

    // Valores fora dos limites ou desconhecidos voltam ao padrão.
    ScreenshotSettings clamped() const;
    QJsonObject toJson() const;
    static ScreenshotSettings fromJson(const QJsonObject &obj);
    bool operator==(const ScreenshotSettings &other) const = default;
};

} // namespace kai::core
