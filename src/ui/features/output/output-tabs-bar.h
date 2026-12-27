#pragma once

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QVector>
#include <QWidget>

#include <functional>

class QMenu;
class QPainter;
class QTimer;

namespace kai::ui {

// Estado mostrado no ponto de status de cada guia.
enum class OutputTabStatus { Idle, Running, Waiting, Success, Failed, Skipped };

struct OutputTabInfo {
    QString id;       // id do comando (o virtual `act:...` numa ação de pasta)
    QString title;    // nome mostrado na guia
    QString tooltip;  // texto do balão
    OutputTabStatus status = OutputTabStatus::Idle;
    bool pinned = false;
    bool terminal = false; // terminal de perfil: ícone no lugar do ponto, na mesma cor de estado
    bool instance = false; // uma de várias execuções do mesmo comando: ícone próprio no lugar do ponto
    QDateTime startedAt;   // início da execução (o cronômetro); inválido = desde que a guia a viu rodando
};

// Barra de guias das saídas, logo acima da saída: uma guia por comando executado na sessão, com ponto de status, nome,
// cronômetro enquanto roda e marca de saída nova numa guia sem foco (no lugar do "×", que aparece sob o mouse e na
// guia atual). Fechar só tira a guia (processo e log continuam); quem decide é o MainWindow, esta classe desenha e avisa.
// A guia só cresce enquanto roda (o cronômetro não faz as vizinhas dançarem) e os botões das pontas ficam fixos; as
// guias rolam entre eles e esmaecem nas bordas. Sem guias mostra uma dica em vez de sumir; se não cabem, a roda rola
// e um botão com a lista completa aparece no fim.
class OutputTabsBar : public QWidget {
    Q_OBJECT

public:
    // Lado da saída em que a barra fica (Configurações → Saída). À esquerda ou à direita as guias empilham.
    enum class Edge { Top, Bottom, Left, Right };
    void setEdge(Edge edge);
    Edge edge() const { return m_edge; }
    // Largura nas laterais: ajustável arrastando a borda voltada para a saída.
    void setSideWidth(int width);
    int sideWidth() const { return m_sideWidth; }

    // Puxar a guia para virar painel só vale quando isto retorna true (modo reorganizar).
    void setExternalDragAllowed(std::function<bool()> allowed) { m_externalDragAllowed = std::move(allowed); }
    explicit OutputTabsBar(QWidget *parent = nullptr);

    // Substitui o conjunto de guias (ordem = ordem na barra). Guarda o início de cada execução vista rodando, para o
    // cronômetro.
    void setTabs(const QVector<OutputTabInfo> &tabs);
    const QVector<OutputTabInfo> &tabs() const { return m_tabs; }
    QStringList ids() const;
    bool hasTab(const QString &id) const;

    // A guia em foco (a saída mostrada); vazio = nenhuma. Limpa a marca de saída nova dela.
    void setCurrent(const QString &id);
    QString currentId() const { return m_current; }

    // Chegou saída numa guia: se não é a atual, ganha a marca de "novidade".
    void markActivity(const QString &id);
    bool hasActivity(const QString &id) const { return m_unread.contains(id); }
    // Uma nova execução começou: o cronômetro da guia volta a zero.
    void noteRunStarted(const QString &id);

    // Os botões do começo da barra (novo terminal e busca/execução rápida). Escondidos até o dono ligar.
    void setQuickRunVisible(bool visible);
    bool quickRunVisible() const { return m_quickRunVisible; }
    QRect quickRunRect() const;
    // O "+" (novo terminal) vem antes da lupa (execução rápida); os dois seguem setQuickRunVisible.
    QRect newShellRect() const;

    // A barra só aparece se isto for true (a saída colapsada a esconde).
    void setStripAllowed(bool allowed);

    // Altura da barra (igual à das barras vizinhas) e reaplicação do tema/cantos.
    void setBarHeight(int height);
    void refreshStyle();

    // A guia sob o ponto (coordenadas do widget), ou "" — usado pelos testes.
    QString tabAt(const QPoint &pos) const;
    QRect tabRect(const QString &id) const;
    QRect closeRect(const QString &id) const;
    // O botão com a lista de todas as guias (só existe quando elas não cabem): pintado pela própria barra, com a
    // mesma altura e o mesmo topo das guias. Retângulo nulo quando não há overflow.
    QRect overflowRect() const;

    // Texto curto de um estado ("rodando", "falhou"...), traduzido.
    static QString statusText(OutputTabStatus status);

signals:
    void sideWidthChanged(int width); // ao soltar a borda
    void tabActivated(const QString &id);
    void tabCloseRequested(const QString &id);
    void tabContextRequested(const QString &id, const QPoint &globalPos);
    void quickRunRequested();
    void newShellRequested();
    void tabRenameRequested(const QString &id); // duplo clique numa guia de terminal
    // O usuário arrastou uma guia para outra posição (índice final na barra).
    void tabMoved(const QString &id, int newIndex);
    // O usuário puxou a guia PARA FORA da barra: começa um arrasto de painel (a execução vira um painel `run:<id>` ao ser
    // solta numa zona do quadro). `action` Ignore = largada onde nada a aceitou.
    void tabDragStarted(const QString &id);
    void tabDragFinished(const QString &id, Qt::DropAction action, const QPoint &globalPos);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    bool event(QEvent *event) override;

private:
    struct Layout {
        QVector<QRect> tabs;    // em coordenadas do widget (já com a rolagem)
        QVector<QRect> closes;
        int contentLength = 0;   // no eixo das guias: largura na horizontal, altura na vertical
        int viewportLength = 0;
    };
    Layout computeLayout() const;
    int indexOf(const QString &id) const;
    int indexAt(const QPoint &pos) const;
    QString elapsedText(const OutputTabInfo &tab) const;
    QColor dotColor(OutputTabStatus status) const;
    void ensureCurrentVisible();
    void clampScroll();
    void paintTabs(QPainter &painter, const Layout &layout) const;
    bool isOverflowing() const;
    int leadingLength() const;
    int usableLength() const;
    bool isVertical() const { return m_edge == Edge::Left || m_edge == Edge::Right; }
    int along(const QPoint &pos) const { return isVertical() ? pos.y() : pos.x(); }
    int rowHeight() const;
    int textWidth(const OutputTabInfo &tab, const QRect &rect, const QString &elapsed) const;
    void applySizeConstraints();
    bool onResizeHandle(const QPoint &pos) const;
    void updateVisibility();
    void updateTimer();
    void updateDrag(const QPoint &pos);
    void startExternalDrag();
    void showOverflowMenu();

    QVector<OutputTabInfo> m_tabs;
    QString m_current;
    QHash<QString, bool> m_unread;
    QHash<QString, QDateTime> m_started;
    // Maior largura que o cronômetro de cada guia já ocupou nesta execução: a guia só cresce, nunca encolhe a cada tique.
    mutable QHash<QString, int> m_elapsedWidth;
    int m_scroll = 0;
    int m_barHeight = 28;
    Edge m_edge = Edge::Top;
    int m_sideWidth = 150;
    bool m_resizing = false;
    int m_resizeStartX = 0;
    int m_resizeStartWidth = 0;
    int m_hover = -1;
    int m_pressed = -1;
    bool m_hoverClose = false;
    bool m_hoverOverflow = false;
    bool m_pressedOverflow = false;
    bool m_allowed = true;
    bool m_quickRunVisible = false;
    bool m_hoverQuickRun = false;
    bool m_pressedQuickRun = false;
    bool m_pressedNewShell = false;
    bool m_hoverNewShell = false;
    // Arrastar guias para reordenar: começa ao mover o mouse com uma guia pressionada.
    QPoint m_pressPos;
    int m_dragGrab = 0;       // distância do mouse à borda esquerda da guia no momento do clique
    int m_dragX = 0;          // início atual (no eixo das guias) da guia arrastada (acompanha o mouse)
    int m_dragOrigin = -1;    // posição da guia ao começar o arrasto
    bool m_dragActive = false;
    std::function<bool()> m_externalDragAllowed;
    bool m_pressedClose = false;
    QTimer *m_timer = nullptr;
};

} // namespace kai::ui
