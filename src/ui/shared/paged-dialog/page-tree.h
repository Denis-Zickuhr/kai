#pragma once

#include <QSet>
#include <QSortFilterProxyModel>
#include <QTreeView>

namespace kai::ui {

namespace page_tree {
constexpr int kIdRole = Qt::UserRole + 1;
constexpr int kGroupRole = Qt::UserRole + 2;
constexpr int kProjectRole = Qt::UserRole + 3;
} // namespace page_tree

// Minúsculas e sem acentos.
QString foldSearchText(const QString &text);
// Os termos (já dobrados) de uma consulta.
QStringList searchTerms(const QString &query);
// `term` é prefixo de alguma palavra de `folded`?
bool containsWordPrefix(const QString &folded, const QString &term);

// Filtro da busca: deixa só as páginas do conjunto (e os grupos que as contêm).
class PageFilterModel : public QSortFilterProxyModel {
    Q_OBJECT

public:
    using QSortFilterProxyModel::QSortFilterProxyModel;
    void setMatches(const QSet<QString> &pageIds);
    void clearFilter();

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override;

private:
    void refilter();
    QSet<QString> m_matches;
    bool m_active = false;
};

// Árvore de páginas: seleção na linha inteira (raio dos tokens), setas ▸▾ sem linhas guia, ← → no padrão de árvore.
class PageTree : public QTreeView {
    Q_OBJECT

public:
    explicit PageTree(QWidget *parent = nullptr);

signals:
    // O usuário clicou no nome de um grupo.
    void groupClicked(const QModelIndex &index);

protected:
    void drawRow(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override;
    void drawBranches(QPainter *, const QRect &, const QModelIndex &) const override {}
    void keyPressEvent(QKeyEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
};

} // namespace kai::ui
