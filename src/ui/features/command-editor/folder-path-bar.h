#pragma once

#include <QString>
#include <QVector>
#include <QWidget>

#include "ui/features/command-editor/folder-actions-view.h"

class QToolButton;

namespace kai::ui {

// Um trecho do caminho; id vazio = o início (a grade das pastas raiz).
struct PathSegment {
    QString id;
    QString name;
};

// Navegador de pastas: voltar, o caminho clicável (o meio vira "…" quando não cabe) e as ações da pasta aberta.
class FolderPathBar : public QWidget {
    Q_OBJECT

public:
    explicit FolderPathBar(QWidget *parent = nullptr);

    void setState(const QVector<PathSegment> &path, const QVector<FolderActionIcon> &actions,
                  const QSet<QString> &runningIds, int height);

signals:
    void backRequested();
    void navigateRequested(const QString &folderId);
    // Botão direito no nome da pasta aberta.
    void menuRequested(const QPoint &globalPos);
    void actionTriggered(const QString &commandId, const QString &folderId);
    void actionContextRequested(const QString &commandId, const QString &folderId, const QPoint &globalPos);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void paintEvent(QPaintEvent *event) override;

private:
    void rebuild();
    QToolButton *makeButton(const QString &objectName);

    QVector<PathSegment> m_path;
    QVector<FolderActionIcon> m_actions;
    QSet<QString> m_running;
    QVector<QWidget *> m_widgets;
};

} // namespace kai::ui
