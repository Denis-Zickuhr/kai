#pragma once

#include <QHash>
#include <QPointer>
#include <QSet>
#include <QVector>
#include <QWidget>

class QHBoxLayout;
class QLabel;
class QScrollArea;
class QStackedWidget;
class QStandardItem;
class QStandardItemModel;
class QToolButton;
class QVBoxLayout;

namespace kai::ui {

class PageFilterModel;
class PageTree;
class SearchHighlight;
class SearchLineEdit;

// Corpo dos editores no mesmo desenho das Configurações: guia escura com busca e árvore à esquerda; à direita o caminho
// e uma folha que rola com as seções do mesmo grupo, cada uma sob o seu título. A árvore acompanha a rolagem.
// As seções são endereçadas por linha (ordem de registro).
class SectionNav : public QWidget {
    Q_OBJECT

public:
    explicit SectionNav(QWidget *parent = nullptr);

    // `groupTitle` vazio = item solto no topo. `scrolls` falso = a seção ocupa a altura (tabela, editor de texto).
    QVBoxLayout *addSection(const QString &title, const QString &groupTitle = {}, bool scrolls = true);
    // Botões à direita do caminho (modo avançado, assistente de IA).
    void addHeaderWidget(QWidget *widget);

    int count() const { return int(m_sections.size()); }
    QString text(int row) const;
    void setText(int row, const QString &text);
    int currentRow() const { return m_current; }
    void setCurrentRow(int row);
    bool isRowHidden(int row) const;
    void setRowHidden(int row, bool hidden);

    void setSearchText(const QString &text);

signals:
    void currentRowChanged(int row);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
    void showEvent(QShowEvent *event) override;

private:
    struct Section {
        QString title;
        QString groupTitle;
        bool scrolls = true;
        bool hidden = false;
        QScrollArea *sheet = nullptr;
        QVBoxLayout *column = nullptr;
        QWidget *host = nullptr;
        QWidget *header = nullptr;
        QLabel *headerText = nullptr;
        QWidget *content = nullptr;
        SearchHighlight *highlight = nullptr;
        QStandardItem *item = nullptr;
    };

    void applyStyle();
    void scheduleRefresh();
    void refresh(); // títulos, alturas, árvore e guia conforme o que está visível
    void select(int row, bool scroll, bool record);
    void reveal(int row, QWidget *target = nullptr);
    void followScroll(const QScrollArea *sheet);
    void updateHeader();
    void runSearch();
    QString haystack(const Section &s) const;

    QVector<Section> m_sections;
    QHash<QString, QStandardItem *> m_groups;
    QHash<QString, QScrollArea *> m_sheets;
    QStandardItemModel *m_model = nullptr;
    PageFilterModel *m_filter = nullptr;
    PageTree *m_tree = nullptr;
    QWidget *m_side = nullptr;
    SearchLineEdit *m_search = nullptr;
    QToolButton *m_back = nullptr;
    QToolButton *m_forward = nullptr;
    QHBoxLayout *m_header = nullptr;
    QLabel *m_crumb = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_empty = nullptr;
    QVector<int> m_history;
    int m_historyAt = -1;
    int m_current = -1;
    bool m_syncing = false;
    bool m_scrolling = false;
    bool m_refreshPending = false;
};

} // namespace kai::ui
