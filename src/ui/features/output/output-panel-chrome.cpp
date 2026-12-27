#include "ui/features/output/output-panel.h"
#include "ui/shared/token-style.h"
#include "ui/shared/json-viewer-widget.h"
#include "ui/shared/lucide-icons.h"
#include "ui/shared/overflow-indicator.h"

#include "ui/features/output/output-metrics-header.h"

#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>

#include <QScrollArea>

#include <QStackedWidget>

#include <QTableWidget>

#include <QTimer>

#include <QToolButton>
#include <QVBoxLayout>

#include "ui/features/output/output-panel-views.h"

namespace kai::ui {
namespace tk = kai::utils::tokens;
using namespace outputview;

void OutputPanel::updateTabVisibility()
{
    auto setVisible = [this](QWidget *page, bool visible, const QString &label, const QString &iconName) {
        const int idx = tabIndexOf(page);
        if (visible && idx < 0) {
            addTabPage(page, label, iconName);
        } else if (!visible && idx >= 0) {
            removeTabPage(page);
        }
    };
    
    setVisible(m_jsonView, m_hasJson, utils::tr(QStringLiteral("output.tab.json")), QStringLiteral("braces"));
    setVisible(m_requestView, m_hasRequest, utils::tr(QStringLiteral("output.tab.request")), QStringLiteral("send"));
    setVisible(m_outputContainer, m_stdoutTabEnabled, ucFirst(utils::tr(QStringLiteral("output.tab.stdout"))),
               QStringLiteral("terminal"));
    setVisible(m_headersPage, m_hasHeaders, utils::tr(QStringLiteral("output.tab.headers")), QStringLiteral("list"));
    setVisible(m_binaryPage, m_hasBinary, utils::tr(QStringLiteral("output.tab.content")), QStringLiteral("file"));

    const int count = m_tabBar->count();
    const bool tabsShouldShow = m_bodyVisible && !m_interactiveMode && !m_skipped && count >= 2;

    m_tabBar->setVisible(tabsShouldShow);
    if (m_tabsBox) {
        m_tabsBox->setVisible(tabsShouldShow);

        m_tabsBox->setStyleSheet(QStringLiteral("QWidget#outputTabsBox { background: transparent; }"));

        m_tabsBox->updateGeometry();
        m_tabsBox->adjustSize();
    }

    m_tabBar->updateGeometry();
    updateBodyStackPage();
    updateHeaderVisibility();
}

// Tudo o que NÃO é do texto da sessão: respostas HTTP, JSON, cabeçalhos, aviso de pulado, terminal interativo. Zerado ao trocar
// de comando (o dono reaplica o do novo) e em clearAll().
void OutputPanel::clearSharedState()
{
    m_lastHttpResult.reset();
    m_headersView->setRowCount(0);
    m_requestHeadersView->setRowCount(0);
    m_requestBodyView->clear();
    m_requestBodyRaw.clear();
    if (m_requestErrorBanner) {
        m_requestErrorBanner->setVisible(false);
    }
    if (m_requestBodyHeader) {
        m_requestBodyHeader->setVisible(false);
    }
    if (m_requestMetricsHeader) {
        m_requestMetricsHeader->clear();
    }
    m_hasJson = false;
    m_hasHeaders = false;
    m_hasRequest = false;
    m_hasBinary = false;
    if (m_requestInfoLabel) {
        m_requestInfoLabel->clear();
        m_requestInfoLabel->setVisible(false);
    }
    if (m_skipped) {
        m_skipped = false;
        updateBodyStackPage();
    }
    if (m_requestUrlLabel) {
        m_requestUrlLabel->clear();
    }
    updateTabVisibility();
    showPage(m_stdoutTabEnabled ? static_cast<QWidget *>(m_outputContainer) : static_cast<QWidget *>(m_jsonView));
    // O terminal do comando que sai fica guardado como está; entra o de rascunho, em branco.
    if (m_scratchTerminal) {
        activateTerminal(m_scratchTerminal);
        if (m_interactiveMode) {
            m_scratchTerminal->resetScreen();
        }
    }
}

void OutputPanel::clearAll()
{
    // O texto da sessão ativa (a tela do comando conectado) e, junto, o que não é dele.
    m_outputView->clear();
    m_formattedView->clearLog();
    m_parser.resetFormat();
    m_atLineStart = true;
    m_lastLineWasBlank = false;
    if (m_session) {
        m_session->shownTotal = 0;
    }
    clearSharedState();
}

void OutputPanel::requestClear()
{
    clearAll();
    emit discardRequested();
}

int OutputPanel::headerHeight() const
{
    return m_headerHeight;
}

void OutputPanel::setBodyVisible(bool visible)
{
    m_bodyVisible = visible;
    if (m_pages) {
        m_pages->setVisible(visible);
    }
    // Colapsado: o cabeçalho fica só com o botão de expandir/colapsar.
    setHeaderActionsVisible(visible);
    applyHeaderStyle();
    updateTabVisibility();
    m_inputFooter->setVisible(visible && m_inputField->isEnabled());
    if (m_bodyStack) {
        m_bodyStack->setVisible(visible);
    }
    updateHeaderVisibility();
}

void OutputPanel::updateHeaderVisibility()
{
    // A barra de abas/ações não serve a um app KIP (a view tem o próprio cabeçalho;
    // cancelar e "janela própria" vivem nela). Recolhido, a barra volta: é o único
    // caminho para reabrir o painel.
    if (m_header) {
        // Também some na página "sem execução" (nada para o cabeçalho mostrar), com a Saída aberta.
        const bool visible = headerNeeded() && !((m_kipMode || m_emptyPageShown) && m_bodyVisible);
        m_header->setVisible(visible);
        if (visible != m_headerShown) {
            m_headerShown = visible;
            emit headerVisibilityChanged(visible);
        }
    }
    placeToolsDock();
}

void OutputPanel::setStdoutTabVisible(bool visible)
{
    if (m_stdoutTabEnabled == visible) {
        return;
    }
    m_stdoutTabEnabled = visible;
    updateTabVisibility();
}

void OutputPanel::setInteractiveMode(bool interactive)
{
    m_interactiveMode = interactive;
    updateBodyStackPage();
    if (interactive && m_ptyTerminal) {
        m_ptyTerminal->resyncSize();
        QPointer<PtyTerminalWidget> guard(m_ptyTerminal);
        QTimer::singleShot(0, this, [this, guard]() {
            if (guard && m_interactiveMode) {
                guard->resyncSize();
            }
        });
    }
    updateTabVisibility();
}

void OutputPanel::setSkipped(bool skipped, const QString &reasonLabel)
{
    m_skipped = skipped;
    if (m_skippedReasonLabel) {
        m_skippedReasonLabel->setText(reasonLabel);
    }
    updateBodyStackPage();
    updateTabVisibility();
}

bool OutputPanel::hasAnyContent() const
{
    return (m_interactiveMode && m_ptyTerminal && m_ptyTerminal->hasOutput())
        || (m_outputView && !m_outputView->document()->isEmpty())
        || m_hasJson || m_hasHeaders || m_hasRequest;
}

void OutputPanel::applyEmptyStateStyle()
{
    if (!m_emptyPanel) {
        return;
    }
    m_emptyIcon->setPixmap(LucideIcons::icon(QStringLiteral("terminal"),
        QColor(utils::tokens::mutedFg()), 32).pixmap(32, 32));
    m_emptyHint->setStyleSheet(QStringLiteral("color: %1;").arg(utils::tokens::mutedFg()));
}

void OutputPanel::updateBodyStackPage()
{
    if (!m_bodyStack) {
        return;
    }
    // Página 3 = estado vazio: só se NADA rodou/foi mostrado (status ocioso e
    // sem conteúdo); comando que terminou sem saída segue na página normal.
    const bool hasContent = hasAnyContent();
    // Com stdin habilitado o corpo normal precisa aparecer (o campo de resposta fica nele).
    const bool inputEnabled = m_inputField && m_inputField->isEnabled();
    const bool showEmpty = !m_interactiveMode && !m_skipped && m_status == OutputStatus::Idle
        && !hasContent && !inputEnabled;
    m_emptyPageShown = !m_kipMode && showEmpty;
    updateHeaderVisibility();
    if (m_kipMode) {
        // KIP: a view (ou o cartão da janela destacada) tem prioridade.
        m_bodyStack->setCurrentIndex(m_kipDetachedPlaceholder ? 5 : 4);
    } else if (m_interactiveMode) {
        m_bodyStack->setCurrentIndex(1);
    } else if (m_skipped) {
        m_bodyStack->setCurrentIndex(2);
    } else if (showEmpty) {
        m_bodyStack->setCurrentIndex(3);
    } else {
        m_bodyStack->setCurrentIndex(0);
    }
    // Sem saída não há o que limpar, copiar ou exportar (em modo KIP o log vive
    // na gaveta de detalhes da view, não aqui).
    for (QToolButton *button : {m_clearButton, m_copyOutputButton, m_exportButton, m_saveNoteButton}) {
        if (button) {
            button->setEnabled(hasContent && !m_kipMode);
        }
    }
}

void OutputPanel::feedInteractive(const QString &text)
{
    if (m_ptyTerminal) {
        m_ptyTerminal->feed(text);
        if (m_bodyStack && m_clearButton && !m_clearButton->isEnabled()) {
            updateBodyStackPage();
        }
    }
}

void OutputPanel::resetInteractiveAndReplay(const QString &rawLog)
{
    if (m_ptyTerminal) {
        m_ptyTerminal->resetAndReplay(rawLog);
    }
}

PtyTerminalWidget *OutputPanel::createTerminal()
{
    auto *terminal = new PtyTerminalWidget(this);
    // Só o terminal em cena fala com o processo: um guardado responderia consultas ao programa errado.
    connect(terminal, &PtyTerminalWidget::rawInputBytes, this, [this, terminal](const QByteArray &data) {
        if (terminal == m_ptyTerminal) {
            emit rawTerminalInput(data);
        }
    });
    connect(terminal, &PtyTerminalWidget::sizeChanged, this, [this, terminal](int rows, int cols) {
        if (terminal == m_ptyTerminal) {
            emit terminalSizeChanged(rows, cols);
        }
    });
    return terminal;
}

void OutputPanel::activateTerminal(PtyTerminalWidget *terminal)
{
    if (terminal == m_ptyTerminal || !m_terminalPageHost) {
        return;
    }
    PtyTerminalWidget *previous = m_ptyTerminal;
    const bool hadFocus = previous->hasFocus();
    previous->setObjectName(QString());
    previous->hide();
    m_ptyTerminal = terminal;
    terminal->setObjectName(QStringLiteral("outputPtyTerminal"));
    terminal->setGeometry(previous->geometry());
    terminal->show();
    if (hadFocus) {
        terminal->setFocus();
    }
    if (m_interactiveMode) {
        terminal->resyncSize();
    }
}

int OutputPanel::terminalIndex(const QString &key) const
{
    for (int i = 0; i < m_terminals.size(); ++i) {
        if (m_terminals.at(i).key == key) {
            return i;
        }
    }
    return -1;
}

void OutputPanel::showTerminal(const QString &key, int generation, const QString &rawLog)
{
    if (!m_terminalPageHost) {
        return;
    }
    int index = terminalIndex(key);
    bool replay = rawLog.isEmpty();
    if (index < 0) {
        PtyTerminalWidget *terminal = createTerminal();
        terminal->hide();
        m_terminalPageHost->layout()->addWidget(terminal);
        // Já no tamanho de quem está em cena, para o log não ser montado numa grade 80x24.
        terminal->setGeometry(m_ptyTerminal->geometry());
        terminal->applyThemeColors();
        index = m_terminals.size();
        m_terminals.append({key, generation, terminal});
        replay = true;
    } else {
        replay = replay || m_terminals.at(index).generation != generation;
        m_terminals[index].generation = generation;
    }
    activateTerminal(m_terminals.at(index).widget);
    if (replay) {
        m_ptyTerminal->resetAndReplay(rawLog);
        updateBodyStackPage();
    }
}

void OutputPanel::feedTerminal(const QString &key, int generation, const QString &text, bool fresh)
{
    const int index = terminalIndex(key);
    if (index < 0) {
        return;
    }
    KeptTerminal &kept = m_terminals[index];
    if (fresh) {
        kept.widget->resetScreen();
        kept.generation = generation;
    } else if (kept.generation != generation) {
        return; // de outra execução: showTerminal remonta
    }
    kept.widget->feed(text);
    if (kept.widget == m_ptyTerminal && m_bodyStack && m_clearButton && !m_clearButton->isEnabled()) {
        updateBodyStackPage();
    }
}

void OutputPanel::dropTerminal(const QString &key)
{
    const int index = terminalIndex(key);
    if (index < 0) {
        return;
    }
    PtyTerminalWidget *terminal = m_terminals.takeAt(index).widget;
    if (terminal == m_ptyTerminal) {
        activateTerminal(m_scratchTerminal);
        m_scratchTerminal->resetScreen();
    }
    delete terminal;
}

void OutputPanel::setInteractiveAcceptingInput(bool accepting)
{
    if (m_ptyTerminal) {
        m_ptyTerminal->setAcceptingInput(accepting);
    }
}

void OutputPanel::focusInteractiveTerminal()
{
    if (m_ptyTerminal) {
        m_ptyTerminal->setFocus();
    }
}

void OutputPanel::setCollapsedNarrow(bool narrow)
{
    // Hoje sem efeito visual (o PID vive só no tooltip do badge); só rastreia o estado.
    m_headerNarrow = narrow;
}

int OutputPanel::collapsedHeaderWidth() const
{
    // Colapsado a linha inteira some: sobra só a margem do cabeçalho.
    return tk::space(1) * 2;
}

namespace {
bool s_toolsExpanded = false;
}

bool OutputPanel::toolsExpanded()
{
    return s_toolsExpanded;
}

void OutputPanel::setToolsExpanded(bool expanded)
{
    s_toolsExpanded = expanded;
    placeToolsDock();
}

bool OutputPanel::headerNeeded() const
{
    // Recolhido o painel, a barra é o que sobra dele; aberto, só há o que mostrar nela com mais de uma aba.
    return !m_bodyVisible || (m_tabBar && m_tabBar->count() >= 2 && !m_interactiveMode && !m_skipped);
}

void OutputPanel::setupToolsDock()
{
    m_toolsDock = new QWidget(this);
    m_toolsDock->setObjectName(QStringLiteral("outputToolsDock"));
    m_toolsDock->setAttribute(Qt::WA_StyledBackground, true);
    auto *layout = new QHBoxLayout(m_toolsDock);
    layout->setContentsMargins(tk::space(1) / 2, tk::space(1) / 2, tk::space(1) / 2, tk::space(1) / 2);
    layout->setSpacing(tk::space(1));

    m_pinnedExtras = new QWidget(m_toolsDock);
    m_pinnedExtras->setObjectName(QStringLiteral("outputPinnedActions"));
    auto *pinned = new QHBoxLayout(m_pinnedExtras);
    pinned->setContentsMargins(0, 0, 0, 0);
    pinned->setSpacing(tk::space(1));
    m_pinnedExtras->hide();
    layout->addWidget(m_pinnedExtras, 0, Qt::AlignVCenter);
    layout->addWidget(m_headerExtras, 0, Qt::AlignVCenter);

    m_toolsToggle = new QToolButton(m_toolsDock);
    m_toolsToggle->setObjectName(QStringLiteral("outputToolsToggle"));
    m_toolsToggle->setCursor(Qt::PointingHandCursor);
    m_toolsToggle->setFixedSize(tk::floatingButtonSize(), tk::floatingButtonSize());
    connect(m_toolsToggle, &QToolButton::clicked, this, [this]() { setToolsExpanded(!s_toolsExpanded); });
    layout->addWidget(m_toolsToggle, 0, Qt::AlignVCenter);
}

void OutputPanel::applyToolsStyle()
{
    if (!m_toolsDock) {
        return;
    }
    const bool floating = m_toolsFloating;
    bindTokenStyle(m_toolsDock, [floating]() {
        QColor bg(tk::surface2());
        // Opaca: aberta, ela passa por cima do texto da saída.
        // Flutuando é uma caixinha como a da busca; recolhida, o próprio botão é a caixinha.
        const QString box = floating && OutputPanel::toolsExpanded()
            ? QStringLiteral("background-color: rgba(%1,%2,%3,%4); border: 1px solid %5; border-radius: %6px;")
                  .arg(bg.red()).arg(bg.green()).arg(bg.blue()).arg(bg.alpha())
                  .arg(tk::borderColor()).arg(tk::radiusMd())
            : QStringLiteral("background: transparent; border: none;");
        return QStringLiteral(
            "QWidget#outputToolsDock { %1 }"
            "QWidget#outputPinnedActions { background: transparent; }"
            "QToolButton { border: none; border-radius: %2px; background: transparent; padding: 2px;"
            " min-width: 0px; min-height: 0px; }"
            "QToolButton:hover { background: %3; }"
            "QFrame#outputHeaderSeparator { background-color: %4; border: none; }")
            .arg(box).arg(tk::radiusSm()).arg(tk::hoverBg(), tk::borderColor());
    });

    const QString state = m_statusBadge->property("kaiState").toString();
    const QColor color(state == QLatin1String("running")   ? tk::infoFg()
                       : state == QLatin1String("success") ? tk::successFg()
                       : state == QLatin1String("error")   ? tk::errorFg()
                       : state == QLatin1String("skipped") ? tk::warningFg()
                                                           : tk::mutedFg());
    const bool expanded = s_toolsExpanded;
    // Mesmo botão flutuante dos hooks e das ações; dentro da caixa aberta ou da barra de abas, sem moldura própria.
    const bool boxed = floating && !expanded;
    bindTokenStyle(m_toolsToggle, [boxed]() {
        const QString frame = boxed
            ? QStringLiteral("background-color: %1; border: 1px solid %2;").arg(tk::surface2(), tk::borderColor())
            : QStringLiteral("background: transparent; border: 1px solid transparent;");
        // Tamanho também no QSS: o min-width/height da folha vale mais que o setFixedSize.
        return QStringLiteral("QToolButton { %1 border-radius: %2px; padding: 0px;"
                              " min-width: %4px; max-width: %4px; min-height: %4px; max-height: %4px; }"
                              "QToolButton:hover { background-color: %3; }")
            .arg(frame).arg(tk::radiusMdForHeight(tk::floatingButtonSize())).arg(tk::hoverBg())
            .arg(tk::floatingButtonSize() - 2);
    });
    m_toolsToggle->setIconSize(QSize(tk::floatingIconSize(), tk::floatingIconSize()));
    m_toolsToggle->setIcon(LucideIcons::icon(expanded ? QStringLiteral("chevron-right") : QStringLiteral("ellipsis"),
                                             color, tk::floatingIconSize()));
    const QString hint = utils::tr(expanded ? QStringLiteral("output.tools.collapse")
                                            : QStringLiteral("output.tools.expand"));
    m_toolsToggle->setToolTip(expanded ? hint : hint + QStringLiteral(" · ") + m_statusText);
}

int OutputPanel::floatingToolsInset() const
{
    return m_toolsDock && m_toolsFloating && !m_toolsDock->isHidden() ? m_toolsDock->height() + tk::space(1) : 0;
}

void OutputPanel::placeToolsDock()
{
    if (!m_toolsDock || !m_bodyStack || !m_header) {
        return;
    }
    const bool shown = m_bodyVisible && !m_kipMode && !m_emptyPageShown;
    m_toolsFloating = !headerNeeded();
    auto *headerLayout = static_cast<QHBoxLayout *>(m_header->layout());
    if (m_toolsFloating) {
        if (m_toolsDock->parentWidget() != this) {
            headerLayout->removeWidget(m_toolsDock);
            m_toolsDock->setParent(this);
        }
    } else if (headerLayout->indexOf(m_toolsDock) < 0) {
        headerLayout->addWidget(m_toolsDock, 0, Qt::AlignVCenter);
    }
    m_headerExtras->setVisible(s_toolsExpanded);
    const int pad = s_toolsExpanded ? tk::space(1) / 2 : 0;
    m_toolsDock->layout()->setContentsMargins(pad, pad, pad, pad);
    m_toolsDock->setVisible(shown);
    applyToolsStyle();
    m_toolsDock->layout()->invalidate();
    m_toolsDock->layout()->activate();
    if (m_toolsFloating) {
        m_toolsDock->adjustSize();
        // Mesma margem direita dos hooks e das ações (cobre a barra de rolagem).
        const int x = width() - m_toolsDock->width() - tk::space(3);
        m_toolsDock->move(qMax(tk::space(2), x), m_bodyStack->y() + tk::space(2));
        m_toolsDock->raise();
    }
    if (m_jsonView) {
        m_jsonView->setOverlayTopInset(floatingToolsInset());
    }
    repositionOutputSearchOverlay();
}

void OutputPanel::addPinnedHeaderWidget(QWidget *widget)
{
    if (!widget || !m_pinnedExtras) {
        return;
    }
    widget->setParent(m_pinnedExtras);
    m_pinnedExtras->layout()->addWidget(widget);
    m_pinnedExtras->show();
    placeToolsDock();
}

void OutputPanel::hideLogButtons()
{
    for (QToolButton *button : {m_clearButton, m_copyOutputButton, m_exportButton, m_saveNoteButton}) {
        button->hide();
    }
    for (QFrame *separator : m_headerExtras->findChildren<QFrame *>(QStringLiteral("outputHeaderSeparator"))) {
        separator->hide();
    }
    refreshHeaderExtrasWidth();
    placeToolsDock();
}

void OutputPanel::addHeaderWidget(QWidget *widget)
{
    if (!widget || !m_headerExtras) {
        return;
    }
    widget->setParent(m_headerExtras);
    auto *layout = qobject_cast<QHBoxLayout *>(m_headerExtras->layout());
    if (layout && m_statusBadge) {
        const int statusIndex = layout->indexOf(m_statusBadge);
        if (statusIndex >= 0) {
            layout->insertWidget(statusIndex, widget);
        } else {
            layout->addWidget(widget);
        }
    } else if (m_headerExtras->layout()) {
        m_headerExtras->layout()->addWidget(widget);
    }
    refreshHeaderExtrasWidth();
}

void OutputPanel::setBarHeight(int height)
{
    if (height <= 0 || height == m_barHeight) {
        return;
    }
    m_barHeight = height;
    m_headerHeight = height;
    if (m_header) {
        m_header->setFixedHeight(height);
    }
    if (m_inputFooter) {
        m_inputFooter->setFixedHeight(height);
    }
    applyHeaderRowHeight();
    updateTabVisibility();
}

void OutputPanel::applyHeaderRowHeight()
{
    if (!m_headerScroll) {
        return;
    }
    // Com overflow, a faixa ganha espaço PRÓPRIO abaixo da linha de abas, que
    // mantém a altura normal. Colapsado nunca há faixa.
    const bool overflowing = m_bodyVisible && m_headerOverflow && m_headerOverflow->overflowing();
    const int extra = overflowing
        ? OverflowIndicator::thickness() + kHeaderOverflowInset + kHeaderOverflowGap
        : 0;
    if (m_header) {
        m_header->setFixedHeight(m_barHeight + extra);
        if (auto *headerLayout = qobject_cast<QHBoxLayout *>(m_header->layout())) {
            headerLayout->setContentsMargins(tk::space(1), 0, tk::space(2), extra);
        }
    }
    const int rowHeight = m_barHeight;
    m_headerScroll->setFixedHeight(rowHeight);
    if (m_headerExtras) {
        m_headerExtras->setFixedHeight(rowHeight - tk::space(1));
    }
    if (m_tabBar) {
        applyTabBarStyle(m_tabBar, rowHeight);
    }
}

void OutputPanel::setHeaderActionsVisible(bool visible)
{
    // Colapsado: some a linha inteira (abas + ações + faixa) e fica só o botão de expandir.
    if (m_headerScroll) {
        m_headerScroll->setVisible(visible);
    }
    if (m_headerOverflow) {
        // Colapsado a faixa de overflow não pode reaparecer sozinha (o mínimo do painel "estoura" a linha oculta).
        m_headerOverflow->setSuppressed(!visible);
        if (!visible) {
            m_headerOverflow->hide();
        }
    }
}

void OutputPanel::refreshHeaderExtrasWidth()
{
    if (!m_headerExtras || !m_headerExtras->layout()) {
        return;
    }
    m_headerExtras->layout()->invalidate();
    m_headerExtras->layout()->activate();
    m_headerExtras->setFixedWidth(m_headerExtras->layout()->sizeHint().width());
    placeToolsDock();
}

void OutputPanel::applyHeaderStyle()
{
    if (!m_header) {
        return;
    }
    // Linha separadora entre o cabeçalho e o conteúdo; colapsado não há conteúdo.
    const QString separator = m_bodyVisible && !tk::borderless()
        ? QStringLiteral("border-bottom: 1px solid %1;").arg(tk::borderColor())
        : QStringLiteral("border-bottom: none;");
    bindTokenStyle(m_header, [=, this]() { return QStringLiteral(
        "QWidget#outputHeader { background: transparent; %1 }"
        "QToolButton { border: none; border-radius: %2px; background: transparent;"
        "padding: 2px;"
        "min-width: 1px;"
        "min-height: 0;"
        "}"
        "QToolButton:hover { background: %3; }"
        "QFrame#outputHeaderSeparator { background-color: %4; border: none; }")
        .arg(separator).arg(tk::radiusSm()).arg(tk::hoverBg()).arg(tk::borderColor()); });
}

} // namespace kai::ui
