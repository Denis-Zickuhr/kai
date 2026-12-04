#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <QVector>

namespace kai::core {

// "Trazer arquivos para o projeto" e a criação de uma pasta de projeto nova.

struct BundleFileCopy {
    QString source; // caminho absoluto
    QString asset;  // relativo a assets/
};

struct BundleBringPlan {
    QVector<BundleFileCopy> copies;
    QStringList missing; // referenciados mas ausentes: viram aviso, a referência fica como está
};

// Ícones "file:/..." e arquivos de corpo/multipart referenciados viram "asset:..." em `root` (documento no formato do
// kai.yml). Caminhos relativos são resolvidos sobre `baseDir`; valores com {{variável}} ficam como estão.
QJsonObject rewriteExternalFiles(const QJsonObject &root, const QString &baseDir, BundleBringPlan &plan);

// Copia para `bundleDir/assets/`. false no primeiro erro.
bool copyBundleAssets(const BundleBringPlan &plan, const QString &bundleDir, QString *failed = nullptr);

// Cria `bundleDir` (que não pode existir) a partir de um documento no formato do kai.yml: manifesto, commands/,
// collections/ e notes/. `rootValue` = chave "root"; `scriptsInFiles` põe código de linguagem em arquivos.
bool createBundle(const QString &bundleDir, const QJsonObject &root, const QString &rootValue, bool scriptsInFiles,
                  QString *error);

} // namespace kai::core
