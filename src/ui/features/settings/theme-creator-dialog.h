#pragma once

#include <QDialog>
#include <QJsonObject>

#include "utils/theme-builder.h"

class QLineEdit;
class QPushButton;

namespace kai::ui {

// Cria um tema a partir do selecionado: nome, prévia de terminal e as cores (16 ANSI, fundo, texto, cursor, seleção e
// destaque). Grava <temas>/<nome>.json; nomes já usados são recusados.
class ThemeCreatorDialog : public QDialog {
    Q_OBJECT

public:
    ThemeCreatorDialog(const QString &themesDirPath, const QString &baseTheme, QWidget *parent = nullptr);

    QString createdTheme() const { return m_created; }
    void setThemeName(const QString &name);
    void setColors(const utils::ThemeColors &colors);
    utils::ThemeColors colors() const { return m_colors; }
    void accept() override;

private:
    QPushButton *swatch(QColor *color, const QString &label);
    void refresh();
    QString targetPath() const;

    QString m_dir;
    QString m_created;
    QJsonObject m_base;
    utils::ThemeColors m_original;
    utils::ThemeColors m_colors;
    QLineEdit *m_name = nullptr;
    QWidget *m_preview = nullptr;
    QPushButton *m_create = nullptr;
    QList<QPair<QPushButton *, QColor *>> m_swatches;
};

} // namespace kai::ui
