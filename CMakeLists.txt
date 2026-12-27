cmake_minimum_required(VERSION 3.16)
project(kai VERSION 1.1.0 LANGUAGES CXX C)

# Fonte única da versão: project(VERSION X.Y.Z) + KAI_VERSION_PRERELEASE (ex.: "beta.1"; vazio no estável, que é o
# default). O packaging/release.py passa o sufixo a partir da tag. KAI_VERSION_STRING é a versão
# exibida (Sobre, Ajuda, MCP, nome dos artefatos); o VERSIONINFO numérico do Windows usa só X.Y.Z.0.
set(KAI_VERSION_PRERELEASE "beta.1" CACHE STRING "Sufixo de pré-release (ex.: beta.1). Vazio = versão estável.")
if(KAI_VERSION_PRERELEASE)
    set(KAI_VERSION_STRING "${PROJECT_VERSION}-${KAI_VERSION_PRERELEASE}")
else()
    set(KAI_VERSION_STRING "${PROJECT_VERSION}")
endif()
configure_file(src/utils/kai-build-version.h.in ${CMAKE_BINARY_DIR}/generated-version/kai-build-version.h @ONLY)
include_directories(${CMAKE_BINARY_DIR}/generated-version)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)

# ccache (se instalado): recompilar o mesmo código (troca de branch, reconfigure, build limpo) vira cópia do cache.
# Não muda o binário gerado. Desligar: -DKAI_USE_CCACHE=OFF.
# Fora do Windows: o cross-build do Windows roda o compilador sob wine, e um ccache Linux como launcher derruba o build.
option(KAI_USE_CCACHE "Usa o ccache como launcher do compilador, se existir" ON)
if(KAI_USE_CCACHE AND NOT WIN32 AND NOT CMAKE_CXX_COMPILER_LAUNCHER)
    find_program(KAI_CCACHE_PROGRAM ccache)
    if(KAI_CCACHE_PROGRAM)
        # Com cabeçalhos pré-compilados o ccache só consegue cachear com esta "sloppiness"; sem ela toda chamada é
        # descartada como não cacheável.
        if(UNIX)
            set(KAI_CCACHE_LAUNCHER env CCACHE_SLOPPINESS=pch_defines,time_macros ${KAI_CCACHE_PROGRAM})
        else()
            set(KAI_CCACHE_LAUNCHER ${KAI_CCACHE_PROGRAM})
        endif()
        set(CMAKE_CXX_COMPILER_LAUNCHER ${KAI_CCACHE_LAUNCHER})
        set(CMAKE_C_COMPILER_LAUNCHER ${KAI_CCACHE_LAUNCHER})
    endif()
endif()

# Cabeçalhos do Qt/std pré-compilados (kai-core/kai-engine/kai-ui; os testes reaproveitam o de kai-ui). Só acelera a
# compilação. Desligar: -DKAI_PCH=OFF. Desligado por padrão no cross-build do Windows (compilador sob wine, não testado).
if(WIN32)
    set(KAI_PCH_DEFAULT OFF)
else()
    set(KAI_PCH_DEFAULT ON)
endif()
option(KAI_PCH "Usa cabeçalhos pré-compilados" ${KAI_PCH_DEFAULT})

# Dev (Linux/macOS): bibliotecas kai-* compartilhadas. Cada teste deixa de embutir o app inteiro (~12 MB e um link longo
# por teste). O binário distribuído continua estático (padrão OFF; no Windows é ignorado).
option(KAI_SHARED_LIBS "Compila as bibliotecas kai-* como compartilhadas (só para desenvolvimento)" OFF)
if(KAI_SHARED_LIBS AND NOT WIN32)
    set(KAI_LIB_TYPE SHARED)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
else()
    set(KAI_LIB_TYPE STATIC)
endif()

# Seções por função + coleta no link: tira do executável o código que ninguém referencia. Só fora do Windows.
option(KAI_GC_SECTIONS "Coleta seções não referenciadas no link (Release, Linux/macOS)" ON)
if(KAI_GC_SECTIONS AND NOT WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Release" AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-ffunction-sections -fdata-sections)
    if(APPLE)
        add_link_options(-Wl,-dead_strip)
    else()
        add_link_options(-Wl,--gc-sections)
    endif()
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Svg Test)
# Captura de tela no Wayland (xdg-desktop-portal). Opcional: sem DBus a sessão Wayland responde "indisponível".
if(UNIX AND NOT APPLE)
    find_package(Qt6 QUIET COMPONENTS DBus)
endif()

# --- QHotkey: atalho global cross-platform ---
include(FetchContent)
FetchContent_Declare(
    qhotkey
    GIT_REPOSITORY https://github.com/Skycoder42/QHotkey.git
    GIT_TAG        1.5.0
)
set(QHOTKEY_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(qhotkey)

# --- libvterm: emulador de terminal (VT100/xterm) para a Saída interativa ---
# Mesma engine usada pelo terminal embutido do Neovim/Vim 8. C puro, sem
# dependências. NÃO tem CMakeLists.txt upstream (build via Makefile простo),
# então populamos o source e montamos a lib nós mesmos, em vez do
# FetchContent_MakeAvailable usado para o QHotkey (que exige um
# CMakeLists.txt no repositório baixado — libvterm não tem).
FetchContent_Declare(
    libvterm
    GIT_REPOSITORY https://github.com/neovim/libvterm.git
    GIT_TAG        934bc2fbf21800ac3458a499df8820ca5fb45fd3 # branch nvim, pinado
)
FetchContent_GetProperties(libvterm)
if(NOT libvterm_POPULATED)
    FetchContent_Populate(libvterm)
endif()

add_library(vterm STATIC
    ${libvterm_SOURCE_DIR}/src/encoding.c
    ${libvterm_SOURCE_DIR}/src/keyboard.c
    ${libvterm_SOURCE_DIR}/src/mouse.c
    ${libvterm_SOURCE_DIR}/src/parser.c
    ${libvterm_SOURCE_DIR}/src/pen.c
    ${libvterm_SOURCE_DIR}/src/screen.c
    ${libvterm_SOURCE_DIR}/src/state.c
    ${libvterm_SOURCE_DIR}/src/unicode.c
    ${libvterm_SOURCE_DIR}/src/vterm.c
)
target_include_directories(vterm PUBLIC ${libvterm_SOURCE_DIR}/include)
target_compile_features(vterm PRIVATE c_std_99)
# Código de terceiros: silencia os warnings PRÓPRIOS dele (não são nossos
# pra corrigir) em vez de herdar o -Wall -Wextra global do projeto.
target_compile_options(vterm PRIVATE -w)

# Build de TESTE da busca de atualização: lê KAI_UPDATE_API_BASE para apontar a um servidor local. Nunca ligado nos
# pacotes publicados.
option(KAI_DEV_UPDATE_OVERRIDE "Permite redirecionar a busca de atualização (só desenvolvimento)" OFF)
if(KAI_DEV_UPDATE_OVERRIDE)
    add_compile_definitions(KAI_DEV_UPDATE_OVERRIDE)
endif()

# --- miniz (MIT), vendorizado: o .kai.zip. Código de terceiro: sem os nossos avisos.
add_library(miniz STATIC src/utils/third_party/miniz/miniz.c)
target_include_directories(miniz PRIVATE ${CMAKE_SOURCE_DIR}/src/utils/third_party/miniz)
set_target_properties(miniz PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_compile_options(miniz PRIVATE -w)

# --- Biblioteca "kai-core": modelos, config e ambiente ---
# Compartilhada entre o binário principal e os testes, para evitar
# recompilar as mesmas fontes duas vezes.
add_library(kai-core ${KAI_LIB_TYPE}
    src/utils/action-shortcuts.h
    src/utils/action-shortcuts.cpp
    src/core/models.h
    src/core/models.cpp
    src/core/terminal-actions.h
    src/core/terminal-actions.cpp
    src/core/pipeline-model.h
    src/core/pipeline-model.cpp
    src/core/semver.h
    src/core/semver.cpp
    src/core/update-model.h
    src/core/update-model.cpp
    src/core/update-state.h
    src/core/update-state.cpp
    src/core/boot-state.h
    src/core/boot-state.cpp
    src/core/pinned-terminals.h
    src/core/pinned-terminals.cpp
    src/core/install-kind.h
    src/core/install-kind.cpp
    src/core/store-model.h
    src/core/store-model.cpp
    src/core/store-html.h
    src/core/store-html.cpp
    src/core/screenshot-settings.h
    src/core/screenshot-settings.cpp
    src/core/screenshot-filename.h
    src/core/screenshot-filename.cpp
    src/core/screenshot-history.h
    src/core/screenshot-history.cpp
    src/core/capture-selection.h
    src/core/capture-selection.cpp
    src/core/virtual-desktop-layout.h
    src/core/virtual-desktop-layout.cpp
    src/core/store-preview.h
    src/core/store-preview.cpp
    src/core/store-local.h
    src/core/store-local.cpp
    src/core/store-texts.h
    src/core/store-texts.cpp
    src/core/note-files.h
    src/core/note-files.cpp
    src/core/config-manager.h
    src/core/config-manager.cpp
    src/core/config-manager-internal.h
    src/core/config-id-free.h
    src/core/config-id-free.cpp
    src/core/config-manager-settings.cpp
    src/core/config-manager-merge.cpp
    src/core/config-manager-export.cpp
    src/core/config-manager-import.cpp
    src/core/environment-manager.h
    src/core/environment-manager.cpp
    src/core/run-history.h
    src/core/run-history.cpp
    src/core/notification-history.h
    src/core/notification-history.cpp
    src/core/curl-parser.h
    src/core/curl-parser.cpp
    src/core/openapi-parser.h
    src/core/openapi-parser.cpp
    src/core/yaml-bridge.h
    src/core/yaml-bridge.cpp
    src/core/date-param-format.h
    src/core/date-param-format.cpp
    src/core/kai-file-validator.h
    src/core/kai-file-validator.cpp
    src/core/cli-path-resolver.h
    src/core/cli-path-resolver.cpp
    src/core/project-format.h
    src/core/project-format.cpp
    src/core/asset-ref.h
    src/core/bundle-export.h
    src/core/bundle-export.cpp
    src/utils/zip-archive.h
    src/utils/zip-archive.cpp
    src/core/collection-csv.h
    src/core/collection-csv.cpp
    src/core/asset-ref.cpp
    src/core/project-location.h
    src/core/project-location.cpp
    src/core/project-bundle-read.h
    src/core/project-bundle-read.cpp
    src/core/project-bundle-write.h
    src/core/project-bundle-write.cpp
    src/core/folder-actions.h
    src/core/field-scopes.cpp
    src/core/http-types.h
    src/core/http-types.cpp
    src/core/http-resolve.h
    src/core/http-resolve.cpp
    src/core/http-materialize.h
    src/core/http-materialize.cpp
    src/core/http-export.h
    src/core/http-export.cpp
    src/core/http-collection-import.h
    src/core/http-collection-import.cpp
    src/core/dotenv.h
    src/core/dotenv.cpp
    src/core/folder-actions.cpp
    src/core/working-dir.h
    src/core/working-dir.cpp
    src/core/terminal-target.h
    src/core/terminal-target.cpp
    src/core/terminal-template.h
    src/core/terminal-template.cpp
    src/core/cli-param-binder.h
    src/core/cli-param-binder.cpp
    src/core/cli-reserved-verbs.h
    src/core/kip-protocol.h
    src/core/kip-protocol.cpp
    src/core/kip-protocol-parse.cpp
    src/core/kip-protocol-serialize.cpp
    src/core/kip-protocol-values.cpp
    src/core/text-diff.h
    src/core/text-diff.cpp
    src/core/unified-diff.h
    src/core/unified-diff.cpp
    src/core/palette-usage.h
    src/core/palette-usage.cpp
    src/core/tree-view.h
    src/core/tree-view.cpp
    src/core/hook-resolve.h
    src/core/hook-resolve.cpp
    src/core/kip-settings.h
    src/core/kip-settings.cpp
    src/core/identification-settings.h
    src/core/identification-settings.cpp
    src/core/ipc-endpoint.h
    src/core/ipc-endpoint.cpp
    src/core/project-tree-scan.h
    src/core/project-tree-scan.cpp
    src/core/interpreter-settings.h
    src/core/interpreter-settings.cpp
    src/core/kip-screen-state.h
    src/core/kip-screen-state.cpp
    src/core/kip-cli-builder.h
    src/core/kip-cli-builder.cpp
    src/core/folder-path-resolver.h
    src/core/folder-nesting.h
    src/core/grid-param.h
    src/core/grid-param.cpp
    src/core/ai-profile.h
    src/core/ai-profile.cpp
    src/core/ai-conversation.h
    src/core/ai-conversation.cpp
    src/utils/console-context.h
    src/utils/duration-format.h
    src/utils/json-template.h
    src/utils/console-context.cpp
    src/utils/last-directory.h
    src/utils/last-directory.cpp
    src/utils/path-format.h
    src/utils/path-format.cpp
    src/utils/asset-paths.h
    src/utils/logger.h
    src/utils/asset-paths.cpp
    src/utils/logger.cpp
    src/utils/crash-reporter.h
    src/utils/crash-reporter.cpp
    src/utils/autostart-manager.h
    src/utils/autostart-manager.cpp
    src/utils/theme-manager.h
    src/utils/theme-manager.cpp
    src/utils/qt-builtin-translator.h
    src/utils/qt-builtin-translator.cpp
    src/utils/translation-manager.h
    src/utils/translation-manager.cpp
    src/utils/cron-expression.h
    src/utils/cron-expression.cpp
)

target_include_directories(kai-core PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kai-core PUBLIC Qt6::Core Qt6::Network)
target_link_libraries(kai-core PRIVATE miniz)
if(KAI_PCH)
    target_precompile_headers(kai-core PRIVATE
        <QtCore/QDateTime> <QtCore/QDir> <QtCore/QFile> <QtCore/QHash> <QtCore/QJsonArray> <QtCore/QJsonDocument>
        <QtCore/QJsonObject> <QtCore/QList> <QtCore/QMap> <QtCore/QObject> <QtCore/QPointer> <QtCore/QSet>
        <QtCore/QString> <QtCore/QStringList> <QtCore/QTimer> <QtCore/QVariant>
        <algorithm> <functional> <memory> <optional> <variant> <vector>)
endif()

# --- Biblioteca "kai-engine": execução de processos, pipeline e HTTP ---
add_library(kai-engine ${KAI_LIB_TYPE}
    src/engine/output-coalescer.h
    src/engine/process-runner.h
    src/engine/process-runner.cpp
    src/engine/store-source.h
    src/engine/store-source.cpp
    src/engine/store-git.h
    src/engine/store-git.cpp
    src/engine/store-client.h
    src/engine/store-client.cpp
    src/engine/store-installer.h
    src/engine/store-installer.cpp
    src/engine/store-signature.h
    src/engine/store-signature.cpp
    src/engine/screenshot/annotation-document.h
    src/engine/screenshot/annotation-document.cpp
    src/engine/screenshot/annotation-renderer.h
    src/engine/screenshot/annotation-renderer.cpp
    src/engine/screenshot/session-detect.h
    src/engine/screenshot/session-detect.cpp
    src/engine/screenshot/portal-response.h
    src/engine/screenshot/portal-response.cpp
    src/engine/screenshot/capture-backend.h
    src/engine/screenshot/capture-backend.cpp
    src/engine/screenshot/qscreen-capture-backend.h
    src/engine/screenshot/qscreen-capture-backend.cpp
    src/engine/screenshot/fake-capture-backend.h
    src/engine/screenshot/fake-capture-backend.cpp
    src/engine/screenshot/image-export-job.h
    src/engine/screenshot/image-export-job.cpp
    src/engine/screenshot/text-recognizer.h
    src/engine/screenshot/text-recognizer.cpp
    src/engine/update-checker.h
    src/engine/update-checker.cpp
    src/engine/update-signing-key.h
    src/engine/update-downloader.h
    src/engine/update-downloader.cpp
    src/engine/update-applier.h
    src/engine/update-applier.cpp
    src/engine/store-publisher.h
    src/engine/store-publisher.cpp
    src/engine/process-manager.h
    src/engine/process-manager.cpp
    src/engine/http-runner.h
    src/engine/http-runner.cpp
    src/engine/http-cookie-store.h
    src/engine/http-cookie-store.cpp
    src/engine/execution-pipeline.h
    src/engine/execution-pipeline.cpp
    src/engine/execution-pipeline-helpers.h
    src/engine/execution-pipeline-helpers.cpp
    src/engine/execution-pipeline-command.cpp
    src/engine/execution-pipeline-env.cpp
    src/engine/execution-pipeline-run.cpp
    src/engine/output-responder-matcher.h
    src/engine/output-responder-matcher.cpp
    src/engine/cron-scheduler.h
    src/engine/cron-scheduler.cpp
    src/engine/project-sync-manager.h
    src/engine/project-sync-manager.cpp
    src/engine/kip-session.h
    src/engine/kip-session.cpp
    src/engine/step-executor.h
    src/engine/runbook-runner.h
    src/engine/runbook-runner.cpp
    src/engine/pipeline-step-executor.h
    src/engine/pipeline-step-executor.cpp
    src/engine/command-language.h
    src/engine/command-language.cpp
    src/engine/script-spill.h
    src/engine/script-spill.cpp
    src/engine/module-files.h
    src/engine/module-files.cpp
    src/engine/ai/ai-types.h
    src/engine/ai/mcp-session.h
    src/engine/ai/mcp-session.cpp
    src/engine/ai/ai-sse-parser.h
    src/engine/ai/ai-sse-parser.cpp
    src/engine/ai/ai-wire.h
    src/engine/ai/ai-wire.cpp
    src/engine/ai/ai-client.h
    src/engine/ai/ai-client.cpp
    src/engine/ai/ai-context.h
    src/engine/ai/ai-context.cpp
    src/engine/ai/agent-session.h
    src/engine/ai/agent-session.cpp
    src/engine/ai/ai-prompts.h
    src/engine/ai/ai-prompts.cpp
    src/engine/ai/manifesto-library.h
    src/engine/ai/manifesto-library.cpp
    src/engine/ai/sample-library.h
    src/engine/ai/sample-library.cpp
    src/engine/ai/command-json.h
    src/engine/ai/command-json.cpp
    src/engine/ai/agent-tool-host.h
    src/engine/ai/agent-toolbox.h
    src/engine/ai/agent-toolbox-internal.h
    src/engine/ai/agent-toolbox.cpp
    src/engine/ai/agent-toolbox-tools.cpp
    src/engine/ai/agent-toolbox-files.cpp
    src/engine/ai/agent-file-sandbox.h
    src/engine/ai/agent-file-sandbox.cpp
    src/engine/ai/agent-toolbox-settings.h
    src/engine/ai/agent-toolbox-settings.cpp
    src/engine/kip-modules/kip-modules.qrc
)

target_include_directories(kai-engine PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kai-engine PUBLIC kai-core Qt6::Core Qt6::Gui Qt6::Network)
if(TARGET Qt6::DBus)
    target_sources(kai-engine PRIVATE
        src/engine/screenshot/portal-capture-backend.h
        src/engine/screenshot/portal-capture-backend.cpp)
    target_link_libraries(kai-engine PUBLIC Qt6::DBus)
    target_compile_definitions(kai-engine PUBLIC KAI_HAVE_DBUS)
endif()
if(WIN32)
    target_link_libraries(kai-engine PUBLIC user32)
endif()
if(KAI_PCH)
    target_precompile_headers(kai-engine REUSE_FROM kai-core)
endif()

# --- Biblioteca "kai-ui": widgets Qt ---
add_library(kai-ui ${KAI_LIB_TYPE}
    src/utils/design-tokens.h
    src/utils/design-tokens.cpp
    src/utils/theme-builder.h
    src/utils/theme-builder.cpp
    src/ui/app-stylesheet.h
    src/ui/app-stylesheet.cpp
    src/ui/features/collections/export-dialog.h
    src/ui/features/collections/export-dialog.cpp
    src/ui/features/collections/import-dialog.h
    src/ui/features/collections/import-dialog.cpp
    src/ui/features/collections/import-selection-dialog.h
    src/ui/features/collections/import-selection-dialog.cpp
    src/ui/features/output/log-line-view.h
    src/ui/features/output/log-line-view.cpp
    src/ui/shared/token-style.h
    src/ui/shared/token-style.cpp
    src/ui/shared/table-utils.h
    src/ui/shared/table-utils.cpp
    src/ui/shared/row-edit-dialog.h
    src/ui/shared/row-edit-dialog.cpp
    src/ui/shared/date-picker-dialog.h
    src/ui/shared/date-picker-dialog.cpp
    src/ui/features/output/code-output-view.h
    src/ui/features/output/code-output-view.cpp
    src/ui/features/output/output-panel.h
    src/ui/features/output/output-panel.cpp
    src/ui/features/output/hook-progress-overlay.cpp
    src/ui/features/output/actions-overlay.cpp
    src/ui/features/output/output-panel-views.h
    src/ui/features/output/output-panel-views.cpp
    src/ui/features/output/output-panel-content.cpp
    src/ui/features/output/output-panel-http.cpp
    src/ui/features/output/output-panel-chrome.cpp
    src/ui/features/output/output-panel-search.cpp
    src/ui/features/output/output-panel-session.cpp
    src/ui/features/output/output-panel-text-sessions.cpp
    src/ui/features/output/output-tabs-bar.h
    src/ui/features/output/output-tabs-bar.cpp
    src/ui/features/output/quick-run-popup.h
    src/ui/features/output/quick-run-popup.cpp
    src/ui/features/docs/doc-links.h
    src/ui/features/docs/doc-links.cpp
    src/ui/features/docs/mermaid-flowchart.h
    src/ui/features/docs/mermaid-flowchart.cpp
    src/ui/features/docs/doc-decorations.h
    src/ui/features/docs/doc-decorations.cpp
    src/ui/features/docs/doc-style.h
    src/ui/features/docs/doc-style.cpp
    src/ui/features/docs/doc-nav-bar.h
    src/ui/features/docs/doc-nav-bar.cpp
    src/ui/features/docs/doc-viewer.h
    src/ui/features/docs/doc-viewer.cpp
    src/ui/features/docs/doc-browser.h
    src/ui/features/docs/doc-viewer-internal.h
    src/ui/features/docs/doc-viewer-helpers.cpp
    src/ui/features/docs/doc-viewer-render.cpp
    src/ui/features/docs/doc-viewer-remote.cpp
    src/ui/features/docs/doc-viewer-search.cpp
    src/ui/features/docs/doc-viewer-navigation.cpp
    src/ui/features/docs/doc-viewer-edit.cpp
    src/ui/features/docs/doc-viewer-session.cpp
    src/ui/features/docs/doc-viewer-notes.cpp
    src/ui/features/docs/doc-viewer-files.cpp
    src/ui/features/docs/document-panel.h
    src/ui/features/docs/document-panel.cpp
    src/ui/features/docs/doc-session-store.h
    src/ui/features/docs/doc-session-store.cpp
    src/ui/features/docs/doc-file-sidebar.h
    src/ui/features/docs/doc-file-sidebar.cpp
    src/ui/features/docs/doc-text-tools.h
    src/ui/features/docs/doc-text-tools.cpp
    src/ui/features/docs/doc-highlighter.h
    src/ui/features/docs/doc-highlighter.cpp
    src/ui/features/docs/doc-code-editor.h
    src/ui/features/docs/doc-code-editor.cpp
    src/ui/features/docs/doc-code-editor-folds.cpp
    src/ui/features/docs/doc-code-editor-completion.cpp
    src/ui/features/docs/doc-folding.h
    src/ui/features/docs/doc-folding.cpp
    src/ui/features/docs/doc-note-refs.h
    src/ui/features/docs/doc-note-refs.cpp
    src/ui/features/docs/doc-code-editor-keys.cpp
    src/ui/features/docs/doc-editor-pane.h
    src/ui/features/docs/doc-editor-pane.cpp
    src/ui/features/docs/doc-tools-menu.h
    src/ui/features/docs/doc-tools-menu.cpp
    src/ui/features/docs/doc-edit-bar.h
    src/ui/features/docs/doc-edit-bar.cpp
    src/ui/features/docs/note-dialog.h
    src/ui/features/docs/note-dialog.cpp
    src/ui/features/docs/doc-search-bar.h
    src/ui/features/docs/doc-search-bar.cpp
    src/ui/features/output/aba-content.h
    src/ui/features/output/aba-content.cpp
    src/ui/features/output/http-wait-view.h
    src/ui/features/output/http-wait-view.cpp
    src/ui/features/output/output-metrics-header.h
    src/ui/features/output/output-metrics-header.cpp
    src/ui/features/output/output-stdout-content.h
    src/ui/features/output/output-stdout-content.cpp
    src/ui/features/output/output-json-content.h
    src/ui/features/output/output-json-content.cpp
    src/ui/features/output/output-http-request-content.h
    src/ui/features/output/output-http-request-content.cpp
    src/ui/features/output/output-http-headers-content.h
    src/ui/features/output/output-http-headers-content.cpp
    src/ui/features/output/pty-terminal-widget.h
    src/ui/features/output/pty-terminal-widget.cpp
    src/ui/shared/inline-code-field.h
    src/ui/shared/inline-code-field.cpp
    src/ui/shared/parameter-field-factory.h
    src/ui/shared/parameter-field-factory.cpp
    src/ui/shared/kip-field-editor.cpp
    src/ui/shared/data-table-widget.h
    src/ui/shared/data-table-widget.cpp
    src/ui/shared/diff-view.h
    src/ui/shared/diff-view.cpp
    src/ui/shared/kip-extra-fields.h
    src/ui/shared/kip-extra-fields.cpp
    src/ui/shared/grid-param-field.h
    src/ui/shared/grid-param-field.cpp
    src/ui/features/output/ansi-text-parser.h
    src/ui/features/output/ansi-text-parser.cpp
    src/ui/shared/fuzzy-search.h
    src/ui/shared/fuzzy-search.cpp
    src/ui/shared/flow-layout.h
    src/ui/shared/flow-layout.cpp
    src/ui/shared/collection-chip-picker.h
    src/ui/shared/collection-chip-picker.cpp
    src/ui/shared/folder-picker-widget.h
    src/ui/shared/folder-picker-widget.cpp
    src/ui/shared/actions-editor-widget.h
    src/ui/shared/actions-editor-widget.cpp
    src/ui/shared/working-dir-field.h
    src/ui/shared/working-dir-field.cpp
    src/ui/features/environments/env-var-autocomplete.h
    src/ui/features/environments/env-var-autocomplete.cpp
    src/ui/features/output/run-mirror-panel.h
    src/ui/features/output/run-mirror-panel.cpp
    src/ui/features/output/terminal-drawer.h
    src/ui/features/output/hook-progress-overlay.h
    src/ui/features/output/actions-overlay.h
    src/ui/features/output/terminal-drawer.cpp
    src/ui/features/collections/project-selector.h
    src/ui/features/collections/project-selector.cpp
    src/ui/features/collections/project-import-options-dialog.h
    src/ui/features/collections/project-import-options-dialog.cpp
    src/ui/features/command-editor/command-tree-widget.h
    src/ui/features/command-editor/command-tree-widget.cpp
    src/ui/features/command-editor/command-tree-widget-internal.h
    src/ui/features/command-editor/command-tree-widget-helpers.cpp
    src/ui/features/command-editor/command-tree-widget-build.cpp
    src/ui/features/command-editor/command-tree-widget-filter.cpp
    src/ui/features/command-editor/command-tree-widget-menus.cpp
    src/ui/features/command-editor/command-tree-widget-selection.cpp
    src/ui/features/command-editor/command-tree-widget-reorder.cpp
    src/ui/features/command-editor/command-tree-widget-appearance.cpp
    src/ui/features/command-editor/command-tree-widget-cards.cpp
    src/ui/features/command-editor/folder-cards-view.h
    src/ui/features/command-editor/folder-cards-view.cpp
    src/ui/features/command-editor/folder-path-bar.h
    src/ui/features/command-editor/folder-path-bar.cpp
    src/ui/features/command-editor/command-tree-widget-actions.cpp
    src/ui/shared/draggable-tree-widget.h
    src/ui/shared/draggable-table-widget.h
    src/ui/shared/collapsible-section-card.h
    src/ui/shared/collapsible-section-card.cpp
    src/ui/features/command-editor/parameter-form-dialog.h
    src/ui/features/command-editor/parameter-form-dialog.cpp
    src/ui/features/http/http-entries-editor-widget.h
    src/ui/features/http/http-entries-editor-widget.cpp
    src/ui/features/http/http-auth-editor-widget.h
    src/ui/features/http/http-auth-editor-widget.cpp
    src/ui/features/http/http-options-editor-widget.h
    src/ui/features/http/http-options-editor-widget.cpp
    src/ui/features/http/http-body-editor-widget.h
    src/ui/features/http/http-body-editor-widget.cpp
    src/ui/features/http/quick-http-edit-dialog.h
    src/ui/features/http/quick-http-edit-dialog.cpp
    src/ui/features/http/quick-folder-http-edit-dialog.h
    src/ui/features/http/quick-folder-http-edit-dialog.cpp
    src/ui/features/http/http-ui.h
    src/ui/features/http/http-defaults-editor-widget.h
    src/ui/features/http/http-defaults-editor-widget.cpp
    src/ui/shared/key-value-editor-widget.h
    src/ui/shared/key-value-editor-widget.cpp
    src/ui/features/output/terminal-profile-dialog.h
    src/ui/features/output/terminal-profile-dialog.cpp
    src/ui/features/output/terminal-profiles-editor-widget.h
    src/ui/features/output/terminal-profiles-editor-widget.cpp
    src/ui/features/command-editor/parameter-editor-widget.h
    src/ui/features/command-editor/parameter-editor-widget.cpp
    src/ui/features/command-editor/parameter-row-dialog.h
    src/ui/features/command-editor/parameter-row-dialog.cpp
    src/ui/features/command-editor/responder-dialog.h
    src/ui/features/command-editor/responder-dialog.cpp
    src/ui/features/command-editor/output-responders-editor-widget.h
    src/ui/features/command-editor/output-responders-editor-widget.cpp
    src/ui/features/command-editor/pipeline-steps-editor-widget.h
    src/ui/features/command-editor/pipeline-steps-editor-widget.cpp
    src/ui/features/command-editor/pipeline-step-dialog.h
    src/ui/features/command-editor/pipeline-step-dialog.cpp
    src/ui/features/command-editor/step-rows-editor.h
    src/ui/features/command-editor/step-rows-editor.cpp
    src/ui/features/command-editor/folder-actions-view.h
    src/ui/features/command-editor/folder-actions-view.cpp
    src/ui/features/command-editor/inline-row-actions.h
    src/ui/features/command-editor/inline-row-actions.cpp
    src/ui/features/command-editor/hooks-editor-widget.h
    src/ui/features/command-editor/hooks-editor-widget.cpp
    src/ui/features/command-editor/execution-conditions-editor-widget.h
    src/ui/features/command-editor/execution-conditions-editor-widget.cpp
    src/ui/features/environments/env-extractors-editor-widget.h
    src/ui/features/environments/env-extractors-editor-widget.cpp
    src/ui/features/environments/declared-env-vars-editor-widget.h
    src/ui/features/environments/declared-env-vars-editor-widget.cpp
    src/ui/features/environments/variable-list-view.h
    src/ui/features/environments/variable-list-view.cpp
    src/ui/features/environments/variables-editor-widget.h
    src/ui/features/environments/variables-editor-widget.cpp
    src/ui/features/environments/dynamic-vars-inspector-widget.h
    src/ui/features/environments/dynamic-vars-inspector-widget.cpp
    src/ui/features/collections/project-detection-strategy.h
    src/ui/features/collections/project-detection-strategy.cpp
    src/ui/features/collections/folder-editor-dialog.h
    src/ui/features/collections/folder-editor-dialog.cpp
    src/ui/features/collections/folder-delete-dialog.cpp
    src/ui/features/command-editor/command-editor-dialog.h
    src/ui/features/command-editor/command-editor-dialog.cpp
    src/ui/features/command-editor/tabs/general-tab.cpp
    src/ui/features/command-editor/tabs/configuration-tab.cpp
    src/ui/features/command-editor/tabs/command-kip-tab.cpp
    src/ui/features/command-editor/tabs/cli-tab.cpp
    src/ui/features/command-editor/tabs/headers-tab.cpp
    src/ui/features/command-editor/tabs/extractors-tab.cpp
    src/ui/features/command-editor/tabs/declared-env-vars-tab.cpp
    src/ui/features/command-editor/tabs/params-tab.cpp
    src/ui/features/command-editor/tabs/responders-tab.cpp
    src/ui/features/command-editor/tabs/steps-tab.cpp
    src/ui/features/command-editor/tabs/conditions-tab.cpp
    src/ui/features/command-editor/tabs/hooks-tab.cpp
    src/ui/features/command-editor/command-json-editor-dialog.h
    src/ui/features/command-editor/command-json-editor-dialog.cpp
    src/ui/shared/top-utility-bar.h
    src/ui/shared/window-control-buttons.h
    src/ui/shared/window-control-buttons.cpp
    src/ui/shared/window-translucency.h
    src/ui/shared/window-translucency.cpp
    src/ui/shared/dialog-frame.h
    src/ui/shared/dialog-frame.cpp
    src/ui/shared/native-window-snap.h
    src/ui/shared/native-window-snap.cpp
    src/ui/shared/native-window-corners.h
    src/ui/shared/native-window-corners.cpp
    src/ui/shared/app-window-frame.h
    src/ui/shared/app-window-frame.cpp
    src/ui/shared/top-utility-bar.cpp
    src/ui/features/settings/settings-dialog.h
    src/ui/features/settings/settings-dialog.cpp
    src/ui/shared/section-nav.h
    src/ui/shared/section-nav.cpp
    src/ui/shared/editor-footer.h
    src/ui/shared/editor-footer.cpp
    src/ui/features/settings/form-page.h
    src/ui/features/settings/form-page.cpp
    src/ui/features/settings/form-pages.h
    src/ui/features/settings/form-pages.cpp
    src/ui/features/settings/theme-picker.h
    src/ui/features/settings/theme-picker.cpp
    src/ui/features/settings/theme-creator-dialog.h
    src/ui/features/settings/theme-creator-dialog.cpp
    src/ui/features/settings/settings-search-keys.h
    src/ui/features/settings/settings-search-keys.cpp
    src/ui/shared/paged-dialog/settings-page.h
    src/ui/shared/paged-dialog/function-page.h
    src/ui/shared/paged-dialog/paged-dialog.h
    src/ui/shared/paged-dialog/paged-dialog.cpp
    src/ui/shared/paged-dialog/page-tree.h
    src/ui/shared/paged-dialog/page-tree.cpp
    src/ui/shared/paged-dialog/search-highlight.h
    src/ui/shared/paged-dialog/search-highlight.cpp
    src/ui/features/settings/tabs/layout-tab.h
    src/ui/features/settings/tabs/layout-tab.cpp
    src/ui/features/settings/tabs/shortcuts-tab.h
    src/ui/features/settings/tabs/shortcuts-tab.cpp
    src/ui/features/settings/tabs/terminals-tab.h
    src/ui/features/settings/tabs/terminals-tab.cpp
    src/ui/features/settings/tabs/notifications-tab.h
    src/ui/features/settings/tabs/settings-form.h
    src/ui/features/settings/tabs/actions-tab.h
    src/ui/features/settings/tabs/actions-tab.cpp
    src/ui/features/settings/tabs/kip-tab.h
    src/ui/features/settings/tabs/kip-tab.cpp
    src/ui/features/settings/tabs/identification-tab.h
    src/ui/features/settings/tabs/identification-tab.cpp
    src/ui/features/settings/tabs/notifications-tab.cpp
    src/ui/shared/manifesto-dialog.h
    src/ui/shared/manifesto-dialog.cpp
    src/ui/shared/help-dialog.h
    src/ui/shared/help-dialog.cpp
    src/ui/shared/help-content.cpp
    src/ui/shared/json-editor-dialog.h
    src/ui/shared/json-editor-dialog.cpp
    src/ui/shared/json-syntax-highlighter.h
    src/ui/shared/json-syntax-highlighter.cpp
    src/ui/shared/lucide-icons.h
    src/ui/shared/lucide-icons.cpp
    src/ui/shared/tray-menu.h
    src/ui/shared/tray-menu.cpp
    src/ui/shared/icon-picker-widget.h
    src/ui/shared/icon-picker-widget.cpp
    src/ui/shared/icon-picker-dialog.h
    src/ui/shared/icon-picker-dialog.cpp
    src/ui/features/collections/collection-editor-dialog.h
    src/ui/features/collections/collection-editor-dialog.cpp
    src/ui/features/collections/tree-view-editor-dialog.h
    src/ui/features/collections/tree-view-editor-dialog.cpp
    src/ui/shared/json-viewer-widget.h
    src/ui/shared/json-viewer-widget.cpp
    src/ui/shared/foldable-json-view.h
    src/ui/shared/foldable-json-view.cpp
    src/ui/shared/file-dialogs.h
    src/ui/shared/file-dialogs.cpp
    src/ui/shared/loading-overlay.h
    src/ui/shared/loading-overlay.cpp
    src/ui/shared/no-scroll-combo-filter.h
    src/ui/features/collections/collection-selector-dialog.h
    src/ui/features/collections/collection-selector-dialog.cpp
    src/ui/features/environments/environment-manager-dialog.h
    src/ui/features/environments/environment-manager-dialog.cpp
    src/ui/features/history/run-history-dialog.h
    src/ui/features/history/run-history-dialog.cpp
    src/ui/features/history/notification-history-dialog.h
    src/ui/features/history/notification-history-dialog.cpp
    assets/icons/icons.qrc
    src/ui/shared/action-sidebar.h
    src/ui/shared/action-sidebar.cpp
    src/ui/shared/shortcut-capture-field.h
    src/ui/shared/shortcut-capture-field.cpp
    src/ui/features/history/process-list-dialog.h
    src/ui/features/history/process-list-dialog.cpp
    src/ui/features/output/logs-panel.h
    src/ui/features/output/logs-panel.cpp
    src/ui/features/kip/kip-chips.h
    src/ui/features/kip/kip-chips.cpp
    src/ui/features/kip/kip-blocks.h
    src/ui/features/kip/kip-blocks.cpp
    src/ui/features/kip/kip-rich-blocks.h
    src/ui/features/kip/kip-rich-blocks.cpp
    src/ui/features/kip/kip-result-card.h
    src/ui/features/kip/kip-result-card.cpp
    src/ui/features/kip/kip-details-drawer.h
    src/ui/features/kip/kip-details-drawer.cpp
    src/ui/features/kip/kip-view.h
    src/ui/features/kip/kip-view.cpp
    src/ui/features/ai/ai-ui-text.h
    src/ui/features/ai/ai-ui-text.cpp
    src/ui/features/ai/ai-profile-dialog.h
    src/ui/features/ai/ai-profile-dialog.cpp
    src/ui/features/ai/ai-chat-widgets.h
    src/ui/features/ai/ai-chat-widgets.cpp
    src/ui/features/ai/ai-tool-card.h
    src/ui/features/ai/ai-tool-card.cpp
    src/ui/features/ai/ai-assist-dialog.h
    src/ui/features/ai/ai-assist-dialog.cpp
    src/ui/features/ai/ai-chat-window.h
    src/ui/features/ai/ai-chat-window.cpp
    src/ui/features/ai/mcp-bridge.h
    src/ui/features/ai/mcp-bridge.cpp
    src/ui/features/ai/main-window-agent-host.h
    src/ui/features/ai/main-window-agent-host.cpp
    src/ui/features/settings/tabs/ai-tab.h
    src/ui/features/settings/tabs/ai-tab.cpp
    src/ui/layout/layout-model.h
    src/ui/layout/layout-model.cpp
    src/ui/layout/layout-ops.h
    src/ui/layout/layout-ops.cpp
    src/ui/layout/layout-store.h
    src/ui/layout/layout-store.cpp
    src/ui/layout/view-registry.h
    src/ui/layout/view-registry.cpp
    src/ui/layout/view-zone.h
    src/ui/layout/view-zone.cpp
    src/ui/layout/zone-rail.h
    src/ui/layout/zone-rail.cpp
    src/ui/layout/drop-overlay.h
    src/ui/layout/drop-overlay.cpp
    src/ui/layout/floating-view-window.h
    src/ui/layout/floating-view-window.cpp
    src/ui/layout/dock-host.h
    src/ui/layout/dock-host.cpp
    src/ui/layout/fit-board.h
    src/ui/layout/fit-board.cpp
    src/ui/layout/panel-card.h
    src/ui/layout/panel-card.cpp
    src/ui/shared/panel-corners.h
    src/ui/shared/panel-corners.cpp
    src/ui/layout/layout-controller.h
    src/ui/layout/layout-controller.cpp
    src/ui/main-window.h
    src/ui/main-window-internal.h
    src/ui/main-window.cpp
    src/ui/main-window-actions.cpp
    src/ui/main-window-config-io.cpp
    src/ui/main-window-crud.cpp
    src/ui/main-window-docs.cpp
    src/ui/main-window-external.cpp
    src/ui/main-window-instances.cpp
    src/ui/main-window-layout.cpp
    src/ui/main-window-output.cpp
    src/ui/main-window-palette.cpp
    src/ui/main-window-trees.cpp
    src/ui/main-window-processes.cpp
    src/ui/main-window-pipelines.cpp
    src/ui/main-window-project-import.cpp
    src/ui/main-window-store.cpp
    src/ui/main-window-screenshot.cpp
    src/ui/shared/global-hotkey-registry.h
    src/ui/shared/global-hotkey-registry.cpp
    src/ui/features/screenshot/stamps.h
    src/ui/features/screenshot/stamps.cpp
    src/ui/features/screenshot/stamp-picker-popup.h
    src/ui/features/screenshot/stamp-picker-popup.cpp
    src/ui/features/screenshot/pin-window.h
    src/ui/features/screenshot/pin-window.cpp
    src/ui/features/screenshot/capture-session.h
    src/ui/features/screenshot/capture-session.cpp
    src/ui/features/screenshot/capture-toolbar.h
    src/ui/features/screenshot/capture-toolbar.cpp
    src/ui/features/screenshot/capture-overlay.h
    src/ui/features/screenshot/capture-overlay.cpp
    src/ui/features/screenshot/screenshot-controller.h
    src/ui/features/screenshot/screenshot-controller.cpp
    src/ui/features/settings/tabs/screenshot-tab.h
    src/ui/features/settings/tabs/screenshot-tab.cpp
    src/ui/main-window-bundle.cpp
    src/ui/main-window-updates.cpp
    src/ui/features/updates/update-auto-check.h
    src/ui/features/updates/update-auto-check.cpp
    src/ui/features/updates/update-dialog.h
    src/ui/features/updates/update-dialog.cpp
    src/ui/features/store/store-provider-dialog.h
    src/ui/features/store/store-provider-dialog.cpp
    src/ui/features/store/store-preview-dialog.h
    src/ui/features/store/store-preview-dialog.cpp
    src/ui/features/store/store-window.h
    src/ui/features/store/store-window.cpp
    src/ui/features/settings/tabs/store-tab.h
    src/ui/features/settings/tabs/store-tab.cpp
    src/ui/main-window-run.cpp
    src/ui/main-window-selection.cpp
    src/ui/main-window-settings.cpp
    src/ui/main-window-shell.cpp
    src/ui/main-window-window.cpp
    src/ui/external-run-session.h
    src/ui/external-run-session.cpp
    src/ui/shared/welcome-screen.h
    src/ui/shared/welcome-screen.cpp
    src/ui/shared/whats-new.h
    src/ui/shared/whats-new.cpp
    src/ui/shared/expand-collapse-bar.h
    src/ui/shared/expand-collapse-bar.cpp
    src/ui/shared/overflow-indicator.h
    src/ui/shared/overflow-indicator.cpp
    src/ui/shared/panel-frame.h
    src/ui/shared/panel-frame.cpp
    src/ui/shared/flat-tab-bar.h
    src/ui/shared/flat-tab-bar.cpp
    src/ui/shared/tab-strip-background.h
    src/ui/shared/tab-strip-background.cpp
    src/ui/shared/item-actions-bar.h
    src/ui/shared/item-actions-bar.cpp
    src/ui/shared/adaptive-button.h
    src/ui/shared/adaptive-button.cpp
    src/ui/shared/identification-chips.h
    src/ui/shared/identification-chips.cpp
    src/ui/shared/search-line-edit.h
    src/ui/shared/search-line-edit.cpp
    src/ui/shared/combo-popup-filter.h
    src/ui/shared/combo-popup-filter.cpp
    src/ui/shared/key-trace-filter.h
    src/ui/shared/key-trace-filter.cpp
    src/ui/shared/open-time-filter.h
    src/ui/shared/open-time-filter.cpp
    src/ui/shared/status-line.h
    src/ui/shared/status-line.cpp
    src/ui/shared/action-group-container.h
    src/ui/shared/action-group-container.cpp
    src/ui/shared/shortcuts-manager-widget.h
    src/ui/shared/shortcuts-manager-widget.cpp
    src/ui/shared/storage-manager-widget.h
    src/ui/shared/storage-manager-widget.cpp
)

target_include_directories(kai-ui PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kai-ui PUBLIC kai-core kai-engine Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg QHotkey::QHotkey vterm)
if(KAI_PCH)
    target_precompile_headers(kai-ui PRIVATE
        <QtCore/QDateTime> <QtCore/QDir> <QtCore/QFile> <QtCore/QHash> <QtCore/QJsonArray> <QtCore/QJsonDocument>
        <QtCore/QJsonObject> <QtCore/QList> <QtCore/QMap> <QtCore/QObject> <QtCore/QPointer> <QtCore/QSet>
        <QtCore/QString> <QtCore/QStringList> <QtCore/QTimer> <QtCore/QVariant>
        <QtGui/QAction> <QtGui/QColor> <QtGui/QFont> <QtGui/QIcon> <QtGui/QKeyEvent> <QtGui/QMouseEvent>
        <QtGui/QPainter> <QtGui/QPainterPath> <QtGui/QPixmap>
        <QtWidgets/QApplication> <QtWidgets/QCheckBox> <QtWidgets/QComboBox> <QtWidgets/QDialog>
        <QtWidgets/QHBoxLayout> <QtWidgets/QLabel> <QtWidgets/QLineEdit> <QtWidgets/QMenu>
        <QtWidgets/QPushButton> <QtWidgets/QToolButton> <QtWidgets/QVBoxLayout> <QtWidgets/QWidget>
        <algorithm> <functional> <memory> <optional> <variant> <vector>)
endif()

# Windows: dwmapi fornece DwmSetWindowAttribute, usado pelo backdrop nativo
# (Mica/Acrylic) do modo "material líquido". user32 fornece
# SetForegroundWindow/AttachThreadInput/BringWindowToTop, usados pra
# forçar a janela pra frente ao reexibir via atalho GLOBAL (ver
# forceForegroundOnWindows em main-window-window.cpp) — normalmente já vem
# linkada transitivamente por Qt, mas explícito evita depender disso.
if(WIN32)
    target_link_libraries(kai-ui PRIVATE dwmapi user32)
endif()

# --- Biblioteca "kai-ipc": servidor/cliente CLI via QLocalServer ---
add_library(kai-ipc ${KAI_LIB_TYPE}
    src/ipc/ipc-server.h
    src/ipc/ipc-server.cpp
    src/ipc/cli-client.h
    src/ipc/cli-client.cpp
    src/ipc/stream-channel.h
    src/ipc/stream-channel.cpp
)
target_include_directories(kai-ipc PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kai-ipc PUBLIC kai-core Qt6::Core Qt6::Network)
if(KAI_PCH)
    target_precompile_headers(kai-ipc REUSE_FROM kai-core)
endif()

# --- Biblioteca "kai-cli": modo LOCAL de CLI Paths (ver src/cli/cli-local-
# executor.h) — fica ACIMA de kai-ui na hierarquia de dependência (kai-ui
# NÃO pode depender dela, senão vira ciclo), porque precisa reaproveitar
# tanto ui::ProjectSelector (parser de kai.json/kai.yml, vive em kai-ui)
# quanto engine::ExecutionPipeline (motor de execução, vive em kai-engine)
# juntos — nenhuma das duas bibliotecas existentes pode depender da outra
# na direção que isto exigiria.
add_library(kai-cli ${KAI_LIB_TYPE}
    src/cli/cli-store.h
    src/cli/cli-store.cpp
    src/cli/cli-screenshot-verb.h
    src/cli/cli-screenshot-verb.cpp
    src/cli/cli-version-check.h
    src/cli/cli-version-check.cpp
    src/cli/cli-local-executor.h
    src/cli/cli-local-executor.cpp
    src/cli/terminal-mode-filter.h
    src/cli/terminal-mode-filter.cpp
    src/cli/app-delegate.h
    src/cli/cli-completion.h
    src/cli/cli-help-format.h
    src/cli/cli-mcp.h
    src/cli/cli-mcp.cpp
    src/cli/cli-app-verbs.h
    src/cli/cli-init.h
    src/cli/cli-init.cpp
    src/cli/cli-kip-helper.h
    src/cli/cli-kip-helper.cpp
    src/cli/cli-app-verbs.cpp
    src/cli/cli-help-format.cpp
    src/cli/cli-completion.cpp
    src/cli/completion-installer.h
    src/cli/completion-installer.cpp
    src/cli/terminal-input.h
    src/cli/terminal-input.cpp
    src/cli/app-delegate.cpp
)
target_include_directories(kai-cli PUBLIC ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(kai-cli PUBLIC kai-core kai-engine kai-ui kai-ipc Qt6::Core Qt6::Widgets Qt6::Network)
if(KAI_PCH)
    target_precompile_headers(kai-cli REUSE_FROM kai-ui)
endif()

# O cabeçalho pré-compilado é reaproveitado entre bibliotecas: sem o macro <lib>_EXPORTS (que nada usa), que é
# diferente em cada uma e faz o compilador descartá-lo.
set_target_properties(kai-core kai-engine kai-ui kai-ipc kai-cli PROPERTIES DEFINE_SYMBOL "")

# --- Binário principal ---
# WIN32: no Windows, marca o executável como GUI app (subsystem WINDOWS),
# evitando que um console (terminal) seja aberto ao rodar o Kai — que é um
# app de bandeja/GUI. Em Linux/macOS a flag é ignorada pelo CMake, sem
# efeito no build nativo.
add_executable(kai WIN32 src/main.cpp)
target_link_libraries(kai PRIVATE kai-core kai-engine kai-ui kai-ipc kai-cli Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network)
if(UNIX AND NOT APPLE)
    # Nomes de função na pilha gravada pelo crash-reporter (backtrace_symbols_fd só vê símbolos exportados).
    target_link_options(kai PRIVATE -rdynamic)
endif()

# kai.com (só Windows): o lado de CONSOLE do kai.exe. O kai.exe é GUI (sem console próprio) e, num terminal que
# hospeda o shell num pseudo-console (o do PhpStorm), a saída do CLI some. Este programa de console é o `kai` que o
# terminal acha primeiro (.com vem antes de .exe no PATHEXT): roda o kai.exe ao lado, com os mesmos argumentos, e
# espera. Ver src/console-shim.cpp. Só WinAPI: linkado estático, sem DLLs para distribuir.
if(WIN32)
    add_executable(kai-console src/console-shim.cpp)
    set_target_properties(kai-console PROPERTIES OUTPUT_NAME kai SUFFIX ".com")
    if(MINGW)
        target_link_options(kai-console PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
endif()

# Ícone do executável no Windows: compila o recurso .rc (que referencia
# packaging/windows/kai.ico) e o adiciona ao alvo. Sem isto, o Windows
# mostra um ícone genérico na barra de tarefas/Explorer/alt-tab. Em
# Linux/macOS este bloco é ignorado.
if(WIN32)
    enable_language(RC)
    # VERSIONINFO do kai.exe e do kai.com: mesmo ProductName/ProductVersion.
    string(REPLACE "." "," KAI_VERSION_CSV "${PROJECT_VERSION}.0")
    configure_file(packaging/windows/kai-version.h.in ${CMAKE_BINARY_DIR}/generated/kai-version.h @ONLY)
    set(KAI_RC_FLAGS "-I${CMAKE_SOURCE_DIR}/packaging/windows -I${CMAKE_BINARY_DIR}/generated")
    target_sources(kai PRIVATE packaging/windows/kai.rc)
    set_source_files_properties(packaging/windows/kai.rc PROPERTIES COMPILE_FLAGS "${KAI_RC_FLAGS}")
    target_sources(kai-console PRIVATE packaging/windows/kai-console.rc)
    set_source_files_properties(packaging/windows/kai-console.rc PROPERTIES COMPILE_FLAGS "${KAI_RC_FLAGS}")
endif()

# --- Testes (Qt Test) ---
# Podem ser desligados no cross-compile Windows (onde compilar os testes
# sob wine é instável e desnecessário para gerar o kai.exe/instalador).
# No Linux ficam ON por padrão. Uso: -DKAI_BUILD_TESTS=OFF
option(KAI_BUILD_TESTS "Compila a suíte de testes (Qt Test)" ON)
if(KAI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
