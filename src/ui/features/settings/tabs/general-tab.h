#pragma once

#include <QWidget>

#include "core/config-manager.h"
#include "core/interpreter-settings.h"

class QComboBox;
class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace kai::ui {

// Aba "Geral": idioma, autostart, encerramento gracioso de processos, tamanho máximo do log, comportamento da árvore
// (foco inteligente, ações inline) e interpretadores das linguagens (Python/Node/PHP).
class GeneralTab : public QWidget {
    Q_OBJECT

public:
    explicit GeneralTab(const core::SettingsData &currentSettings, QWidget *parent = nullptr);

    QComboBox *languageField() const { return m_languageField; }
    QCheckBox *autostartField() const { return m_autostartField; }
    QSpinBox *gracefulStopTimeoutField() const { return m_gracefulStopTimeoutField; }
    QSpinBox *outputMaxLogSizeField() const { return m_outputMaxLogSizeField; }
    QCheckBox *smartFocusField() const { return m_smartFocusField; }
    QCheckBox *treeSideTabsAutoWidthField() const { return m_treeSideTabsAutoWidth; }
    QCheckBox *inlineActionsField() const { return m_inlineActionsField; }
    QComboBox *outputTabsPositionField() const { return m_outputTabsPosition; }
    QComboBox *treeTabsPositionField() const { return m_treeTabsPosition; }
    QCheckBox *outputHideFinishedField() const { return m_outputHideFinished; }
    QCheckBox *remoteImagesField() const { return m_remoteImagesField; }
    QLineEdit *pythonField() const { return m_python; }
    QLineEdit *nodeField() const { return m_node; }
    QLineEdit *phpField() const { return m_php; }

    core::InterpreterSettings interpreters() const;
    QCheckBox *includeBetasField() const { return m_includeBetas; }
    QCheckBox *autoCheckField() const { return m_autoCheck; }
    void setUpdateStatus(const QString &text);

signals:
    void checkUpdatesRequested();

private:
    QComboBox *m_languageField = nullptr;
    QCheckBox *m_autostartField = nullptr;
    QSpinBox *m_gracefulStopTimeoutField = nullptr;
    QSpinBox *m_outputMaxLogSizeField = nullptr;
    QCheckBox *m_smartFocusField = nullptr;
    QCheckBox *m_inlineActionsField = nullptr;
    QCheckBox *m_treeSideTabsAutoWidth = nullptr;
    QComboBox *m_outputTabsPosition = nullptr;
    QComboBox *m_treeTabsPosition = nullptr;
    QCheckBox *m_outputHideFinished = nullptr;
    QCheckBox *m_remoteImagesField = nullptr;
    QLineEdit *m_python = nullptr;
    QLineEdit *m_node = nullptr;
    QLineEdit *m_php = nullptr;
    QCheckBox *m_includeBetas = nullptr;
    QCheckBox *m_autoCheck = nullptr;
    QLabel *m_updateStatus = nullptr;
};

} // namespace kai::ui
