#pragma once

#include <QPointer>
#include <QStringList>
#include <QWidget>

namespace kai::ui {

// Camada transparente sobre uma página que realça os controles cujo texto (ou dica) casa com a busca, e contorna o
// campo com erro de validação. Não mexe no estilo dos controles.
class SearchHighlight : public QWidget {
    Q_OBJECT

public:
    explicit SearchHighlight(QWidget *page);

    void setTerms(const QStringList &foldedTerms);
    void setErrorWidget(QWidget *widget);
    // Controles que casam agora, na ordem em que aparecem.
    QList<QWidget *> matches() const;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void sync();

    QStringList m_terms;
    QPointer<QWidget> m_error;
};

} // namespace kai::ui
