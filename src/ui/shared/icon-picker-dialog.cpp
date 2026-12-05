#include "core/asset-ref.h"
#include "ui/shared/icon-picker-dialog.h"

#include "utils/translation-manager.h"
#include "ui/shared/dialog-utils.h"
#include "ui/shared/icon-picker-widget.h"

#include <memory>
#include <QThread>
#include <QTabBar>
#include <QFile>
#include <QDirIterator>
#include <QDir>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QListWidget>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QToolButton>
#include <QFileDialog>
#include <QFileInfo>
#include "ui/shared/file-dialogs.h"

namespace kai::ui {

namespace {
constexpr int kIconRole = Qt::UserRole + 1;
}

IconPickerDialog::IconPickerDialog(const QString &currentIconName, QWidget *parent)
    : QDialog(parent)
{
    setWindowTitle(utils::tr(QStringLiteral("icon_picker.title")));
    setSizeGripEnabled(true);
    resize(560, 460);
    setupUi(currentIconName);
    centerOnParent(this);
}

void IconPickerDialog::setupUi(const QString &currentIconName)
{
    auto *mainLayout = new QVBoxLayout(this);

    // Busca por nome ao digitar (a lista tem centenas de ícones); autofoco.
    m_searchField = new QLineEdit(this);
    m_searchField->setPlaceholderText(utils::tr(QStringLiteral("icon_picker.search_placeholder")));
    m_searchField->setClearButtonEnabled(true);
    connect(m_searchField, &QLineEdit::textChanged, this, &IconPickerDialog::handleSearchChanged);
    mainLayout->addWidget(m_searchField);

    m_listWidget = new QListWidget(this);
    m_listWidget->setViewMode(QListWidget::IconMode);
    m_listWidget->setIconSize(QSize(40, 40));
    m_listWidget->setGridSize(QSize(88, 88));
    m_listWidget->setResizeMode(QListWidget::Adjust);
    m_listWidget->setMovement(QListWidget::Static);
    m_listWidget->setSpacing(6);
    connect(m_listWidget, &QListWidget::itemDoubleClicked, this, &IconPickerDialog::handleItemDoubleClicked);

    populateIcons(currentIconName);

    auto *bottomLayout = new QHBoxLayout();
    m_chooseFileButton = new QToolButton(this);
    m_chooseFileButton->setText(utils::tr(QStringLiteral("icon_picker.choose_file")));
    m_chooseFileButton->setToolTip(utils::tr(QStringLiteral("icon_picker.choose_file.tip")));
    connect(m_chooseFileButton, &QToolButton::clicked, this, &IconPickerDialog::handleChooseFileClicked);
    bottomLayout->addWidget(m_chooseFileButton);
    bottomLayout->addStretch();

    auto *buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    stripDialogButtonIcons(buttonBox);
    connect(buttonBox, &QDialogButtonBox::accepted, this, [this]() {
        if (QListWidgetItem *current = m_listWidget->currentItem()) {
            m_chosenIconName = current->data(kIconRole).toString();
        }
        accept();
    });
    connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

    mainLayout->addWidget(m_listWidget);
    mainLayout->addLayout(bottomLayout);
    mainLayout->addWidget(buttonBox);
}

void IconPickerDialog::populateIcons(const QString &currentIconName)
{
    auto *noneItem = new QListWidgetItem(utils::tr(QStringLiteral("icon_picker.none")), m_listWidget);
    noneItem->setData(kIconRole, QString());

    for (const QString &iconName : IconPickerWidget::poolIconNames()) {
        auto *item = new QListWidgetItem(IconPickerWidget::iconForName(iconName), IconPickerWidget::displayNameForPoolIcon(iconName), m_listWidget);
        item->setData(kIconRole, iconName);
        if (iconName == currentIconName) {
            m_listWidget->setCurrentItem(item);
        }
    }

    if (currentIconName.startsWith(QStringLiteral("file:"))) {
        const QString filePath = currentIconName.mid(5);
        auto *customItem = new QListWidgetItem(
            IconPickerWidget::iconForName(currentIconName),
            utils::tr(QStringLiteral("icon_picker.custom")).arg(QFileInfo(filePath).fileName()),
            m_listWidget);
        customItem->setData(kIconRole, currentIconName);
        m_listWidget->setCurrentItem(customItem);
    }

    if (!m_listWidget->currentItem()) {
        m_listWidget->setCurrentItem(noneItem);
    }
}

void IconPickerDialog::handleItemDoubleClicked(QListWidgetItem *item)
{
    m_chosenIconName = item->data(kIconRole).toString();
    accept();
}

void IconPickerDialog::handleSearchChanged(const QString &text)
{
    // Substring (case-insensitive) no nome exibido e no id; "(sem ícone)" só fica visível com a busca vazia.
    const QString q = text.trimmed();
    for (int i = 0; i < m_listWidget->count(); ++i) {
        QListWidgetItem *item = m_listWidget->item(i);
        const QString name = item->text();
        const QString id = item->data(kIconRole).toString();
        const bool isNone = id.isEmpty();
        bool match = q.isEmpty()
            ? true
            : (name.contains(q, Qt::CaseInsensitive) || id.contains(q, Qt::CaseInsensitive));
        if (isNone && !q.isEmpty()) {
            match = false; // "(sem ícone)" some quando há busca ativa
        }
        const bool isAsset = core::isAssetRef(id);
        if (m_tabs && (m_tabs->currentIndex() == 1) != isAsset && !isNone) {
            match = false;
        }
        item->setHidden(!match);
    }
}

void IconPickerDialog::handleChooseFileClicked()
{
    // Sempre o diálogo nativo do sistema: o Kai nunca usa QFileDialog::DontUseNativeDialog.
    const QString path = pickOpenFile(
        this, utils::tr(QStringLiteral("icon_picker.custom_dialog_title")),
        utils::tr(QStringLiteral("icons.file_filter")));

    if (path.isEmpty()) {
        return;
    }

    const QString assets = m_bundleDir + QStringLiteral("/assets");
    if (!m_bundleDir.isEmpty() && !QDir::cleanPath(path).startsWith(QDir::cleanPath(assets) + QLatin1Char('/'))
        // Nunca copia sozinho.
        && confirmYesNo(this, utils::tr(QStringLiteral("icon_picker.title")),
                        utils::tr(QStringLiteral("icon_picker.copy_to_assets")), true)) {
        importIntoAssets(path);
        return;
    }
    if (!m_bundleDir.isEmpty() && QDir::cleanPath(path).startsWith(QDir::cleanPath(assets) + QLatin1Char('/'))) {
        m_chosenIconName = QStringLiteral("asset:") + QDir(assets).relativeFilePath(path);
    } else {
        m_chosenIconName = QStringLiteral("file:%1").arg(path);
    }
    accept();
}

void IconPickerDialog::importIntoAssets(const QString &path)
{
    // Cópia num worker; o nome ganha "-2", "-3"... se já houver um arquivo diferente com ele.
    const QString directory = m_bundleDir + QStringLiteral("/assets/icons");
    auto relative = std::make_shared<QString>();
    QThread *worker = QThread::create([path, directory, relative]() {
        QDir().mkpath(directory);
        const QFileInfo source(path);
        for (int n = 1; n < 100; ++n) {
            const QString name = source.completeBaseName() + (n == 1 ? QString() : QStringLiteral("-%1").arg(n))
                + QLatin1Char('.') + source.suffix();
            if (!QFile::exists(directory + QLatin1Char('/') + name)) {
                if (QFile::copy(path, directory + QLatin1Char('/') + name)) *relative = QStringLiteral("icons/") + name;
                return;
            }
        }
    });
    connect(worker, &QThread::finished, this, [this, path, relative]() {
        m_chosenIconName = relative->isEmpty() ? QStringLiteral("file:") + path : QStringLiteral("asset:") + *relative;
        accept();
    });
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    setEnabled(false);
    worker->start();
}

void IconPickerDialog::setBundleDir(const QString &bundleDir)
{
    m_bundleDir = bundleDir;
    if (bundleDir.isEmpty() || m_tabs) {
        return;
    }
    const QDir assets(bundleDir + QStringLiteral("/assets"));
    QDirIterator it(assets.absolutePath(),
                    {QStringLiteral("*.png"), QStringLiteral("*.svg"), QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"),
                     QStringLiteral("*.gif"), QStringLiteral("*.webp"), QStringLiteral("*.ico")},
                    QDir::Files | QDir::NoSymLinks, QDirIterator::Subdirectories);
    for (int shown = 0; it.hasNext() && shown < 200; ++shown) {
        const QString file = it.next();
        const QString relative = assets.relativeFilePath(file);
        auto *item = new QListWidgetItem(IconPickerWidget::iconForName(QStringLiteral("file:") + file),
                                         QFileInfo(file).fileName(), m_listWidget);
        item->setData(kIconRole, QStringLiteral("asset:") + relative);
        item->setToolTip(relative);
    }
    m_tabs = new QTabBar(this);
    m_tabs->setObjectName(QStringLiteral("iconPickerTabs"));
    m_tabs->addTab(utils::tr(QStringLiteral("icon_picker.tab.icons")));
    m_tabs->addTab(utils::tr(QStringLiteral("icon_picker.tab.assets")));
    static_cast<QVBoxLayout *>(layout())->insertWidget(1, m_tabs);
    connect(m_tabs, &QTabBar::currentChanged, this, [this]() { handleSearchChanged(m_searchField->text()); });
    handleSearchChanged(m_searchField->text());
}

QString IconPickerDialog::chosenIconName() const
{
    return m_chosenIconName;
}

} // namespace kai::ui
