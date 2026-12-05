#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include "core/project-location.h"

namespace kai::core {

// Kai -> pasta de projeto: "espalha" o export enxuto de uma pasta nos arquivos. Cada item volta para o arquivo de onde
// veio; item novo ganha `commands/<pasta>/<nome>.yml`. Um arquivo cujo conteúdo já é o mesmo não é tocado (comentários
// e formatação ficam). Só apaga arquivos que o Kai leu como itens no último sync/importação.

struct BundleWriteAction {
    enum class Kind { Create, Update, Delete };
    Kind kind = Kind::Create;
    QString file; // relativo à pasta de projeto
    QString content;
};

struct BundleWritePlan {
    bool ok = false;
    QString error;               // o bundle atual não pôde ser lido: nada é escrito por cima
    QVector<BundleWriteAction> actions; // criar/alterar primeiro, apagar por último
    QStringList files;           // arquivos de item depois da escrita (para o próximo sync saber o que pode apagar)
};

// `exportRoot`: ConfigManager::exportFolder(lean) com a pasta raiz já no topo. `diskExport`: o mesmo export feito a
// partir do que está no disco hoje (o que for igual não é reescrito). `managedFiles`: os do último sync/importação.
// Lê o disco: rode fora da thread da UI.
BundleWritePlan planBundleWrite(const ProjectLocation &location, const QJsonObject &exportRoot,
                                const QJsonObject &diskExport, const QStringList &managedFiles);

// Grava (QSaveFile) e depois apaga. false no primeiro erro, com o arquivo em `failedFile`; o que já foi gravado fica.
bool applyBundleWrite(const QString &bundleDir, const QVector<BundleWriteAction> &actions, QString *failedFile = nullptr);

// Retrato barato (caminho, tamanho, data) do kai.yml e de commands/: igual = o conteúdo não mudou.
QString bundleStamp(const QString &bundleDir);

} // namespace kai::core
