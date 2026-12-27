#pragma once

#include <QWidget>

class QButtonGroup;
class QGridLayout;

namespace kai::ui {

// Temas como cartões, cada um pintado com as próprias cores; "Adicionar novo" abre o ThemeCreatorDialog.
class ThemePicker : public QWidget {
    Q_OBJECT

public:
    ThemePicker(const QString &themesDirPath, const QStringList &themes, const QString &current, QWidget *parent = nullptr);

    QString currentTheme() const;
    void setCurrentTheme(const QString &name);
    void setThemes(const QStringList &themes);
    QStringList themes() const { return m_themes; }

private:
    void addNewTheme();

    QString m_dir;
    QStringList m_themes;
    QButtonGroup *m_group = nullptr;
    QGridLayout *m_grid = nullptr;
};

} // namespace kai::ui
