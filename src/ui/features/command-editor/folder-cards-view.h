#pragma once

#include <QColor>
#include <QIcon>
#include <QListWidget>
#include <QPoint>
#include <QString>
#include <QVector>

namespace kai::ui {

// Lado do ícone de um item no card dele.
inline constexpr int kCardIconSize = 38;

// Um card: pasta, ou um item dela (comando, nota, coleção) desenhado como arquivo.
struct FolderCard {
    QString id;
    QString name;
    QString tooltip;
    QIcon icon; // ícone escolhido para a pasta (nulo: a pasta padrão, sem marca dentro do desenho)
    bool hiddenFolder = false; // oculta: desenhada apagada
    bool file = false;
    QString badge; // no arquivo: verbo HTTP, linguagem... ou o tempo em execução
    QColor badgeColor;
    bool failed = false;
    bool running = false;
    bool drift = false;
    bool draft = false;
    bool visible = true; // false: o filtro (busca/só em execução) não casou nada dentro dela
};

// Grade no estilo de um explorador de arquivos: um clique seleciona, dois (ou Enter) abrem; arrastar um card sobre
// outro troca a ordem ou, sobre uma pasta, move para dentro dela.
class FolderCardsView : public QListWidget {
    Q_OBJECT

public:
    explicit FolderCardsView(QWidget *parent = nullptr);

    void setCards(const QVector<FolderCard> &cards);
    void setCurrentId(const QString &id);
    QString currentId() const;
    void setReorderable(bool on) { m_reorderable = on; }
    void setEmptyText(const QString &text);
    void focusCurrent();
    QString idAt(int row) const;

signals:
    void opened(const QString &id);
    // Um clique (ou as setas) marcou este card.
    void selected(const QString &id);
    // `from`/`to` são os índices na lista completa (os mesmos das abas).
    void moveRequested(int from, int to);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    bool m_reorderable = true;
    QPoint m_pressPos;
    int m_pressRow = -1;
    QString m_emptyText;
};

} // namespace kai::ui
