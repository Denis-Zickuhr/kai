#pragma once

#include <QString>

#include <functional>

class QObject;

namespace kai::engine {

// "Instalar" depois de baixar. Nada aqui roda sozinho: quem chama já confirmou com o usuário.

struct AppImageApplyResult {
    bool ok = false;
    bool savedElsewhere = false; // a pasta da AppImage não aceita escrita: o arquivo foi para `path` (Downloads)
    QString path;                // a AppImage nova
};

// Grava <appImage>.new ao lado, troca o atual por <appImage>.old e o novo pelo nome atual. Bloqueia (copia o arquivo):
// use applyAppImageAsync na interface.
AppImageApplyResult applyAppImage(const QString &downloaded, const QString &appImage, const QString &fallbackDir);
// O mesmo num worker; `done` roda na thread de `context` (e não roda se ele morrer antes).
void applyAppImageAsync(const QString &downloaded, const QString &appImage, const QString &fallbackDir,
                        QObject *context, const std::function<void(const AppImageApplyResult &)> &done);

// Abre o instalador do Windows (com interface). O Kai deve fechar em seguida.
bool startWindowsInstaller(const QString &setupPath);
// Abre `appPath` depois que o processo `pid` terminar (a instância única só vê o Kai novo depois que o velho sai).
bool startAfterExit(const QString &appPath, qint64 pid);

// Apaga, num worker, o que foi baixado antes e não aplicado. Só mexe dentro de `downloadRoot` e poupa a subpasta `keep`
// (a versão que pode estar sendo baixada agora).
void removeStaleDownloads(const QString &downloadRoot, const QString &keep = QString());

} // namespace kai::engine
