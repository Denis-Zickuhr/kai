#pragma once

#include <QDialog>

#include <functional>

#include "core/http-types.h"

namespace kai::ui {

class HttpDefaultsEditorWidget;
class EditorFooter;

// Edição rápida do que uma pasta entrega aos comandos HTTP dentro dela: headers, autenticação e opções de conexão.
class QuickFolderHttpEditDialog : public QDialog {
    Q_OBJECT

public:
    QuickFolderHttpEditDialog(const QString &folderName, const core::HttpDefaults &defaults, QWidget *parent = nullptr);

    core::HttpDefaults defaults() const;
    // Liga o "Aplicar" (gravar sem fechar).
    void setApplyHandler(std::function<bool(const core::HttpDefaults &)> handler);

private:
    HttpDefaultsEditorWidget *m_editor = nullptr;
    EditorFooter *m_footer = nullptr;
};

} // namespace kai::ui
