#include "ui/features/collections/import-dialog.h"

#include "ui/shared/file-dialogs.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/lucide-icons.h"
#include "utils/design-tokens.h"
#include "utils/logger.h"
#include "utils/translation-manager.h"
#include "core/http-collection-import.h"
#include "core/yaml-bridge.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>

namespace kai::ui {
namespace tk = kai::utils::tokens;

namespace {

// Um único arquivo/pasta local arrastado; vazio se o arrasto não for isso.
QString singleLocalPath(const QMimeData *mime)
{
    // Diagnóstico: se esta linha nunca aparece no log, o arrasto não chegou ao app (limitação do WSLg/Explorer).
    utils::Logger::debug(QStringLiteral("ImportDialog"),
        QStringLiteral("arrasto recebido: formatos=%1").arg(mime ? mime->formats().join(QLatin1Char(',')) : QString()));
    if (!mime || !mime->hasUrls() || mime->urls().size() != 1 || !mime->urls().constFirst().isLocalFile()) {
        return {};
    }
    return mime->urls().constFirst().toLocalFile();
}

// Cartão de fonte (pasta/arquivo): ícone + título + descrição, clicável. Não é QToolButton: o chrome nativo dele reserva
// área de conteúdo e cortava o topo do ícone customizado. QFrame com mousePressEvent próprio (como IconPickerWidget).
class SourceCard : public QFrame {
    Q_OBJECT

public:
    explicit SourceCard(const QString &iconName, const QString &title,
                         const QString &description, QWidget *parent = nullptr)
        : QFrame(parent)
    {
        setCursor(Qt::PointingHandCursor);
        setAcceptDrops(true);
        setAttribute(Qt::WA_StyledBackground, true);
        // Preferred (não Fixed): a descrição quebra linha e o cartão precisa crescer com ela, senão o texto era cortado.
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        setMinimumHeight(190);
        // Por NOME de objeto: o seletor pelo nome da classe ("SourceCard") não casava (a classe vive num namespace
        // anônimo) e a regra nunca valia — o cartão ficava sem borda e com cantos retos, ignorando a preferência.
        setObjectName(QStringLiteral("importSourceCard"));
        setStyleSheet(QStringLiteral(
            "QFrame#importSourceCard { border: 1px solid %1; border-radius: %2px;"
            " background-color: %3; }"
            "QFrame#importSourceCard:hover { border: 1px solid %4; background-color: %5; }")
            .arg(tk::borderColor()).arg(tk::radiusMd()).arg(tk::surface())
            .arg(tk::accent()).arg(tk::hoverBg()));

        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(tk::space(3), tk::space(3), tk::space(3), tk::space(3));
        layout->setSpacing(tk::space(1));

        auto *iconLabel = new QLabel(this);
        iconLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        iconLabel->setPixmap(LucideIcons::icon(iconName, QColor(tk::accent()), 28).pixmap(28, 28));
        layout->addWidget(iconLabel);

        auto *titleLabel = new QLabel(title, this);
        titleLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        titleLabel->setStyleSheet(QStringLiteral("font-weight: 600; font-size: %1pt;")
            .arg(tk::fontSizePt() + 1));
        layout->addWidget(titleLabel);

        auto *descLabel = new QLabel(description, this);
        descLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
        descLabel->setProperty("kaiRole", QStringLiteral("caption"));
        descLabel->setWordWrap(true);
        layout->addWidget(descLabel);
    }

signals:
    void clicked();
    void dropped(const QString &path);

protected:
    void dragEnterEvent(QDragEnterEvent *event) override
    {
        if (!singleLocalPath(event->mimeData()).isEmpty()) {
            event->acceptProposedAction();
        }
    }
    void dropEvent(QDropEvent *event) override
    {
        const QString path = singleLocalPath(event->mimeData());
        if (path.isEmpty()) {
            return;
        }
        event->acceptProposedAction();
        emit dropped(path);
    }
    void mousePressEvent(QMouseEvent *event) override
    {
        if (event->button() == Qt::LeftButton) {
            emit clicked();
            return;
        }
        QFrame::mousePressEvent(event);
    }
};

} // namespace

ImportDialog::ImportDialog(QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(utils::tr(QStringLiteral("import.title")));
    setSizeGripEnabled(true);
    setAcceptDrops(true);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(tk::space(5), tk::space(5), tk::space(5), tk::space(4));
    layout->setSpacing(tk::space(3));

    auto *hintBanner = layout_helpers::makeHintBanner(this, utils::tr(QStringLiteral("import.hint")));
    hintBanner->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    layout->addWidget(hintBanner);

    auto *cardsRow = new QHBoxLayout();
    cardsRow->setSpacing(tk::space(3));

    auto *projectCard = new SourceCard(QStringLiteral("folder-input"),
        utils::tr(QStringLiteral("import.source.project.title")),
        utils::tr(QStringLiteral("import.source.project.description")), this);
    connect(projectCard, &SourceCard::clicked, this, &ImportDialog::pickProjectFolder);
    connect(projectCard, &SourceCard::dropped, this, [this](const QString &path) { importPath(path, DropTarget::Project); });
    cardsRow->addWidget(projectCard);

    auto *fileCard = new SourceCard(QStringLiteral("file-code"),
        utils::tr(QStringLiteral("import.source.file.title")),
        utils::tr(QStringLiteral("import.source.file.description")), this);
    connect(fileCard, &SourceCard::clicked, this, [this]() { pickFile(false); });
    connect(fileCard, &SourceCard::dropped, this, [this](const QString &path) { importPath(path, DropTarget::File); });
    cardsRow->addWidget(fileCard);

    auto *collectionCard = new SourceCard(QStringLiteral("database"),
        utils::tr(QStringLiteral("import.source.collection.title")),
        utils::tr(QStringLiteral("import.source.collection.description")), this);
    connect(collectionCard, &SourceCard::clicked, this, [this]() { pickFile(true); });
    connect(collectionCard, &SourceCard::dropped, this,
        [this](const QString &path) { importPath(path, DropTarget::Collection); });
    cardsRow->addWidget(collectionCard);

    layout->addLayout(cardsRow);

    m_recursiveField = new QCheckBox(utils::tr(QStringLiteral("import.recursive")), this);
    m_recursiveField->setProperty("kaiRole", QStringLiteral("switch"));
    layout->addWidget(m_recursiveField);
    layout->addStretch(1);

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    stripDialogButtonIcons(buttonBox);
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttonBox);

    setMinimumWidth(760);
    resize(qMax(760, width()), height());
    centerOnParent(this);
}

void ImportDialog::pickProjectFolder()
{
    const QString directory = pickDirectory(
        this, utils::tr(QStringLiteral("import.source.project.title")));
    if (directory.isEmpty()) {
        return;
    }
    importPath(directory, DropTarget::Project);
}

void ImportDialog::pickFile(bool collectionOnly)
{
    const QString path = pickOpenFile(
        this, utils::tr(collectionOnly ? QStringLiteral("import.source.collection.title")
                                       : QStringLiteral("import.source.file.title")),
        utils::tr(QStringLiteral("import.source.file.filter")));
    if (path.isEmpty()) {
        return;
    }
    importPath(path, collectionOnly ? DropTarget::Collection : DropTarget::File);
}

void ImportDialog::dragEnterEvent(QDragEnterEvent *event)
{
    if (!singleLocalPath(event->mimeData()).isEmpty()) {
        event->acceptProposedAction();
    }
}

void ImportDialog::dropEvent(QDropEvent *event)
{
    const QString path = singleLocalPath(event->mimeData());
    if (path.isEmpty()) {
        return;
    }
    event->acceptProposedAction();
    importPath(path, DropTarget::Any);
}

// Caminho único de validação para o seletor e para o arrastar-e-soltar.
void ImportDialog::importPath(const QString &path, DropTarget target)
{
    const bool isDir = QFileInfo(path).isDir();
    if (isDir) {
        if (target == DropTarget::File || target == DropTarget::Collection) {
            QMessageBox::warning(this, utils::tr(QStringLiteral("import.title")),
                utils::tr(QStringLiteral("import.error.unrecognized")));
            return;
        }
        m_kind = Kind::Project;
        m_path = path;
        m_recursive = m_recursiveField->isChecked();
        accept();
        return;
    }
    if (target == DropTarget::Project) {
        QMessageBox::warning(this, utils::tr(QStringLiteral("import.title")),
            utils::tr(QStringLiteral("import.error.unrecognized")));
        return;
    }
    if (path.endsWith(QStringLiteral(".kai.zip"), Qt::CaseInsensitive)) {
        m_kind = Kind::ProjectZip;
        m_path = path;
        accept();
        return;
    }
    const bool collectionOnly = target == DropTarget::Collection;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, utils::tr(QStringLiteral("import.title")),
            utils::tr(QStringLiteral("import.error.read_failed")).arg(file.errorString()));
        return;
    }
    const QString rawText = QString::fromUtf8(file.readAll());
    file.close();

    Kind detected;
    if (!detectKindFromText(rawText, &detected)) {
        QMessageBox::warning(this, utils::tr(QStringLiteral("import.title")),
            utils::tr(QStringLiteral("import.error.unrecognized")));
        return;
    }
    // O cartão de coleções só aceita formatos de coleção de requisições.
    if (collectionOnly && (detected == Kind::Config || detected == Kind::Project)) {
        QMessageBox::warning(this, utils::tr(QStringLiteral("import.title")),
            utils::tr(QStringLiteral("import.error.not_collection")));
        return;
    }
    m_kind = detected;
    m_path = path;
    accept();
}

bool ImportDialog::detectKindFromText(const QString &rawText, Kind *outKind)
{
    // Arquivos do Kai são YAML; JSON só para OpenAPI/Swagger e coleções de outros clientes (formatos de terceiros).
    const bool isJson = core::looksLikeJson(rawText);
    QString jsonText = rawText;
    if (!isJson) {
        bool yamlOk = false;
        QString yamlError;
        jsonText = core::yamlTextToJsonText(rawText, &yamlOk, &yamlError);
        if (!yamlOk) {
            return false;
        }
    }

    const QJsonDocument doc = QJsonDocument::fromJson(jsonText.toUtf8());
    if (!doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();

    if (isJson) {
        if (core::looksLikePostmanCollection(root)) {
            *outKind = Kind::Postman;
            return true;
        }
        if (core::looksLikeInsomniaExport(root)) {
            *outKind = Kind::Insomnia;
            return true;
        }
        if (core::looksLikeHar(root)) {
            *outKind = Kind::Har;
            return true;
        }
    }

    if (root.contains(QStringLiteral("openapi")) || root.contains(QStringLiteral("swagger"))) {
        *outKind = Kind::OpenApi;
        return true;
    }
    if (isJson) {
        return false; // JSON que não é uma especificação OpenAPI não é um arquivo do Kai
    }
    // Configuração exportada do Kai: marca explícita (id_free/kai_export) ou, em arquivo escrito à mão, qualquer chave estrutural exclusiva do formato.
    if (root.contains(QStringLiteral("kai_export"))
        || root.contains(QStringLiteral("commands"))
        || root.contains(QStringLiteral("folders"))
        || root.contains(QStringLiteral("collections"))
        || root.contains(QStringLiteral("settings"))) {
        *outKind = Kind::Config;
        return true;
    }

    return false;
}

} // namespace kai::ui

#include "import-dialog.moc"
