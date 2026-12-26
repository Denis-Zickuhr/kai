#pragma once

#include <QMap>
#include <QWidget>

#include <functional>

#include "core/screenshot-settings.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace kai::ui {

class ShortcutCaptureField;

// Configurações → Captura de tela.
class ScreenshotTab : public QWidget {
    Q_OBJECT

public:
    enum Section { Capture = 1, Shortcuts = 2, Saving = 4, Editor = 8, All = 15 };
    explicit ScreenshotTab(const core::ScreenshotSettings &settings, QWidget *parent = nullptr, int sections = All);

    core::ScreenshotSettings settings() const;
    // Escreve só o que esta página mostra.
    void writeTo(core::ScreenshotSettings &settings) const;
    // A captura está ligada? (a chave fica na página "Captura"; o resto depende dela)
    void setCaptureEnabled(bool enabled);
    QCheckBox *enabledField() const { return m_enabled; }
    // Sequências dos campos de atalho, por id.
    QMap<QString, QString> hotkeys() const;
    // Texto ao lado de um atalho ("Em uso pelo sistema"...); vazio apaga.
    void setHotkeyStatus(const QString &id, const QString &text);
    // O campo de atalho com esta sequência (para apontar um erro de validação).
    QWidget *fieldWithSequence(const QString &sequence) const;

signals:
    void openShortcutsRequested();

private:
    void updateDependencies();
    void updatePreview();
    void chooseColor();
    void setColor(const QString &color);

    core::ScreenshotSettings m_original;
    QString m_color;
    QList<QWidget *> m_groups;
    bool m_captureEnabled = true;
    QCheckBox *m_enabled = nullptr;
    QComboBox *m_mode = nullptr;
    QSpinBox *m_delay = nullptr;
    QCheckBox *m_hideKai = nullptr;
    QMap<QString, ShortcutCaptureField *> m_hotkeys;
    QMap<QString, QLabel *> m_status;
    QLineEdit *m_saveDir = nullptr;
    QLineEdit *m_pattern = nullptr;
    QLabel *m_preview = nullptr;
    QComboBox *m_format = nullptr;
    QLabel *m_qualityLabel = nullptr;
    QSpinBox *m_quality = nullptr;
    QComboBox *m_action = nullptr;
    QCheckBox *m_copyPath = nullptr;
    QCheckBox *m_notify = nullptr;
    QSpinBox *m_history = nullptr;
    QCheckBox *m_themeColor = nullptr;
    QPushButton *m_colorButton = nullptr;
    QSpinBox *m_thickness = nullptr;
    QCheckBox *m_hints = nullptr;
    QCheckBox *m_magnifier = nullptr;
    QCheckBox *m_sidePanel = nullptr;
    QSpinBox *m_dim = nullptr;
    QCheckBox *m_remember = nullptr;
};

} // namespace kai::ui
