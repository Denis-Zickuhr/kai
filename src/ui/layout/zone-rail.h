#pragma once

#include <QStringList>
#include <QWidget>

#include "ui/layout/layout-model.h"
#include "ui/layout/view-registry.h"

namespace kai::ui::layout {

// A faixa fina de ícones de uma borda da janela (estilo JetBrains): um ícone por painel das células recolhidas naquela
// borda. Clicar num ícone abre o painel ao lado do conteúdo (o host cuida de mostrá-lo e de fechá-lo); o menu do botão
// direito expande a célula de volta.
class ZoneRail : public QWidget {
    Q_OBJECT

public:
    static constexpr int kThickness = 48;

    ZoneRail(Edge edge, ViewRegistry *registry, QWidget *parent = nullptr);

    Edge edge() const { return m_edge; }
    // Os painéis da borda (na ordem das células); `open` = os que estão abertos ao lado agora (ficam destacados).
    // `groups` (paralelo a `ids`): a célula de cada painel; onde ela muda, a faixa põe um separador. Vazio = um grupo só.
    void setViews(const QStringList &ids, const QStringList &open, const QList<int> &groups = {});
    // Os vãos dos separadores entre grupos (coordenadas da faixa), para os testes.
    QList<QRect> separatorRects() const;
    QStringList viewIds() const { return m_ids; }
    QStringList openViews() const { return m_open; }
    // Retângulo do ícone do painel (coordenadas da faixa), para os testes.
    QRect iconRect(const QString &id) const;
    bool vertical() const { return isVerticalEdge(m_edge); }
    // Entre quais ícones um painel largado em `pos` (coordenadas da faixa) entraria: 0..n (n = no fim).
    int insertionIndexAt(const QPoint &pos) const;

    void setDragEnabled(bool on) { m_dragEnabled = on; }

    QSize sizeHint() const override;

signals:
    void viewClicked(const QString &id);
    void viewMenuRequested(const QString &id, const QPoint &globalPos);
    // Arrastar um ícone move o painel para outra célula (mesmo arrasto da faixa de abas).
    void dragStarted(const QString &id);
    void dragFinished(const QString &id, Qt::DropAction action, const QPoint &globalPos);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool event(QEvent *event) override;
    void contextMenuEvent(QContextMenuEvent *event) override;

private:
    QRect slot(int index) const;
    int separatorsBefore(int count) const;
    // O corpo pintado da faixa: tudo menos o vão do lado do conteúdo.
    QRect bodyRect() const;
    int indexAt(const QPoint &pos) const;

    Edge m_edge;
    ViewRegistry *m_registry;
    QStringList m_ids;
    QStringList m_open;
    QList<int> m_groups;
    void startDrag(int index);

    int m_hover = -2; // -2 nada, >=0 ícone
    bool m_dragEnabled = false;
    int m_pressIndex = -2; // o que estava sob o mouse ao apertar (-2 = nada)
    QPoint m_pressPos;
};

} // namespace kai::ui::layout
