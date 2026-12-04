#pragma once

#include <QString>
#include <QVector>

#include "core/models.h"

namespace kai::core {

// "asset:<caminho>" aponta para um arquivo em `assets/` da pasta de projeto (.kai). Nunca sai de lá.

struct AssetResolution {
    enum class Status {
        Ok,
        Missing,  // dentro de assets/, mas o arquivo não está lá
        Outside,  // "..", absoluto ou link que sai de assets/: recusado
        NoBundle, // o projeto não é uma pasta .kai
    };
    Status status = Status::NoBundle;
    QString path; // absoluto, só com Ok
};

bool isAssetRef(const QString &value);
AssetResolution resolveAsset(const QString &bundleDir, const QString &ref);

// A pasta .kai do projeto que contém `folderId`; vazio fora de uma.
QString bundleDirForFolder(const QString &folderId, const QVector<Folder> &folders);

// O nome de ícone para desenhar: "asset:..." vira "file:<absoluto>" (ou vazio se não resolve ou passa de 512 KB);
// qualquer outro volta como está.
QString displayIconName(const QString &icon, const QString &folderId, const QVector<Folder> &folders);

} // namespace kai::core
