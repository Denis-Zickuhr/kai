#pragma once

#include <QHash>
#include <QWidget>

#include "engine/screenshot/annotation-document.h"

class QSlider;
class QSpinBox;
class QToolButton;

namespace kai::ui {

class CaptureSession;

// A barra de ferramentas (uma pílula junto à seleção) e o painel de cor/espessura/opacidade.
class CaptureToolbar : public QWidget {
    Q_OBJECT

public:
    CaptureToolbar(CaptureSession *session, QWidget *parent);

    void refresh(); // reflete ferramenta, cor e desfazer/refazer
    void toggleSidePanel();
    void showColorPopup();
    void showStampPicker();

private:
    QToolButton *button(const QString &icon, const QString &tipKey, const QString &objectName);

    CaptureSession *m_session;
    QHash<int, QToolButton *> m_tools;
    QToolButton *m_color = nullptr;
    QToolButton *m_stamp = nullptr;
    QToolButton *m_undo = nullptr;
    QToolButton *m_redo = nullptr;
    QWidget *m_panel = nullptr;
    QSpinBox *m_thickness = nullptr;
    QSlider *m_opacity = nullptr;
};

} // namespace kai::ui
