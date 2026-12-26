#include "ui/features/output/hook-progress-overlay.h"

#include "ui/shared/hook-phase-chip.h"
#include "ui/shared/lucide-icons.h"
#include "ui/shared/table-utils.h"
#include "utils/design-tokens.h"
#include "utils/translation-manager.h"

#include <QEvent>
#include <QHBoxLayout>
#include <QLabel>
#include <QRegularExpression>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace kai::ui {
namespace tk = utils::tokens;

namespace {

QString formatElapsed(qint64 ms)
{
    if (ms < 0) return QString();
    if (ms < 60000) return QStringLiteral("%1s").arg(ms / 1000.0, 0, 'f', 1);
    return QStringLiteral("%1m %2s").arg(ms / 60000).arg((ms / 1000) % 60);
}

HookPhase phaseOf(engine::PipelineStage stage)
{
    if (stage == engine::PipelineStage::PreHooks) return HookPhase::Pre;
    if (stage == engine::PipelineStage::PostHooks) return HookPhase::Post;
    return HookPhase::Cleanup;
}

QLabel *plainLabel(const QString &text, const QString &color, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setStyleSheet(QStringLiteral("QLabel { background: transparent; border: none; color: %1; }").arg(color));
    return label;
}

} // namespace

HookProgressOverlay::HookProgressOverlay(QWidget *host, HookProgressStore *store)
    : QWidget(host)
    , m_store(store ? store : new HookProgressStore(this))
{
    connect(m_store, &HookProgressStore::changed, this, [this](const QString &mainId) {
        if (mainId == m_current) refresh();
    });
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    m_box = new QFrame(this);
    m_box->setObjectName(QStringLiteral("hookBox"));
    m_rows = new QVBoxLayout(m_box);
    m_rows->setContentsMargins(tk::space(2), tk::space(2), tk::space(2), tk::space(2));
    m_rows->setSpacing(tk::space(1));
    layout->addWidget(m_box);

    m_collapsedButton = new QToolButton(this);
    m_collapsedButton->setObjectName(QStringLiteral("hookCollapsedButton"));
    m_collapsedButton->setToolTip(utils::tr(QStringLiteral("hook_overlay.expand")));
    m_collapsedButton->setCursor(Qt::PointingHandCursor);
    m_collapsedButton->setFixedSize(tk::floatingButtonSize(), tk::floatingButtonSize());
    connect(m_collapsedButton, &QToolButton::clicked, this, [this]() {
        m_store->runs[m_current].expanded = true;
        emit m_store->changed(m_current);
    });
    layout->addWidget(m_collapsedButton, 0, Qt::AlignRight);

    m_tick = new QTimer(this);
    m_tick->setInterval(200);
    connect(m_tick, &QTimer::timeout, this, &HookProgressOverlay::updateTimes);

    host->installEventFilter(this);
    hide();
}

bool HookProgressOverlay::looksLikePrompt(const QString &text)
{
    // Um prompt fica sem quebra de linha no fim: "Senha:", "Continuar? [y/N]", "> ".
    static const QRegularExpression ansi(QStringLiteral("\x1b\\[[0-9;?]*[A-Za-z]"));
    QString clean = text;
    clean.remove(ansi);
    if (clean.endsWith(QLatin1Char('\n'))) return false;
    static const QRegularExpression prompt(
        QStringLiteral(R"((?:\?|:|>|\[[yYnN]/[yYnN]\]|\([yYnN]/[yYnN]\)|\(yes/no[^)]*\))[ \t]*$)"));
    return prompt.match(clean).hasMatch();
}

bool HookProgressOverlay::isActive(const Run &run)
{
    for (const Entry &e : run.entries) {
        if (e.state == engine::HookState::Running) return true;
        // Cleanup pendente espera o fim do processo (segundo plano): não segura a caixa aberta.
        if (e.state == engine::HookState::Pending && e.stage != engine::PipelineStage::Cleanup) return true;
    }
    return false;
}

void HookProgressOverlay::reset(const QString &mainId)
{
    m_store->runs.remove(mainId);
    emit m_store->changed(mainId);
}

void HookProgressOverlay::setHookState(const QString &mainId, const QString &hookId, const QString &name,
                                       engine::PipelineStage stage, engine::HookState state, bool needsInput, bool expand)
{
    Run &run = m_store->runs[mainId];
    Entry *entry = nullptr;
    for (Entry &e : run.entries) {
        if (e.hookId == hookId && e.stage == stage) entry = &e;
    }
    if (!entry) {
        run.entries.append(Entry{});
        entry = &run.entries.last();
        entry->hookId = hookId;
        entry->stage = stage;
    }
    entry->name = name;
    entry->interactive = needsInput;
    entry->expand = expand;
    entry->state = state;
    if (state == engine::HookState::Running) {
        entry->startedAt = QDateTime::currentDateTime();
        entry->elapsedMs = -1;
        // Recolhido por padrão: só abre quem pede resposta ou foi marcado para mostrar a execução.
        if (needsInput || expand) run.expanded = true;
    } else {
        entry->prompting = false;
        if (entry->startedAt.isValid()) entry->elapsedMs = entry->startedAt.msecsTo(QDateTime::currentDateTime());
    }
    emit m_store->changed(mainId);
}

void HookProgressOverlay::finishRun(const QString &mainId)
{
    auto it = m_store->runs.find(mainId);
    if (it == m_store->runs.end()) return;
    for (Entry &e : it->entries) {
        const bool unreached = e.state == engine::HookState::Pending && e.stage != engine::PipelineStage::Cleanup;
        if (unreached || e.state == engine::HookState::Running) e.state = engine::HookState::Skipped;
    }
    emit m_store->changed(mainId);
}

void HookProgressOverlay::noteOutput(const QString &hookId, const QString &text)
{
    if (text.isEmpty()) return;
    QStringList changed;
    for (auto it = m_store->runs.begin(); it != m_store->runs.end(); ++it) {
        for (Entry &e : it->entries) {
            if (e.hookId != hookId || e.state != engine::HookState::Running) continue;
            const bool prompting = looksLikePrompt(text);
            if (prompting != e.prompting) {
                e.prompting = prompting;
                if (prompting) it->expanded = true;
                changed << it.key();
            }
        }
    }
    for (const QString &mainId : std::as_const(changed)) emit m_store->changed(mainId);
}

void HookProgressOverlay::showCommand(const QString &commandId)
{
    if (m_current == commandId) return;
    m_current = commandId;
    refresh();
}

void HookProgressOverlay::refresh()
{
    const auto it = m_store->runs.constFind(m_current);
    if (it == m_store->runs.constEnd() || it->entries.isEmpty()) {
        m_tick->stop();
        hide();
        return;
    }
    m_expanded = it->expanded;
    rebuild();
    m_box->setVisible(m_expanded);
    m_collapsedButton->setVisible(!m_expanded);
    if (isActive(*it)) {
        m_tick->start();
    } else {
        m_tick->stop();
    }
    show();
    reposition();
    raise();
    // A barra flutuante da saída aparece e some por baixo (troca de aba): a posição é conferida de novo em seguida.
    QTimer::singleShot(0, this, [this]() { if (!isHidden()) { reposition(); raise(); } });
}

void HookProgressOverlay::rebuild()
{
    m_timeLabels.clear();
    while (QLayoutItem *item = m_rows->takeAt(0)) {
        if (QWidget *w = item->widget()) {
            w->hide();
            w->deleteLater();
        }
        delete item;
    }
    setStyleSheet(QStringLiteral(
        "QFrame#hookBox { background-color: %1; border: 1px solid %2; border-radius: %3px; }"
        "QToolButton#hookCollapsedButton { background-color: %1; border: 1px solid %2; border-radius: %4px;"
        " padding: 0px; min-width: %5px; max-width: %5px; min-height: %5px; max-height: %5px; }")
        .arg(tk::surface2(), tk::borderColor()).arg(tk::radiusLg())
        .arg(tk::radiusMdForHeight(tk::floatingButtonSize()))
        .arg(tk::floatingButtonSize() - 2));

    const Run run = m_store->runs.value(m_current);
    QString worst = tk::successFg();
    for (const Entry &e : run.entries) {
        if (e.state == engine::HookState::Failed) worst = tk::errorFg();
    }
    m_collapsedButton->setIcon(LucideIcons::icon(QStringLiteral("hook"), QColor(isActive(run) ? tk::infoFg() : worst), tk::floatingIconSize()));
    m_collapsedButton->setIconSize(QSize(tk::floatingIconSize(), tk::floatingIconSize()));

    auto *header = new QWidget(m_box);
    header->setStyleSheet(QStringLiteral("background: transparent;"));
    auto *headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(tk::space(1), 0, 0, 0);
    headerLayout->addWidget(plainLabel(utils::tr(QStringLiteral("hook_overlay.title")), tk::mutedFg(), header), 1);
    auto *collapse = makeIconButton(header, QStringLiteral("minimize-2"),
                                    utils::tr(QStringLiteral("hook_overlay.collapse")), QColor(tk::mutedFg()));
    connect(collapse, &QToolButton::clicked, this, [this]() {
        m_store->runs[m_current].expanded = false;
        QTimer::singleShot(0, this, [this]() { emit m_store->changed(m_current); });
    });
    headerLayout->addWidget(collapse);
    m_rows->addWidget(header);
    header->show(); // sem isso o tamanho da caixa é calculado sem as linhas

    for (const Entry &e : run.entries) {
        auto *row = new QWidget(m_box);
        row->setStyleSheet(QStringLiteral("background: transparent;"));
        auto *column = new QVBoxLayout(row);
        column->setContentsMargins(tk::space(1), 0, 0, 0);
        column->setSpacing(0);
        auto *line = new QHBoxLayout();
        line->setSpacing(tk::space(2));

        QString icon = QStringLiteral("clock");
        QString color = tk::mutedFg();
        switch (e.state) {
        case engine::HookState::Running: icon = QStringLiteral("loader"); color = tk::infoFg(); break;
        case engine::HookState::Done: icon = QStringLiteral("check"); color = tk::successFg(); break;
        case engine::HookState::Failed: icon = QStringLiteral("x"); color = tk::errorFg(); break;
        case engine::HookState::Detached: icon = QStringLiteral("arrow-up-right"); color = tk::mutedFg(); break;
        case engine::HookState::Skipped: icon = QStringLiteral("skip-forward"); break;
        case engine::HookState::Pending: break;
        }
        auto *status = plainLabel(QString(), color, row);
        status->setPixmap(LucideIcons::icon(icon, QColor(color), 14).pixmap(14, 14));
        line->addWidget(status);
        auto *name = plainLabel(e.name, tk::fg(), row);
        name->setToolTip(e.name);
        name->setMinimumWidth(1);
        name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        name->ensurePolished();
        name->setText(name->fontMetrics().elidedText(e.name, Qt::ElideRight,
                                                     qMax(80, boxWidth() - tk::space(28))));
        line->addWidget(name, 1);

        // Segunda linha, com folga: fase e relógio.
        auto *details = new QHBoxLayout();
        details->setContentsMargins(tk::space(6), 0, 0, tk::space(1));
        details->setSpacing(tk::space(2));
        details->addWidget(makeHookPhaseChip(phaseOf(e.stage), row), 0, Qt::AlignVCenter);
        details->addSpacing(tk::space(2));
        auto *clock = plainLabel(QString(), tk::mutedFg(), row);
        auto *time = plainLabel(formatElapsed(e.elapsedMs), tk::mutedFg(), row);
        if (e.stage != engine::PipelineStage::Cleanup && e.state != engine::HookState::Pending) { // cleanup: sem tempo
            clock->setPixmap(LucideIcons::icon(QStringLiteral("clock"), QColor(tk::mutedFg()), 12).pixmap(12, 12));
        }
        details->addWidget(clock, 0, Qt::AlignVCenter);
        details->addWidget(time, 0, Qt::AlignVCenter);
        details->addStretch(1);
        m_timeLabels << time;
        const bool wantsSkip = e.state == engine::HookState::Running && e.stage != engine::PipelineStage::Cleanup
            && (e.interactive || e.prompting || e.expand);
        if (wantsSkip) {
            auto *skip = makeIconButton(row, QStringLiteral("skip-forward"),
                                        utils::tr(QStringLiteral("hook_overlay.skip")), QColor(tk::warningFg()));
            skip->setObjectName(QStringLiteral("hookSkipButton"));
            connect(skip, &QToolButton::clicked, this, [this, id = e.hookId]() { emit skipRequested(id); });
            line->addWidget(skip);
        }
        // Cleanup roda destacado: não há saída dele, então o botão leva ao comando.
        const bool cleanup = e.stage == engine::PipelineStage::Cleanup;
        auto *open = makeIconButton(row, QStringLiteral("external-link"),
                                    utils::tr(cleanup ? QStringLiteral("hook_overlay.show_command")
                                                      : QStringLiteral("hook_overlay.open")),
                                    QColor(tk::mutedFg()));
        open->setObjectName(QStringLiteral("hookOpenButton"));
        open->setEnabled(cleanup || e.state != engine::HookState::Pending);
        connect(open, &QToolButton::clicked, this, [this, cleanup, id = e.hookId]() {
            if (cleanup) {
                emit commandRequested(id);
            } else {
                emit openRequested(id);
            }
        });
        line->addWidget(open);
        column->addLayout(line);
        column->addLayout(details);

        if (e.state == engine::HookState::Running && (e.prompting || e.interactive)) {
            column->addWidget(plainLabel(utils::tr(QStringLiteral("hook_overlay.needs_input")), tk::warningFg(), row));
        }
        m_rows->addWidget(row);
        row->show();
    }
    updateTimes();
}

void HookProgressOverlay::updateTimes()
{
    const Run run = m_store->runs.value(m_current);
    for (int i = 0; i < run.entries.size() && i < m_timeLabels.size(); ++i) {
        const Entry &e = run.entries.at(i);
        if (e.state == engine::HookState::Running) {
            m_timeLabels.at(i)->setText(formatElapsed(e.startedAt.msecsTo(QDateTime::currentDateTime())));
        }
    }
}

int HookProgressOverlay::boxWidth() const
{
    const QWidget *host = parentWidget();
    return qMin(360, host ? host->width() - tk::space(6) : 360);
}

bool isFloatingBar(const QWidget *w)
{
    const QString name = w->objectName();
    return name == QLatin1String("outputSearchOverlay") || name == QLatin1String("jsonOverlayBar")
        || name == QLatin1String("outputToolsDock")
        || name == QLatin1String("kipDetachButton");
}

// Abaixo da barra flutuante que a saída da vez mostrar (busca do texto/formatado, controles do JSON, destacar do KIP).
int floatingBarsBottom(const QWidget *host)
{
    int bottom = 0;
    const auto widgets = host->findChildren<QWidget *>();
    for (const QWidget *w : widgets) {
        if (isFloatingBar(w) && w->isVisibleTo(host)) {
            bottom = qMax(bottom, w->mapTo(host, QPoint(0, w->height())).y());
        }
    }
    return bottom > 0 ? bottom + tk::space(1) : tk::space(24);
}

int HookProgressOverlay::topOffset() const
{
    return floatingBarsBottom(parentWidget());
}

// As barras surgem e somem sem avisar o overlay (a busca só aparece quando há saída): observa Show/Hide/Resize delas.
void HookProgressOverlay::watchBars()
{
    const auto widgets = parentWidget()->findChildren<QWidget *>();
    for (QWidget *w : widgets) {
        if (isFloatingBar(w)) w->installEventFilter(this);
    }
}

void HookProgressOverlay::reposition()
{
    QWidget *host = parentWidget();
    if (!host) return;
    watchBars();
    const int width = m_expanded ? boxWidth() : m_collapsedButton->width();
    setFixedWidth(qMax(width, m_collapsedButton->width()));
    m_rows->activate();
    m_box->updateGeometry();
    layout()->invalidate();
    layout()->activate();
    setFixedHeight(sizeHint().height());
    move(host->width() - this->width() - tk::space(3), topOffset());
}

bool HookProgressOverlay::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == parentWidget() && event->type() == QEvent::Resize && !isHidden()) reposition();
    if (watched != parentWidget() && watched != this && !isHidden()) {
        const QEvent::Type t = event->type();
        if (t == QEvent::Show || t == QEvent::Hide || t == QEvent::Resize || t == QEvent::Move) {
            QTimer::singleShot(0, this, [this]() { if (!isHidden()) { reposition(); raise(); } });
        }
    }
    return QWidget::eventFilter(watched, event);
}

} // namespace kai::ui
