#pragma once

#include <QDialog>

#include "core/update-state.h"
#include "engine/update-checker.h"

class QLabel;
class QPushButton;
class QTextBrowser;

namespace kai::ui {

// "Última busca: ..." para a aba Geral.
QString updateStatusText(const core::UpdateState &state);

// "Buscar atualização": busca ao abrir, mostra a versão nova com as notas e deixa abrir a página ou pulá-la.
class UpdateDialog : public QDialog {
    Q_OBJECT

public:
    struct Context {
        engine::UpdateChecker::Options checker;
        QString currentVersion;
        QString stateFile;
        bool includeBetas = false;
    };
    explicit UpdateDialog(const Context &context, QWidget *parent = nullptr);

private:
    void startCheck();
    void showResult(const engine::UpdateCheckResult &result);
    void showError(const QString &code);
    void skipVersion();
    void record(const QString &result);

    Context m_context;
    engine::UpdateChecker *m_checker = nullptr;
    core::ReleaseInfo m_release;
    QLabel *m_status = nullptr;
    QLabel *m_detail = nullptr;
    QTextBrowser *m_notes = nullptr;
    QPushButton *m_pageButton = nullptr;
    QPushButton *m_skipButton = nullptr;
    QPushButton *m_retryButton = nullptr;
};

} // namespace kai::ui
