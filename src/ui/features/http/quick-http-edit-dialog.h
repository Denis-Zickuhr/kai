#pragma once

#include <QDialog>

#include <functional>

#include "core/models.h"

class QComboBox;
class QDialogButtonBox;
class QLineEdit;
class QTabBar;

namespace kai::ui {

class HttpAuthEditorWidget;
class HttpBodyEditorWidget;
class HttpEntriesEditorWidget;
class EditorFooter;

// Edição rápida de uma requisição HTTP sem abrir o editor completo: método, URL, corpo, query, headers e
// autenticação. O que não está aqui (opções de conexão, extratores, asserções...) fica como está.
class QuickHttpEditDialog : public QDialog {
    Q_OBJECT

public:
    QuickHttpEditDialog(const QString &commandName, const core::HttpConfig &config, QWidget *parent = nullptr);

    // A configuração original com os campos editados aplicados.
    core::HttpConfig config() const;
    void setAcceptText(const QString &text);
    // Liga o "Aplicar" (gravar sem fechar).
    void setApplyHandler(std::function<bool(const core::HttpConfig &)> handler);

private:
    void updateTabTitles();
    void updateMethodColor();

    core::HttpConfig m_original;
    EditorFooter *m_footer = nullptr;
    QComboBox *m_method = nullptr;
    QLineEdit *m_url = nullptr;
    QTabBar *m_tabs = nullptr;
    HttpBodyEditorWidget *m_body = nullptr;
    HttpEntriesEditorWidget *m_query = nullptr;
    HttpEntriesEditorWidget *m_headers = nullptr;
    HttpAuthEditorWidget *m_auth = nullptr;
};

} // namespace kai::ui
