#pragma once

#include <QString>
#include <QStringList>
#include <QWidget>

namespace kai::ui {

// Resultado de apply(): se falhar, o diálogo abre a página, mostra `message` e foca `focus`.
struct PageResult {
    bool ok = true;
    QString message;
    QWidget *focus = nullptr;
};

// Uma página de um PagedDialog. O widget só nasce na primeira visita (createWidget) e é mantido até reset() ou o
// fechamento. Nada é gravado por trocar de página: quem grava é o diálogo, no Aplicar/OK.
class ISettingsPage {
public:
    virtual ~ISettingsPage() = default;

    virtual QString id() const = 0;
    // Grupo na árvore; vazio = página de topo.
    virtual QString groupId() const { return {}; }
    virtual QString title() const = 0;
    // Tópico da ajuda aberto pelo botão "?".
    virtual QString helpTopic() const { return {}; }
    // Vale só para o projeto atual (ícone ao lado do nome na árvore).
    virtual bool isProjectOnly() const { return false; }
    // false: a página já rola sozinha (tabelas que ocupam a altura toda).
    virtual bool scrolls() const { return true; }
    // Textos (já traduzidos) dos controles da página, para a busca. Não pode depender do widget existir.
    virtual QStringList searchableStrings() const = 0;

    virtual QWidget *createWidget(QWidget *parent) = 0;
    virtual QWidget *widget() const = 0;
    virtual bool isModified() const = 0;
    // Valida e escreve os valores no rascunho do diálogo (o diálogo grava só se todas passarem).
    virtual PageResult apply() = 0;
    // O estado atual da página passa a ser o "aplicado".
    virtual void markClean() = 0;
    // Esquece o widget (o diálogo o destrói e recria com o último estado aplicado).
    virtual void reset() = 0;
};

} // namespace kai::ui
