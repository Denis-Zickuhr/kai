#include "ui/features/screenshot/capture-toolbar.h"

#include <QApplication>
#include <QFontComboBox>
#include <QMouseEvent>
#include <QClipboard>
#include <QColorDialog>
#include <QFileDialog>
#include <QImageReader>
#include <QPointer>
#include <QThreadPool>
#include <QCursor>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QSignalBlocker>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>

#include <functional>

#include "ui/features/screenshot/capture-overlay.h"
#include "ui/features/screenshot/capture-session.h"
#include "ui/features/screenshot/stamp-picker-popup.h"
#include "ui/shared/combo-popup-filter.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/last-directory.h"
#include "utils/translation-manager.h"

namespace kai::ui {

namespace tk = utils::tokens;
using Tool = engine::AnnotationTool;

namespace {

QIcon swatchIcon(const QColor &color)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QColor(tk::borderColor()));
    painter.setBrush(color);
    painter.drawRoundedRect(QRectF(1, 1, 14, 14), tk::radiusSm(), tk::radiusSm());
    return QIcon(pixmap);
}

// O ícone do retângulo preenchido: um quadrado de verdade, mesmo com o raio do tema grande o bastante para
// virar bolinha num swatch de 16 px.
QIcon filledIcon(const QColor &color)
{
    QPixmap pixmap(16, 16);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRoundedRect(QRectF(2, 2, 12, 12), qMin<double>(tk::radiusSm(), 2.0), qMin<double>(tk::radiusSm(), 2.0));
    return QIcon(pixmap);
}

// Texto legível sobre a cor de destaque.
QColor onAccent()
{
    return qGray(QColor(tk::accent()).rgb()) > 150 ? QColor(Qt::black) : QColor(Qt::white);
}

// O ícone da ferramenta ligada usa a cor que contrasta com o fundo de destaque.
QIcon toolIcon(const QString &name)
{
    QIcon icon = LucideIcons::icon(name, QColor(tk::fg()), 18);
    icon.addPixmap(LucideIcons::icon(name, onAccent(), 18).pixmap(18, 18), QIcon::Normal, QIcon::On);
    return icon;
}

QString panelStyle(const QString &name)
{
    return QStringLiteral(
        "QWidget#%1 { background: %2; border: 1px solid %3; border-radius: %4px; }"
        "QWidget#%1 QToolButton { background: transparent; border: none; border-radius: %5px; padding: 4px; }"
        "QWidget#%1 QToolButton:hover { background: %6; }"
        "QWidget#%1 QToolButton:checked { background: %7; }"
        "QWidget#%1 QComboBox { background: %2; color: %9; border: 1px solid %3; border-radius: %5px; padding: 2px 4px; }"
        "QWidget#%1 QLabel { background: transparent; color: %8; }"
        "QWidget#%1 QSpinBox { background: %2; color: %9; border: 1px solid %3; border-radius: %5px; padding: 2px 4px; }")
        .arg(name, tk::surface2(), tk::borderColor())
        // Tetos pela altura das barras (~36 px) e dos botões (~26 px): raio maior que a metade o QSS ignora.
        .arg(qMin(tk::radiusLg(), 16))
        .arg(tk::radiusMdForHeight(26))
        .arg(tk::hoverBg(), tk::accent(), tk::mutedFg(), tk::fg())
        + QStringLiteral("QWidget#%1 QToolButton { color: %2; }").arg(name, tk::fg());
}

} // namespace

QToolButton *CaptureToolbar::button(const QString &icon, const QString &tipKey, const QString &objectName)
{
    auto *b = new QToolButton(this);
    b->setObjectName(objectName);
    if (!icon.isEmpty()) b->setIcon(toolIcon(icon));
    b->setIconSize(QSize(18, 18));
    b->setToolTip(utils::tr(tipKey));
    b->setFocusPolicy(Qt::NoFocus); // o teclado continua no overlay
    b->setCursor(Qt::PointingHandCursor);
    layout()->addWidget(b);
    return b;
}

CaptureToolbar::CaptureToolbar(CaptureSession *session, QWidget *parent) : QWidget(parent), m_session(session)
{
    setObjectName(QStringLiteral("captureToolbar"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(panelStyle(QStringLiteral("captureToolbar")));
    setCursor(Qt::ArrowCursor);
    auto *row = new QHBoxLayout(this);
    row->setContentsMargins(6, 4, 6, 4);
    row->setSpacing(2);

    struct Spec {
        Tool tool;
        const char *icon;
        const char *key;
    };
    // Chaves: screenshot.tool.pencil|line|arrow|rect|filled|ellipse|marker|text|counter|pixelate|blur|invert|picker
    const Spec specs[] = {
        {Tool::Pencil, "pencil", "pencil"}, {Tool::Line, "minus", "line"}, {Tool::Arrow, "arrow-up-right", "arrow"},
        {Tool::Rect, "square", "rect"}, {Tool::FilledRect, "", "filled"}, {Tool::Ellipse, "circle", "ellipse"},
        {Tool::Marker, "highlighter", "marker"}, {Tool::Text, "type", "text"}, {Tool::Counter, "list-ordered", "counter"},
        {Tool::Pixelate, "grid-3x3", "pixelate"}, {Tool::Blur, "droplets", "blur"}, {Tool::Invert, "contrast", "invert"},
        {Tool::Picker, "pipette", "picker"}};
    for (const Spec &spec : specs) {
        const QString key = QString::fromLatin1(spec.key);
        QToolButton *b = button(QString::fromLatin1(spec.icon), QStringLiteral("screenshot.tool.") + key,
                                QStringLiteral("captureTool_") + key);
        if (spec.tool == Tool::FilledRect) {
            QIcon filled = filledIcon(QColor(tk::fg()));
            filled.addPixmap(filledIcon(onAccent()).pixmap(16, 16), QIcon::Normal, QIcon::On);
            b->setIcon(filled);
        }
        b->setCheckable(true);
        const Tool tool = spec.tool;
        connect(b, &QToolButton::clicked, this, [this, tool]() {
            m_session->setTool(m_session->tool() == tool ? Tool::Select : tool);
        });
        m_tools.insert(static_cast<int>(tool), b);
    }
    m_stamp = button(QStringLiteral("stamp"), QStringLiteral("screenshot.tool.stamp"), QStringLiteral("captureTool_stamp"));
    m_stamp->setCheckable(true);
    connect(m_stamp, &QToolButton::clicked, this, [this]() {
        m_session->setTool(Tool::Stamp);
        showStampPicker();
    });
    m_tools.insert(static_cast<int>(Tool::Stamp), m_stamp);
    m_image = button(QStringLiteral("image"), QStringLiteral("screenshot.tool.image"), QStringLiteral("captureImage"));
    connect(m_image, &QToolButton::clicked, this, &CaptureToolbar::showImageMenu);
    m_color = button(QString(), QStringLiteral("screenshot.tool.color"), QStringLiteral("captureColor"));
    connect(m_color, &QToolButton::clicked, this, &CaptureToolbar::showColorPopup);
    m_undo = button(QStringLiteral("undo-2"), QStringLiteral("screenshot.tool.undo"), QStringLiteral("captureUndo"));
    connect(m_undo, &QToolButton::clicked, this, [this]() { m_session->undo(); });
    m_redo = button(QStringLiteral("redo-2"), QStringLiteral("screenshot.tool.redo"), QStringLiteral("captureRedo"));
    connect(m_redo, &QToolButton::clicked, this, [this]() { m_session->redo(); });
    auto *copy = button(QStringLiteral("copy"), QStringLiteral("screenshot.tool.copy"), QStringLiteral("captureCopy"));
    connect(copy, &QToolButton::clicked, this, [this]() { m_session->request(CaptureAction::Copy); });
    auto *save = button(QStringLiteral("save"), QStringLiteral("screenshot.tool.save"), QStringLiteral("captureSave"));
    connect(save, &QToolButton::clicked, this, [this]() { m_session->request(CaptureAction::Save); });
    auto *ocr = button(QStringLiteral("scan-line"), QStringLiteral("screenshot.tool.ocr"), QStringLiteral("captureOcr"));
    connect(ocr, &QToolButton::clicked, this, [this]() { m_session->request(CaptureAction::Ocr); });
    auto *pin = button(QStringLiteral("pin"), QStringLiteral("screenshot.tool.pin"), QStringLiteral("capturePin"));
    connect(pin, &QToolButton::clicked, this, [this]() { m_session->request(CaptureAction::Pin); });
    auto *open = button(QStringLiteral("external-link"), QStringLiteral("screenshot.tool.open"), QStringLiteral("captureOpen"));
    connect(open, &QToolButton::clicked, this, [this]() { m_session->request(CaptureAction::Open); });
    auto *close = button(QStringLiteral("x"), QStringLiteral("screenshot.tool.close"), QStringLiteral("captureClose"));
    connect(close, &QToolButton::clicked, this, [this]() { m_session->cancel(); });
    refresh();
    if (m_session->settings().sidePanelOpen) toggleSidePanel();
}

void CaptureToolbar::refresh()
{
    for (auto it = m_tools.constBegin(); it != m_tools.constEnd(); ++it) {
        it.value()->setChecked(it.key() == static_cast<int>(m_session->tool()));
    }
    m_color->setIcon(swatchIcon(m_session->color()));
    m_undo->setEnabled(m_session->document().canUndo());
    m_redo->setEnabled(m_session->document().canRedo());
    if (m_panel) {
        const QSignalBlocker a(m_thickness), b(m_opacity);
        m_thickness->setValue(m_session->thickness());
        m_opacity->setValue(qRound(m_session->opacity() * 100));
    }
}

void CaptureToolbar::toggleSidePanel()
{
    if (m_panel) {
        m_panel->setVisible(!m_panel->isVisible());
        if (m_panel->isVisible()) m_panel->raise();
        return;
    }
    // O painel fica no overlay, encostado à esquerda.
    m_panel = new QWidget(parentWidget());
    m_panel->setObjectName(QStringLiteral("captureSidePanel"));
    m_panel->setAttribute(Qt::WA_StyledBackground, true);
    m_panel->setStyleSheet(panelStyle(QStringLiteral("captureSidePanel")));
    // Arrasta pelo fundo, pelos rótulos e pela alça; os controles continuam com o cursor normal.
    m_panel->setCursor(Qt::SizeAllCursor);
    m_panel->installEventFilter(this);
    auto *column = new QVBoxLayout(m_panel);
    column->setContentsMargins(10, 4, 10, 10);
    auto *grip = new QLabel(m_panel);
    grip->setPixmap(LucideIcons::icon(QStringLiteral("grip-horizontal"), QColor(tk::mutedFg()), 14).pixmap(14, 14));
    grip->setAlignment(Qt::AlignCenter);
    column->addWidget(grip);
    column->addWidget(new QLabel(utils::tr(QStringLiteral("settings.screenshot.thickness")), m_panel));
    m_thickness = new QSpinBox(m_panel);
    m_thickness->setRange(1, core::ScreenshotSettings::kMaxThickness);
    m_thickness->setValue(m_session->thickness());
    m_thickness->setFocusPolicy(Qt::ClickFocus);
    connect(m_thickness, &QSpinBox::valueChanged, m_session, &CaptureSession::setThickness);
    m_thickness->setCursor(Qt::ArrowCursor);
    column->addWidget(m_thickness);
    column->addWidget(new QLabel(utils::tr(QStringLiteral("screenshot.tool.opacity")), m_panel));
    m_opacity = new QSlider(Qt::Horizontal, m_panel);
    m_opacity->setRange(10, 100);
    m_opacity->setValue(qRound(m_session->opacity() * 100));
    m_opacity->setFocusPolicy(Qt::NoFocus);
    connect(m_opacity, &QSlider::valueChanged, this, [this](int v) { m_session->setOpacity(v / 100.0); });
    m_opacity->setCursor(Qt::ArrowCursor);
    column->addWidget(m_opacity);
    auto *color = new QToolButton(m_panel);
    color->setText(utils::tr(QStringLiteral("screenshot.tool.color")));
    color->setFocusPolicy(Qt::NoFocus);
    connect(color, &QToolButton::clicked, this, &CaptureToolbar::showColorPopup);
    color->setCursor(Qt::PointingHandCursor);
    column->addWidget(color);
    m_panel->adjustSize();
    m_panel->move(12, 12);
    m_panel->show();
    m_panel->raise();
}

bool CaptureToolbar::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_panel) return QWidget::eventFilter(watched, event);
    const auto type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease) {
        return QWidget::eventFilter(watched, event);
    }
    // Consumido sempre: um clique no painel não pode virar seleção ou desenho no overlay.
    auto *mouse = static_cast<QMouseEvent *>(event);
    if (type == QEvent::MouseButtonPress && mouse->button() == Qt::LeftButton) {
        m_panelGrab = mouse->position().toPoint();
    } else if (type == QEvent::MouseMove && (mouse->buttons() & Qt::LeftButton)) {
        const QPoint target = m_panel->pos() + mouse->position().toPoint() - m_panelGrab;
        const QWidget *host = m_panel->parentWidget();
        m_panel->move(qBound(0, target.x(), qMax(0, host->width() - m_panel->width())),
                      qBound(0, target.y(), qMax(0, host->height() - m_panel->height())));
    }
    return true;
}

namespace {

// O contorno da moldura, na proporção dela, para reconhecer o formato de relance.
QIcon frameIcon(const QString &frame, const QColor &color)
{
    QPixmap pixmap(18, 18);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(color, 1.5));
    painter.setBrush(Qt::NoBrush);
    const double aspect = frame == QLatin1String("original") ? 1.0 : engine::frameAspect(frame, QSizeF(1, 1));
    const double w = aspect >= 1 ? 14 : 14 * aspect, h = aspect >= 1 ? 14 / aspect : 14;
    const QRectF box(9 - w / 2, 9 - h / 2, w, h);
    if (frame == QLatin1String("circle")) painter.drawEllipse(box);
    else painter.drawRoundedRect(box, qMin(tk::radiusSm(), 2), qMin(tk::radiusSm(), 2));
    return QIcon(pixmap);
}

} // namespace

void CaptureToolbar::showImageMenu()
{
    auto *popup = new QFrame(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setObjectName(QStringLiteral("captureImageMenu"));
    makeRoundedPopup(popup);
    popup->setStyleSheet(panelStyle(QStringLiteral("captureImageMenu"))
        + QStringLiteral("QWidget#captureImageMenu QToolButton { padding: 6px 10px; text-align: left; }"
                         "QWidget#captureImageMenu QToolButton:checked { color: %1; }"
                         "QWidget#captureImageMenu QToolButton:disabled { color: %2; }"
                         "QWidget#captureImageMenu QLabel { font-size: 10px; padding: 6px 10px 2px 10px; }"
                         "QWidget#captureImageMenu QFrame#captureImageSep { background: %3; max-height: 1px; border: none; }")
              .arg(onAccent().name(), tk::mutedFg(), tk::borderColor()));
    auto *column = new QVBoxLayout(popup);
    column->setContentsMargins(6, 6, 6, 6);
    column->setSpacing(1);
    const auto row = [&](const QIcon &icon, const QString &text, bool checked, bool enabled, auto action) {
        auto *b = new QToolButton(popup);
        b->setIcon(icon);
        b->setIconSize(QSize(18, 18));
        b->setText(text);
        b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        b->setMinimumWidth(190);
        b->setCheckable(checked);
        b->setChecked(checked);
        b->setEnabled(enabled);
        b->setCursor(Qt::PointingHandCursor);
        connect(b, &QToolButton::clicked, popup, [popup, action]() {
            popup->close();
            action();
        });
        column->addWidget(b);
    };
    const auto section = [&](const QString &key) {
        auto *sep = new QFrame(popup);
        sep->setObjectName(QStringLiteral("captureImageSep"));
        column->addWidget(sep);
        column->addWidget(new QLabel(utils::tr(key).toUpper(), popup));
    };
    const QColor fg(tk::fg());
    row(toolIcon(QStringLiteral("clipboard-paste")), utils::tr(QStringLiteral("screenshot.image.paste")), false, true,
        [this]() { pasteImage(); });
    row(toolIcon(QStringLiteral("upload")), utils::tr(QStringLiteral("screenshot.image.upload")), false, true,
        [this]() { pickImageFile(); });
    section(QStringLiteral("screenshot.tool.frame"));
    for (const QString &frame : engine::imageFrames()) {
        QIcon icon = frameIcon(frame, fg);
        icon.addPixmap(frameIcon(frame, onAccent()).pixmap(18, 18), QIcon::Normal, QIcon::On);
        row(icon, utils::tr(QStringLiteral("screenshot.frame.") + frame), frame == m_session->imageFrame(), true,
            [this, frame]() { m_session->setImageFrame(frame); });
    }
    section(QStringLiteral("screenshot.image.resize"));
    const bool selected = m_session->imageSelected();
    row(toolIcon(QStringLiteral("maximize")), utils::tr(QStringLiteral("screenshot.image.fit")), false, selected,
        [this]() { m_session->fitSelectedImage(); });
    row(toolIcon(QStringLiteral("image")), utils::tr(QStringLiteral("screenshot.image.original_size")), false, selected,
        [this]() { m_session->resetSelectedImageSize(); });
    popup->adjustSize();
    popup->move(mapToGlobal(QPoint(m_image->x(), -popup->height() - 4)));
    popup->show();
}

void CaptureToolbar::pasteImage()
{
    if (m_session->pasteImage()) return;
    if (auto *overlay = qobject_cast<CaptureOverlay *>(window())) {
        overlay->setMessage(utils::tr(QStringLiteral("screenshot.image.clipboard_empty")));
    }
}

namespace {

// Lê o arquivo numa thread do pool e entrega a imagem na thread da interface.
class ImageLoad : public QRunnable {
public:
    ImageLoad(const QString &path, QPointer<CaptureToolbar> toolbar, std::function<void(const QImage &)> done)
        : m_path(path), m_toolbar(toolbar), m_done(std::move(done)) {}
    void run() override
    {
        const QImage image = QImageReader(m_path).read();
        QMetaObject::invokeMethod(m_toolbar.data(), [done = m_done, image]() { done(image); }, Qt::QueuedConnection);
    }

private:
    QString m_path;
    QPointer<CaptureToolbar> m_toolbar;
    std::function<void(const QImage &)> m_done;
};

} // namespace

void CaptureToolbar::pickImageFile()
{
    // O diálogo nativo do sistema, como no resto do Kai.
    auto *dialog = new QFileDialog(window(), utils::tr(QStringLiteral("screenshot.tool.upload_image")),
                                   utils::LastDirectory::startFor(QString()));
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setFileMode(QFileDialog::ExistingFile);
    dialog->setNameFilter(utils::tr(QStringLiteral("screenshot.image.filter")));
    connect(dialog, &QFileDialog::fileSelected, this, [this](const QString &path) {
        if (path.isEmpty()) return;
        utils::LastDirectory::remember(path);
        QThreadPool::globalInstance()->start(new ImageLoad(path, this, [this](const QImage &image) {
            if (m_session->addImage(image)) return;
            if (auto *overlay = qobject_cast<CaptureOverlay *>(window())) {
                overlay->setMessage(utils::tr(QStringLiteral("screenshot.image.unreadable")));
            }
        }));
    });
    if (auto *overlay = qobject_cast<CaptureOverlay *>(window())) overlay->releaseForPopup(dialog);
#ifndef Q_OS_WIN
    // No Windows o diálogo fica acima da janela dona. Nos outros, o overlay (sempre no topo, e no X11 fora do
    // gerenciador de janelas) o cobriria: sai da frente enquanto se escolhe.
    QVector<QPointer<QWidget>> hidden;
    for (QWidget *top : QApplication::allWidgets()) {
        if (qobject_cast<CaptureOverlay *>(top) && top->isVisible()) hidden.append(top);
    }
    for (const QPointer<QWidget> &overlay : std::as_const(hidden)) overlay->hide();
    connect(dialog, &QFileDialog::finished, this, [hidden]() {
        for (const QPointer<QWidget> &overlay : hidden) {
            if (overlay) overlay->show();
        }
    });
#endif
    dialog->open();
}

void CaptureToolbar::refreshTextBar(const QRect &anchor)
{
    const auto text = m_session->focusedText();
    if (!text && m_session->tool() != Tool::Text) {
        if (m_textBar) m_textBar->hide();
        return;
    }
    if (!m_textBar) {
        m_textBar = new QWidget(parentWidget());
        m_textBar->setObjectName(QStringLiteral("captureTextBar"));
        m_textBar->setAttribute(Qt::WA_StyledBackground, true);
        m_textBar->setStyleSheet(panelStyle(QStringLiteral("captureTextBar")));
        m_textBar->setCursor(Qt::ArrowCursor);
        auto *row = new QHBoxLayout(m_textBar);
        row->setContentsMargins(8, 4, 8, 4);
        m_font = new QFontComboBox(m_textBar);
        m_font->setObjectName(QStringLiteral("captureFont"));
        m_font->setFocusPolicy(Qt::NoFocus);
        m_font->setToolTip(utils::tr(QStringLiteral("screenshot.tool.font")));
        m_font->setFixedWidth(200);
        connect(m_font, &QFontComboBox::currentFontChanged, this,
                [this](const QFont &font) { m_session->setTextFontFamily(font.family()); });
        row->addWidget(m_font);
        m_textSize = new QSpinBox(m_textBar);
        m_textSize->setObjectName(QStringLiteral("captureFontSize"));
        m_textSize->setRange(8, 300);
        m_textSize->setSuffix(QStringLiteral(" px"));
        m_textSize->setSingleStep(2);
        m_textSize->setFocusPolicy(Qt::NoFocus);
        m_textSize->setToolTip(utils::tr(QStringLiteral("screenshot.tool.font_size")));
        connect(m_textSize, &QSpinBox::valueChanged, m_session, &CaptureSession::setTextSize);
        row->addWidget(m_textSize);
    }
    {
        const QSignalBlocker a(m_font), b(m_textSize);
        const QString family = text ? text->font : m_session->textFontFamily();
        m_font->setCurrentFont(family.isEmpty() ? QFont() : QFont(family));
        m_textSize->setValue(text ? text->fontSize : m_session->textSize());
    }
    m_textBar->adjustSize();
    const QWidget *host = parentWidget();
    // Junto da barra de ferramentas (acima ou abaixo), ou no topo quando ainda não há seleção.
    int x = anchor.isNull() ? (host->width() - m_textBar->width()) / 2 : anchor.right() - m_textBar->width();
    int y = anchor.isNull() ? 16 : anchor.bottom() + 6;
    if (!anchor.isNull() && y + m_textBar->height() > host->height()) y = anchor.top() - m_textBar->height() - 6;
    m_textBar->move(qBound(0, x, qMax(0, host->width() - m_textBar->width())), qMax(0, y));
    m_textBar->show();
    m_textBar->raise();
}

void CaptureToolbar::showStampPicker()
{
    auto *popup = new StampPickerPopup(this);
    connect(popup, &StampPickerPopup::picked, m_session, &CaptureSession::setStamp);
    if (auto *overlay = qobject_cast<CaptureOverlay *>(window())) overlay->releaseForPopup(popup);
    const QPoint anchor = m_stamp->isVisible() ? mapToGlobal(QPoint(m_stamp->x(), -popup->height() - 4))
                                               : QCursor::pos();
    popup->move(anchor);
    popup->show();
}

// Cores do tema, básicas e recentes; "Personalizada…" abre o seletor do sistema.
void CaptureToolbar::showColorPopup()
{
    auto *popup = new QFrame(this, Qt::Popup);
    popup->setAttribute(Qt::WA_DeleteOnClose);
    popup->setObjectName(QStringLiteral("captureColorPopup"));
    makeRoundedPopup(popup);
    popup->setStyleSheet(panelStyle(QStringLiteral("captureColorPopup")));
    auto *grid = new QGridLayout(popup);
    grid->setContentsMargins(8, 8, 8, 8);
    grid->setSpacing(4);
    int index = 0;
    const auto swatch = [&](const QString &color) {
        auto *b = new QToolButton(popup);
        b->setIcon(swatchIcon(QColor(color)));
        b->setIconSize(QSize(16, 16));
        b->setToolTip(color);
        connect(b, &QToolButton::clicked, popup, [this, popup, color]() {
            m_session->setColor(QColor(color));
            popup->close();
        });
        grid->addWidget(b, index / 8, index % 8);
        ++index;
    };
    for (const QString &c : {tk::accent(), tk::successFg(), tk::warningFg(), tk::errorFg(), tk::fg()}) swatch(c);
    index = 8;
    for (const char *c : {"#000000", "#ffffff", "#e5484d", "#f5a524", "#f5d90a", "#30a46c", "#0090ff", "#8e4ec6"}) {
        swatch(QString::fromLatin1(c));
    }
    index = 16;
    const QStringList recent = m_session->recentColors();
    for (const QString &c : recent) swatch(c);
    auto *custom = new QToolButton(popup);
    custom->setText(utils::tr(QStringLiteral("screenshot.tool.custom_color")));
    connect(custom, &QToolButton::clicked, popup, [this, popup]() {
        popup->close();
        // Sem bloquear, e acima do overlay (que no X11 passa por cima do gerenciador de janelas).
        auto *dialog = new QColorDialog(m_session->color(), window());
        dialog->setAttribute(Qt::WA_DeleteOnClose);
        dialog->setOption(QColorDialog::DontUseNativeDialog);
        dialog->setWindowFlags(dialog->windowFlags() | Qt::WindowStaysOnTopHint
                               | (window()->windowFlags() & Qt::BypassWindowManagerHint));
        connect(dialog, &QColorDialog::colorSelected, m_session, &CaptureSession::setColor);
        if (auto *overlay = qobject_cast<CaptureOverlay *>(window())) overlay->releaseForPopup(dialog);
        dialog->open();
    });
    grid->addWidget(custom, 3, 0, 1, 8);
    popup->adjustSize();
    popup->move(mapToGlobal(QPoint(m_color->x(), -popup->height() - 4)));
    popup->show();
}

} // namespace kai::ui
