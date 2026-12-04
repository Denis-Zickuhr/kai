#pragma once

#include <QFrame>

class QGridLayout;
class QLineEdit;

namespace kai::ui {

// Grade dos carimbos com busca pelo nome.
class StampPickerPopup : public QFrame {
    Q_OBJECT

public:
    explicit StampPickerPopup(QWidget *parent = nullptr);

signals:
    void picked(const QString &name);

private:
    void fill(const QString &filter);

    QLineEdit *m_search;
    QGridLayout *m_grid;
};

} // namespace kai::ui
