#pragma once

#include <QImage>
#include <QString>

#include <functional>

class QObject;

namespace kai::engine {

struct TextRecognition {
    QString text;     // vazio sem erro = não há texto na imagem
    QString errorKey; // chave i18n "screenshot.ocr.error.*"; vazio = reconheceu
};

// OCR local, sem rede: Windows.Media.Ocr pelo PowerShell no Windows; `tesseract`, se instalado, no resto. A imagem
// vai pela entrada padrão (nada é gravado em disco). `done` roda na thread de `context`; destruí-lo cancela.
void recognizeTextAsync(const QImage &image, QObject *context,
                        const std::function<void(const TextRecognition &)> &done);

} // namespace kai::engine
