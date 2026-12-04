#pragma once

#include <QStringList>

#include "engine/update-checker.h"

namespace kai::cli {

// Saídas de `kai version --check`.
constexpr int kVersionUpToDate = 0;
constexpr int kVersionCheckError = 1;
constexpr int kVersionAvailable = 10;

// `kai version --check [--json]`. Não baixa nada. `args` = argv completo.
int runVersionCheck(const QStringList &args);

// A parte testável: busca com estas opções e imprime o resultado.
int checkAndPrintVersion(const engine::UpdateChecker::Options &options, const engine::UpdateCheckRequest &request,
                         bool json, QString *out);

} // namespace kai::cli
