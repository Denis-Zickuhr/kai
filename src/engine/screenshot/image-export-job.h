#pragma once

#include <QByteArray>
#include <QPainter>
#include <QObject>
#include <QRect>
#include <QString>

#include <functional>

#include "engine/screenshot/capture-backend.h"

namespace kai::engine {

struct ImageExportRequest {
    CaptureResult capture;
    QRect selection;     // no canvas; vazio = o canvas inteiro
    QString format = QStringLiteral("png");
    int jpgQuality = 90;
    QString directory;   // salvar aqui com `baseName` (cria subpastas, nome único)
    QString baseName;
    QString exactPath;   // ou neste arquivo
    // Pinta as anotações por cima (coordenadas do canvas); chamada no worker.
    std::function<void(QPainter &, const QImage &base)> annotate;
};

struct ImageExportResult {
    QString path;       // vazio se não foi pedido salvar ou falhou
    QByteArray encoded; // os bytes no formato pedido
    QByteArray png;     // sempre PNG, para a área de transferência
    QImage image;
    QString error;      // chave i18n; vazio = deu certo
};

// Compõe o canvas a partir das telas, recorta, anota e codifica. Buracos: transparentes no PNG, pretos no JPG.
ImageExportResult exportImage(const ImageExportRequest &request);

// O mesmo num worker; `done` volta na thread de `context` (não roda se ele morrer antes).
void exportImageAsync(const ImageExportRequest &request, QObject *context,
                      const std::function<void(const ImageExportResult &)> &done);

} // namespace kai::engine
