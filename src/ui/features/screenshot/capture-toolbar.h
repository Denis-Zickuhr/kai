#pragma once

#include <QHash>
#include <QWidget>

#include "engine/screenshot/annotation-document.h"

class QFontComboBox;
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
    // Cola a imagem da área de transferência; avisa no rodapé se não há.
    void pasteImage();
    // O menu do botão de imagem: colar, arquivo, moldura e tamanho.
    void showImageMenu();
    // Escolhe um arquivo de imagem (diálogo assíncrono, leitura fora da thread da interface).
    void pickImageFile();
    // A barra de fonte e tamanho (visível com a ferramenta de texto ou um texto em foco).
    void refreshTextBar(const QRect &anchor);

protected:
    // Arrasto do painel de cor/espessura/opacidade.
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QToolButton *button(const QString &icon, const QString &tipKey, const QString &objectName);

    CaptureSession *m_session;
    QHash<int, QToolButton *> m_tools;
    QToolButton *m_color = nullptr;
    QToolButton *m_stamp = nullptr;
    QToolButton *m_image = nullptr;
    QToolButton *m_undo = nullptr;
    QToolButton *m_redo = nullptr;
    QWidget *m_panel = nullptr;
    QPoint m_panelGrab;
    QWidget *m_textBar = nullptr;
    QFontComboBox *m_font = nullptr;
    QSpinBox *m_textSize = nullptr;
    QSpinBox *m_thickness = nullptr;
    QSlider *m_opacity = nullptr;
};

} // namespace kai::ui
