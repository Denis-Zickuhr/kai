#pragma once

#include <QString>

namespace kai::utils {

// `.kai.zip`: só para MANDAR uma pasta de projeto. O Kai extrai para um diretório antes de usar; nada roda de dentro.
// Bloqueia em I/O: chame num worker.

struct ZipResult {
    bool ok = false;
    // "read", "write", "not_a_project", "unsafe_entry", "too_large", "too_many", "exists"
    QString error;
    QString detail;   // entrada ou caminho
    QString projectDir; // extração: o `x.kai` criado
};

// Compacta o diretório inteiro (com o próprio nome como topo), sem seguir links simbólicos.
ZipResult zipDirectory(const QString &directory, const QString &zipPath);

// Extrai um zip cujo conteúdo é UMA pasta `x.kai/` para dentro de `targetDir`. Recusa, antes de gravar qualquer coisa:
// caminho absoluto ou com "..", links simbólicos, mais que `maxBytes` descompactados ou `maxEntries` entradas, e um
// `x.kai` que já exista.
ZipResult unzipProject(const QString &zipPath, const QString &targetDir, qint64 maxBytes = 500LL * 1024 * 1024,
                       int maxEntries = 5000);

} // namespace kai::utils
