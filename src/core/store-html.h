#pragma once

#include <QString>

namespace kai::core {

// Deixa na descrição de um pacote só o HTML de formatação: tags e atributos de uma lista fixa. Some com script,
// style, iframe e afins (com o conteúdo), eventos, estilos e links que não sejam http(s)/mailto/relativos. Trechos de
// código do Markdown ficam como estão.
QString sanitizeStoreHtml(const QString &source);

} // namespace kai::core
