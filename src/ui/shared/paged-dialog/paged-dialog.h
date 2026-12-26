#pragma once

#include <QDialog>
#include <QHash>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <memory>
#include <vector>

#include "ui/shared/paged-dialog/settings-page.h"

class QFrame;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QScrollArea;
class QSplitter;
class QStackedWidget;
class QStandardItem;
class QStandardItemModel;
class QTimer;
class QToolButton;
class QVBoxLayout;

namespace kai::ui {

class PageFilterModel;
class PageTree;
class SearchHighlight;
class SearchLineEdit;

// Diálogo de edição em páginas (modelo do Settings do JetBrains): busca + árvore à esquerda, cabeçalho (voltar,
// avançar, caminho, Reset) e a página à direita, e embaixo ? · OK · Cancelar · Aplicar. Trocar de página nunca grava
// nem pergunta nada. As páginas de um mesmo grupo do topo aparecem juntas numa folha que rola, cada uma sob o seu
// título; a árvore leva até a seção e acompanha a rolagem. Quem herda registra grupos e páginas, chama finishSetup() e grava em commit().
class PagedDialog : public QDialog {
    Q_OBJECT

public:
    // `stateFile`: onde ficam tamanho, posição, divisória, grupos fechados, última página e histórico de busca.
    explicit PagedDialog(const QString &stateFile, QWidget *parent = nullptr);
    ~PagedDialog() override;

    bool openPage(const QString &pageId);
    QString currentPageId() const { return m_currentId; }
    QStringList pageIds() const;
    ISettingsPage *page(const QString &pageId) const;
    // O widget da página, criando-o se preciso.
    QWidget *ensurePage(const QString &pageId);

    bool hasPendingChanges() const;
    // Aplica todas as páginas modificadas; false se alguma falhou (nada é gravado).
    bool applyChanges();
    void resetPage(const QString &pageId);

    // Busca sem esperar o atraso da digitação.
    void setSearchText(const QString &text);
    void goBack();
    void goForward();

    void accept() override;
    void done(int result) override;

signals:
    void helpRequested(const QString &topicId);

protected:
    // `parentId`: grupo de cima (vazio = topo). O pai é registrado antes.
    void addGroup(const QString &id, const QString &titleKey, const QString &parentId = {});
    void addPage(std::unique_ptr<ISettingsPage> page);
    void finishSetup();
    // Antes de chamar apply() nas páginas: prepara o rascunho.
    virtual void beginApply() {}
    // Grava o que as páginas escreveram no rascunho; false mantém tudo pendente (quem implementa mostra o erro).
    virtual bool commit(const QList<ISettingsPage *> &modified) = 0;
    // Depois de criar o widget de uma página (antes de guardar o estado "limpo").
    virtual void pageCreated(ISettingsPage *) {}
    // Refaz o visual (tema, cantos, idioma): as páginas são recriadas. Só com nada pendente.
    void rebuildPages();

    void keyPressEvent(QKeyEvent *event) override;
    void showEvent(QShowEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    struct Slot {
        std::unique_ptr<ISettingsPage> page;
        QString sheetId;
        QWidget *host = nullptr;  // a seção na folha: título e corpo
        QWidget *title = nullptr; // escondido quando a folha tem uma página só
        QWidget *body = nullptr;  // recebe o widget na 1ª visita
        SearchHighlight *highlight = nullptr;
    };
    // A rolagem de um grupo do topo (ou de uma página solta).
    struct Sheet {
        QScrollArea *scroll = nullptr;
        QVBoxLayout *column = nullptr;
    };
    struct Group {
        QString id;
        QString titleKey;
        QString parentId;
    };

    Slot *slot(const QString &id);
    const Slot *slot(const QString &id) const;
    void buildUi();
    void applyStyle();
    void createContent(Slot &s);
    // Abre a seção (e os grupos que envolvem `target`) antes de levar o usuário até lá.
    void expandSection(const Slot &s, QWidget *target = nullptr);
    QString sectionTitle(const Slot &s) const;
    void layoutSheets();
    // Rola a folha até a seção (e, dentro dela, até `target`), depois que o layout assentar.
    void reveal(const QString &pageId, QWidget *target = nullptr);
    void followScroll(const QString &sheetId);
    void highlightSheet(const QString &sheetId, const QStringList &terms);
    void destroyContent(Slot &s);
    void watchChanges(QWidget *content);
    void scheduleStateUpdate();
    void updateState();
    void updateHeader();
    void showPage(const QString &id, bool recordHistory);
    void selectInTree(const QString &id);
    QString firstPageOfGroup(const QString &groupId) const;
    void handleCurrentChanged(const QModelIndex &current);
    void runSearch();
    void rememberSearch();
    void showSearchHistory();
    void showError(Slot &s, const PageResult &result);
    void clearError();
    void retitle();
    QList<ISettingsPage *> modifiedPages() const;
    void expandGroups();
    const Group *group(const QString &id) const;
    void loadState();
    void saveState() const;

    QString m_stateFile;
    std::vector<Slot> m_slots;
    QHash<QString, Sheet> m_sheets;
    QList<Group> m_groups;
    QHash<QString, QStandardItem *> m_items; // páginas e grupos
    QStandardItemModel *m_model = nullptr;
    PageFilterModel *m_filter = nullptr;

    QSplitter *m_splitter = nullptr;
    SearchLineEdit *m_search = nullptr;
    PageTree *m_tree = nullptr;
    QToolButton *m_backButton = nullptr;
    QToolButton *m_forwardButton = nullptr;
    QHBoxLayout *m_crumbs = nullptr;
    QPushButton *m_resetButton = nullptr;
    QLabel *m_error = nullptr;
    QStackedWidget *m_stack = nullptr;
    QLabel *m_empty = nullptr;
    QPushButton *m_helpButton = nullptr;
    QPushButton *m_okButton = nullptr;
    QPushButton *m_cancelButton = nullptr;
    QPushButton *m_applyButton = nullptr;
    QFrame *m_buttonLine = nullptr;
    QTimer *m_searchTimer = nullptr;
    QTimer *m_stateTimer = nullptr;

    QString m_currentId;
    QStringList m_history;
    int m_historyAt = -1;
    QStringList m_searchHistory;
    QSet<QString> m_collapsed; // grupos fechados pelo usuário
    QString m_lastPage;
    QRect m_savedGeometry;
    int m_savedSplitter = 0;
    bool m_searching = false;
    bool m_syncingTree = false;
    bool m_scrolling = false; // rolagem feita pelo diálogo: não muda a página atual
};

} // namespace kai::ui
