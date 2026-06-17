# 3.24 exigido por FetchContent OVERRIDE_FIND_PACKAGE (usado para satisfazer o
# find_package(SPIRV-Headers CONFIG REQUIRED) que o ggml-vulkan do whisper.cpp
# v1.8.6 introduziu, sem instalar spirv-headers-devel no sistema — build self-contained).
cmake_minimum_required(VERSION 3.24)
project(transcritor VERSION 0.1.0 LANGUAGES CXX)

# ── Requer Ninja: cmake -G Ninja -B build ────────────────────────────────────
# Para reconfigurar: rm -rf build && cmake -G Ninja -B build
if(NOT CMAKE_GENERATOR MATCHES "Ninja")
    message(WARNING "Generator '${CMAKE_GENERATOR}' detectado. Use Ninja: cmake -G Ninja -B build")
endif()

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# Módulos CMake próprios (cmake/*.cmake — ex.: SherpaOnnx.cmake).
list(PREPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

# Cache de downloads do FetchContent FORA do build dir, p/ sobreviver a
# `rm -rf build` (reprodutível: máquina limpa rebaixa por URL+hash; máquina com
# cache reusa). Override com -DFETCHCONTENT_BASE_DIR=<dir>. NÃO usar /tmp
# (efêmero) — a auditoria condenou deps em /tmp. Detalhe: docs/RUNTIME_GPU.md.
if(NOT FETCHCONTENT_BASE_DIR)
    if(DEFINED ENV{TRANSCRITOR_DEPS_CACHE})
        set(FETCHCONTENT_BASE_DIR "$ENV{TRANSCRITOR_DEPS_CACHE}"
            CACHE PATH "Cache de downloads do FetchContent" FORCE)
    else()
        set(FETCHCONTENT_BASE_DIR "$ENV{HOME}/.cache/transcritor-deps"
            CACHE PATH "Cache de downloads do FetchContent" FORCE)
    endif()
endif()

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

# Compiler flags
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_DEBUG "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# ── Hardening (ID-206) — mitigações de exploração p/ binário médico (PII saúde) ─
# Aplicado SÓ em Release: _FORTIFY_SOURCE e _GLIBCXX_ASSERTIONS exigem otimização
# (-O1+) p/ efeito; em Debug (-O0) viram ruído/warnings sem proteção real.
#   _FORTIFY_SOURCE=3   : checa overflow em libc (memcpy/strcpy/sprintf...) em runtime
#   stack-protector-strong : canário de pilha em funções com arrays/refs a locais
#   stack-clash-protection : impede salto sobre a guard page (stack-clash attacks)
#   cf-protection=full     : CET (IBT+SHSTK) contra ROP/JOP — x86 apenas
#   _GLIBCXX_ASSERTIONS    : bounds-check em std::vector/string/etc (libstdc++)
#   PIE + full RELRO       : ASLR do executável + GOT read-only (anti GOT-overwrite)
if(CMAKE_BUILD_TYPE STREQUAL "Release")
    # PIE pelo mecanismo nativo do CMake (policy CMP0083) — propaga -fPIE p/ a lib
    # estática transcritor_core E -pie p/ o executável, de forma portável por target.
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)

    add_compile_options(
        # -U antes de -D evita "warning: _FORTIFY_SOURCE redefined": o spec
        # redhat-hardened-cc1 do Fedora já injeta =3 por padrão.
        -U_FORTIFY_SOURCE
        -D_FORTIFY_SOURCE=3
        -fstack-protector-strong
        -fstack-clash-protection
        -D_GLIBCXX_ASSERTIONS
    )
    add_link_options(
        # full RELRO: relocations resolvidas no load (now) e GOT marcado read-only.
        -Wl,-z,relro,-z,now
    )

    # CET (cf-protection) é específico de x86/x86_64; em aarch64 o GCC rejeita a flag.
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64|i[3-6]86")
        add_compile_options(-fcf-protection=full)
    endif()
endif()

# ── Qt6 ──────────────────────────────────────────────────────────────────────
# Qt6WaylandClient obrigatório: CLAUDE.md global mandato Wayland-native
find_package(Qt6 COMPONENTS
    Core Gui Widgets Multimedia Sql Network DBus Concurrent WaylandClient
    REQUIRED)

# ── OpenSSL ──────────────────────────────────────────────────────────────────
find_package(OpenSSL REQUIRED)

# ── Dependências via pkg-config ───────────────────────────────────────────────
find_package(PkgConfig REQUIRED)
pkg_check_modules(AVCODEC    REQUIRED IMPORTED_TARGET libavcodec)
pkg_check_modules(AVFORMAT   REQUIRED IMPORTED_TARGET libavformat)
pkg_check_modules(AVUTIL     REQUIRED IMPORTED_TARGET libavutil)
pkg_check_modules(SWRESAMPLE REQUIRED IMPORTED_TARGET libswresample)
pkg_check_modules(RNNOISE    REQUIRED IMPORTED_TARGET rnnoise)
pkg_check_modules(ONNXRUNTIME REQUIRED IMPORTED_TARGET libonnxruntime)
# FFT real→complexo: pocketfft vendored (BSD-3, header-only) em third_party/.
# Substitui a FFTW3/FFTW3F (GPL-2.0-or-later) — remediação de licença ADR-0006 / A1.

# ── glslc (SPIR-V compiler — necessário para GGML_VULKAN, ID 03) ─────────────
find_program(GLSLC_EXECUTABLE glslc)
if(NOT GLSLC_EXECUTABLE)
    message(WARNING "glslc não encontrado. Shaders SPIR-V não serão recompilados. Instalar: dnf install glslc")
else()
    message(STATUS "glslc encontrado: ${GLSLC_EXECUTABLE}")
endif()

# ── GPU: CUDA / Vulkan ───────────────────────────────────────────────────────
find_package(CUDA QUIET)
if(CUDA_FOUND)
    add_definitions(-DHAS_CUDA)
endif()

find_package(Vulkan QUIET)
if(Vulkan_FOUND)
    add_definitions(-DHAS_VULKAN)
endif()

# ── whisper.cpp via FetchContent ─────────────────────────────────────────────
include(FetchContent)

# SPIRV-Headers self-contained (NÃO instalar spirv-headers-devel no sistema).
# O ggml-vulkan da whisper.cpp v1.8.6 introduziu
# `find_package(SPIRV-Headers CONFIG REQUIRED)` em
# ggml/src/ggml-vulkan/CMakeLists.txt. Com OVERRIDE_FIND_PACKAGE (CMake 3.24+),
# esse find_package é redirecionado automaticamente para este FetchContent —
# o ggml-vulkan o enxerga como satisfeito sem precisar do pacote de sistema.
# GIT_TAG vulkan-sdk-1.4.341.0 casa com os vulkan-headers 1.4.341 do sistema.
set(SPIRV_HEADERS_SKIP_EXAMPLES ON CACHE BOOL "" FORCE)
set(SPIRV_HEADERS_SKIP_INSTALL  ON CACHE BOOL "" FORCE)
FetchContent_Declare(
    SPIRV-Headers
    GIT_REPOSITORY https://github.com/KhronosGroup/SPIRV-Headers.git
    GIT_TAG 04f10f650d514df88b76d25e83db360142c7b174 # vulkan-sdk-1.4.341.0
    OVERRIDE_FIND_PACKAGE
)
FetchContent_MakeAvailable(SPIRV-Headers)

FetchContent_Declare(
    whisper
    GIT_REPOSITORY https://github.com/ggerganov/whisper.cpp.git
    GIT_TAG 23ee03506a91ac3d3f0071b40e66a430eebdfa1d # tag: v1.8.6 (ID-323: VAD Silero nativo)
)
set(WHISPER_BUILD_TESTS       OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES    OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SHARED_LIB  OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN               ON  CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(whisper)

# O ggml-vulkan da whisper.cpp v1.8.6 faz `find_package(SPIRV-Headers CONFIG REQUIRED)`
# (satisfeito acima pelo OVERRIDE_FIND_PACKAGE), porém NÃO linka o target — assume que
# os headers SPIR-V já estão num include path global (ex.: Vulkan SDK no PATH). Como o
# nosso fetch é self-contained, propagamos manualmente o include dir do SPIRV-Headers
# para o alvo ggml-vulkan, senão ggml-vulkan.cpp:48 falha com
# "fatal error: spirv/unified1/spirv.hpp: arquivo inexistente".
if(TARGET ggml-vulkan AND TARGET SPIRV-Headers::SPIRV-Headers)
    target_link_libraries(ggml-vulkan PRIVATE SPIRV-Headers::SPIRV-Headers)
endif()

# ── CTranslate2 (faster-whisper backend, ID-131/131b) — opcional ─────────────
# DOIS caminhos de build:
#
#  A) WITH_FASTER_WHISPER_CUDA=ON (DEFAULT quando WITH_FASTER_WHISPER=ON):
#     Linka contra a libct2 PRÉ-COMPILADA COM CUDA do wheel Python (faster-whisper /
#     ctranslate2 pip), pois compilar CTranslate2 com o CUDA toolkit é INVIÁVEL nesta
#     máquina (GCC 16.1 + nvcc ausente/incompatível). A .so do wheel é v4.7.1, ABI
#     _cxx11 compatível com GCC 16, e faz dlopen LAZY das libs CUDA (o LINK não
#     precisa de CUDA; só o RUNTIME via LD_LIBRARY_PATH — ver docs/RUNTIME_GPU.md).
#     Headers: clone v4.7.1 (casam EXATO com a .so). Override de paths via cache vars.
#
#  B) WITH_FASTER_WHISPER_CUDA=OFF:
#     FetchContent compila o CTranslate2 v4.7.2 from-source em modo CPU-only INT8
#     (sem CUDA). Fallback portátil para máquinas sem o wheel CUDA.
option(WITH_FASTER_WHISPER "Compilar MotorFasterWhisper com CTranslate2" OFF)
option(WITH_FASTER_WHISPER_CUDA
       "Linkar contra a libct2-CUDA do wheel Python (GPU NVIDIA via int8_float16)" ON)

if(WITH_FASTER_WHISPER AND WITH_FASTER_WHISPER_CUDA)
    # Caminho A — libct2-CUDA do wheel + headers v4.7.1.
    # Local da .so do wheel (ctranslate2.libs). Override com -DCT2_WHEEL_LIBS_DIR=...
    set(CT2_WHEEL_LIBS_DIR
        "$ENV{HOME}/.local/lib/python3.14/site-packages/ctranslate2.libs"
        CACHE PATH "Diretório com libctranslate2-*.so.4.7.1 e libgomp-*.so do wheel")
    # Headers v4.7.1 (git clone --branch v4.7.1). Override com -DCT2_INCLUDE_DIR=...
    set(CT2_INCLUDE_DIR
        "/tmp/CTranslate2-471/include"
        CACHE PATH "Diretório include/ do CTranslate2 v4.7.1 (headers casam com a .so do wheel)")

    file(GLOB CT2_SO   "${CT2_WHEEL_LIBS_DIR}/libctranslate2-*.so.4.7.1")
    file(GLOB CT2_GOMP "${CT2_WHEEL_LIBS_DIR}/libgomp-*.so.1.0.0")

    if(NOT CT2_SO)
        message(FATAL_ERROR
            "WITH_FASTER_WHISPER_CUDA=ON mas não achei libctranslate2-*.so.4.7.1 em "
            "${CT2_WHEEL_LIBS_DIR}. Instale o wheel (pip install ctranslate2==4.7.1) ou "
            "passe -DCT2_WHEEL_LIBS_DIR=<dir>.")
    endif()
    if(NOT EXISTS "${CT2_INCLUDE_DIR}/ctranslate2/models/whisper.h")
        message(FATAL_ERROR
            "WITH_FASTER_WHISPER_CUDA=ON mas headers v4.7.1 ausentes em ${CT2_INCLUDE_DIR}. "
            "Rode: git clone --depth 1 --branch v4.7.1 "
            "https://github.com/OpenNMT/CTranslate2 /tmp/CTranslate2-471 "
            "(ou passe -DCT2_INCLUDE_DIR=<dir>).")
    endif()

    list(GET CT2_SO 0 CT2_SO_PATH)
    # IMPORTED target encapsula a .so do wheel (não-owning; runtime via LD_LIBRARY_PATH).
    add_library(ctranslate2_wheel SHARED IMPORTED)
    set_target_properties(ctranslate2_wheel PROPERTIES
        IMPORTED_LOCATION "${CT2_SO_PATH}"
        INTERFACE_INCLUDE_DIRECTORIES "${CT2_INCLUDE_DIR}")
    # SONAME do .so é libctranslate2-<hash>.so.4 — o linker precisa do -rpath-link para
    # resolver a libgomp do wheel (NEEDED da libct2) em tempo de LINK. Lista de flags
    # (cada elemento é um argv separado para target_link_options).
    set(CT2_LINK_FLAGS "-Wl,-rpath-link,${CT2_WHEEL_LIBS_DIR}")
    if(CT2_GOMP)
        list(GET CT2_GOMP 0 CT2_GOMP_PATH)
        get_filename_component(CT2_GOMP_NAME "${CT2_GOMP_PATH}" NAME)
        list(APPEND CT2_LINK_FLAGS "-L${CT2_WHEEL_LIBS_DIR}" "-l:${CT2_GOMP_NAME}")
    endif()

    add_compile_definitions(HAS_FASTER_WHISPER)
    message(STATUS "MotorFasterWhisper: libct2-CUDA do wheel (${CT2_SO_PATH}) — GPU NVIDIA int8_float16.")
    message(STATUS "MotorFasterWhisper: headers v4.7.1 em ${CT2_INCLUDE_DIR}.")

elseif(WITH_FASTER_WHISPER)
    # Caminho B — from-source CPU-only INT8 (sem CUDA).
    set(WITH_MKL         OFF  CACHE BOOL   "" FORCE)
    set(WITH_OPENBLAS    OFF  CACHE BOOL   "" FORCE)
    set(WITH_DNNL        OFF  CACHE BOOL   "" FORCE)
    set(WITH_RUY         OFF  CACHE BOOL   "" FORCE)
    set(WITH_CUDA        OFF  CACHE BOOL   "" FORCE)
    set(BUILD_CLI        OFF  CACHE BOOL   "" FORCE)
    set(BUILD_TESTS      OFF  CACHE BOOL   "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL   "" FORCE)
    set(OPENMP_RUNTIME   "COMP" CACHE STRING "" FORCE)
    FetchContent_Declare(
        ctranslate2
        GIT_REPOSITORY https://github.com/OpenNMT/CTranslate2.git
        GIT_TAG        452375eb9ff0ee10dd2886af903efc4dd188aabf # tag: v4.7.2
        GIT_SUBMODULES "third_party/cpu_features;third_party/spdlog"
    )
    FetchContent_MakeAvailable(ctranslate2)
    add_compile_definitions(HAS_FASTER_WHISPER)
    message(STATUS "MotorFasterWhisper: CTranslate2 v4.7.2 from-source habilitado (CPU-only INT8).")
else()
    message(STATUS "MotorFasterWhisper: desativado (use -DWITH_FASTER_WHISPER=ON para habilitar).")
endif()

# ── sherpa-onnx (engine STT + diarização, reescrita-core-sherpa, R1.1) ────────
# Engine zero-Python sobre onnxruntime COM CUDA. Integração reprodutível
# (tarball + wheels NVIDIA por URL+SHA256, sem /tmp, sem ollama) isolada em
# cmake/SherpaOnnx.cmake. ON: define HAS_SHERPA_ONNX + alvo sherpa_onnx::cxx.
# OFF: nada é linkado (código futuro fica atrás de #ifdef HAS_SHERPA_ONNX).
# O adapter de produção (R1.3) e o empacotamento distribuível (R3) vêm depois;
# aqui só o BUILD + RUNTIME LOCAL precisam funcionar reprodutivelmente.
option(WITH_SHERPA_ONNX "Integrar o engine sherpa-onnx (CUDA) ao build" ON)
if(WITH_SHERPA_ONNX)
    include(SherpaOnnx)
else()
    message(STATUS "sherpa-onnx: desativado (use -DWITH_SHERPA_ONNX=ON para habilitar).")
endif()

# ── QtKeychain (guarda da chave-mestra no keyring do SO, ID-169 / ADR-0002) ───
# Abstrai Secret Service (ksecretd) e KWallet (kwalletd6). Preferimos o pacote do
# sistema (qtkeychain-qt6) quando presente; caso contrário buildamos só a lib via
# FetchContent com tag FIXA (build reproduzível, ID-03). O nome do pacote/target
# varia entre distros: tentamos Qt6Keychain (padrão atual) e QtKeychain (legado).
find_package(Qt6Keychain QUIET)
if(NOT Qt6Keychain_FOUND)
    find_package(QtKeychain QUIET)
endif()

if(Qt6Keychain_FOUND OR QtKeychain_FOUND)
    message(STATUS "QtKeychain: pacote do sistema encontrado.")
else()
    message(STATUS "QtKeychain: ausente no sistema — buildando via FetchContent (v0.15.0).")
    # Pin em 0.15.0: release estável (jan/2025), mesma série do pacote Fedora 44
    # (qtkeychain-qt6-0.15.0), garantindo paridade de comportamento entre o build
    # local-com-pacote e o build reproduzível. Inclui QKeychain::isAvailable().
    set(BUILD_TEST_APPLICATION OFF CACHE BOOL "" FORCE)  # não buildar o app de teste do upstream
    set(BUILD_TRANSLATIONS     OFF CACHE BOOL "" FORCE)  # sem .qm — não precisamos das traduções
    set(QTKEYCHAIN_STATIC      ON  CACHE BOOL "" FORCE)  # lib estática: single-binary, sem .so extra
    set(BUILD_WITH_QT6         ON  CACHE BOOL "" FORCE)  # forçar Qt6 (evita autodetecção p/ Qt5)
    FetchContent_Declare(
        qtkeychain
        GIT_REPOSITORY https://github.com/frankosterfeld/qtkeychain.git
        GIT_TAG        ad7344c45a86a4f66cbafc4b081b5f7b876cb0b7 # tag: 0.15.0
    )
    FetchContent_MakeAvailable(qtkeychain)
endif()

# ── moodycamel::concurrentqueue (header-only, lock-free MPMC queue) ───────────
FetchContent_Declare(
    moodycamel
    GIT_REPOSITORY https://github.com/cameron314/concurrentqueue.git
    GIT_TAG        6dd38b8a1dbaa7863aa907045f32308a56a6ff5d # tag: v1.0.4
)
FetchContent_MakeAvailable(moodycamel)
# Header-only: adiciona diretório de include diretamente
include_directories(${moodycamel_SOURCE_DIR})

# ── RPATH ($ORIGIN — build reproduzível, ID 03) ───────────────────────────────
# $ORIGIN: localiza libs relativas ao binário, sem depender de paths absolutos
set(CMAKE_SKIP_BUILD_RPATH FALSE)
set(CMAKE_BUILD_WITH_INSTALL_RPATH FALSE)
set(CMAKE_INSTALL_RPATH "$ORIGIN;$ORIGIN/../lib")
set(CMAKE_INSTALL_RPATH_USE_LINK_PATH TRUE)
# Build RPATH: paths absolutos do build dir (ok em desenvolvimento)
list(APPEND CMAKE_BUILD_RPATH
    "${CMAKE_BINARY_DIR}/_deps/whisper-build/src"
    "${CMAKE_BINARY_DIR}/_deps/whisper-build/ggml/src"
)
# Flag booleana para teste ATDD (ID 03): confirma que $ORIGIN foi configurado
add_compile_definitions(INSTALL_RPATH_HAS_ORIGIN=1)

# ── OpenBLAS ─────────────────────────────────────────────────────────────────
find_package(BLAS QUIET)
if(NOT BLAS_FOUND)
    find_library(BLAS_LIBRARY NAMES openblas PATHS /usr/lib /usr/lib64)
endif()

# ── Include directories ───────────────────────────────────────────────────────
include_directories(
    ${CMAKE_SOURCE_DIR}/include
    ${CMAKE_SOURCE_DIR}/include/app
    ${CMAKE_SOURCE_DIR}/include/backend
    ${CMAKE_SOURCE_DIR}/include/middleware
    ${CMAKE_SOURCE_DIR}/include/frontend
    ${CMAKE_SOURCE_DIR}/include/utils
    ${CMAKE_SOURCE_DIR}/include/foundation
    ${CMAKE_SOURCE_DIR}/third_party/pocketfft
    ${whisper_SOURCE_DIR}
    ${AVCODEC_INCLUDE_DIRS}
    ${AVFORMAT_INCLUDE_DIRS}
    ${AVUTIL_INCLUDE_DIRS}
    ${SWRESAMPLE_INCLUDE_DIRS}
)

# ── Source files ──────────────────────────────────────────────────────────────
set(SOURCES
    src/main.cpp
    src/app/app_bootstrap.cpp
    src/app/controlador_export.cpp
    src/foundation/foundation.cpp
    src/foundation/IDownloadModelos.cpp
    src/foundation/IFoundation.cpp
    src/foundation/IProcessadorComandos.cpp
    src/foundation/IAudioCaptura.cpp

    # Backend
    src/backend/capturador_audio.cpp
    src/backend/motor_whisper.cpp
    src/backend/motor_faster_whisper.cpp
    src/backend/motor_sherpa_whisper.cpp
    src/backend/motor_diarizacao_pyannote.cpp
    src/backend/motor_diarizacao_sherpa.cpp
    src/backend/diarizacao_async.cpp
    src/backend/segmentador_pyannote.cpp
    src/backend/gerenciador_modelos.cpp
    src/backend/gerenciador_download.cpp
    src/backend/resolvedor_chave_mestra.cpp
    src/backend/armazenamento_seguro_keychain.cpp
    src/backend/model_checksum.cpp
    src/backend/leitor_escritor_arquivos.cpp
    src/backend/derivador_argon2id.cpp
    src/backend/gerenciador_banco.cpp
    src/backend/whisper_context_pool.cpp
    src/backend/engine_registry.cpp

    # Middleware
    src/middleware/processador_vad.cpp
    src/middleware/vad_silero_whisper.cpp
    src/middleware/gerenciador_embeddings.cpp
    src/middleware/hot_swap_model.cpp
    src/middleware/detector_gpu.cpp
    src/middleware/perfil_engine.cpp
    src/middleware/recomendador_modelo.cpp
    src/middleware/seletor_engine.cpp
    src/middleware/injetor_texto.cpp
    src/middleware/sanitizador_medico.cpp
    src/middleware/anonimizador_lgpd.cpp
    src/middleware/gerenciador_prompts.cpp
    src/middleware/supressor_ruido.cpp
    src/middleware/vad_silero.cpp
    src/middleware/gerenciador_dicionario.cpp
    src/middleware/alias_map_lru_cache.cpp
    src/middleware/processador_comandos.cpp

    # Frontend
    src/frontend/janela_principal.cpp
    src/frontend/setup_wizard.cpp
    src/frontend/painel_configuracoes.cpp
    src/frontend/doctor_lock.cpp
    src/frontend/dialogo_sessao.cpp
    src/frontend/preview_audio.cpp
    src/frontend/lista_falantes.cpp
    src/frontend/gate_revisao_falantes.cpp
    src/frontend/reconciliador_falantes.cpp
    src/frontend/dialogo_revisao_falantes.cpp
    src/frontend/politica_modelo_gpu.cpp
    src/frontend/dialogo_modelo_gpu.cpp
    src/frontend/mini_painel.cpp
    src/frontend/controle_max_falantes.cpp
    src/frontend/janela_ajuda.cpp

    # Utils
    src/utils/criptografia.cpp
    src/utils/formatador_markdown.cpp
    src/utils/formatador_txt.cpp
    src/utils/formatador_srt.cpp
    src/utils/formatador_json.cpp
    src/utils/formatador_pdf.cpp
    src/utils/theme_manager.cpp
    src/utils/logger.cpp
)

set(HEADERS
    include/app/app_bootstrap.hpp
    include/app/controlador_export.hpp
    include/foundation/foundation.hpp
    include/foundation/IMotorTranscricao.hpp
    include/foundation/IMotorDiarizacao.hpp
    include/foundation/IDiarizadorLote.hpp
    include/foundation/IAudioCaptura.hpp
    include/foundation/IDispositivosAudio.hpp
    include/foundation/ICriptografia.hpp
    include/foundation/IRepositorioSessao.hpp
    include/foundation/IWhisperPool.hpp
    include/foundation/IAliasMapCache.hpp
    include/foundation/IRepositorioAliasMap.hpp
    include/foundation/IGerenciadorDicionario.hpp
    include/foundation/IDownloadModelos.hpp
    include/foundation/IFoundation.hpp
    include/foundation/IProcessadorComandos.hpp
    include/foundation/IArmazenamentoSeguro.hpp
    include/foundation/erros_db.hpp
    include/foundation/erros_modelo.hpp
    include/backend/resolvedor_chave_mestra.hpp
    include/backend/armazenamento_seguro_keychain.hpp
    include/middleware/alias_map_lru_cache.hpp

    include/backend/capturador_audio.hpp
    include/backend/motor_whisper.hpp
    include/backend/motor_faster_whisper.hpp
    include/backend/motor_diarizacao_pyannote.hpp
    include/backend/motor_diarizacao_sherpa.hpp
    include/backend/diarizacao_async.hpp
    include/backend/segmentador_pyannote.hpp
    include/backend/gerenciador_modelos.hpp
    include/backend/gerenciador_download.hpp
    include/backend/model_checksum.hpp
    include/backend/audio_raii.hpp
    include/backend/leitor_escritor_arquivos.hpp
    include/backend/gerenciador_banco.hpp
    include/backend/whisper_context_pool.hpp

    include/middleware/processador_vad.hpp
    include/middleware/vad_silero_whisper.hpp
    include/middleware/gerenciador_embeddings.hpp
    include/middleware/secure_buffer.hpp
    include/middleware/hot_swap_model.hpp
    include/middleware/detector_gpu.hpp
    include/middleware/perfil_engine.hpp
    include/middleware/recomendador_modelo.hpp
    include/middleware/seletor_engine.hpp
    include/middleware/injetor_texto.hpp
    include/middleware/sanitizador_medico.hpp
    include/middleware/anonimizador_lgpd.hpp
    include/middleware/gerenciador_prompts.hpp
    include/middleware/supressor_ruido.hpp
    include/middleware/vad_silero.hpp
    include/middleware/gerenciador_dicionario.hpp
    include/middleware/processador_comandos.hpp

    include/frontend/janela_principal.hpp
    include/frontend/setup_wizard.hpp
    include/frontend/painel_configuracoes.hpp
    include/frontend/doctor_lock.hpp
    include/frontend/dialogo_sessao.hpp
    include/frontend/preview_audio.hpp
    include/frontend/lista_falantes.hpp
    include/frontend/gate_revisao_falantes.hpp
    include/frontend/reconciliador_falantes.hpp
    include/frontend/linha_provisoria.hpp
    include/frontend/politica_modelo_gpu.hpp
    include/frontend/dialogo_modelo_gpu.hpp
    include/frontend/dialogo_revisao_falantes.hpp
    include/frontend/janela_ajuda.hpp
    src/frontend/mini_painel.hpp
    src/frontend/controle_max_falantes.hpp

    include/utils/criptografia.hpp
    include/utils/iformatador.hpp
    include/utils/formatador_markdown.hpp
    include/utils/formatador_txt.hpp
    include/utils/formatador_srt.hpp
    include/utils/formatador_json.hpp
    include/utils/formatador_pdf.hpp
    include/utils/theme_manager.hpp
    include/utils/logger.hpp
)

set(RESOURCES
    resources/resources.qrc
)

# ── Target QtKeychain (nome varia: sistema vs FetchContent, alias vs concreto) ─
# Preferimos o alias namespaced; caímos no target concreto se o alias não existir.
if(TARGET Qt6Keychain::Qt6Keychain)
    set(QTKEYCHAIN_TARGET Qt6Keychain::Qt6Keychain)
elseif(TARGET qt6keychain)
    set(QTKEYCHAIN_TARGET qt6keychain)
elseif(TARGET QtKeychain::QtKeychain)
    set(QTKEYCHAIN_TARGET QtKeychain::QtKeychain)
elseif(TARGET qtkeychain)
    set(QTKEYCHAIN_TARGET qtkeychain)
else()
    message(FATAL_ERROR "QtKeychain resolvido mas nenhum target conhecido foi exposto (Qt6Keychain::Qt6Keychain / qt6keychain).")
endif()
message(STATUS "QtKeychain target de linkagem: ${QTKEYCHAIN_TARGET}")

# ── Core library ──────────────────────────────────────────────────────────────
add_library(transcritor_core STATIC ${SOURCES} ${HEADERS} ${RESOURCES})
target_link_libraries(transcritor_core PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Multimedia
    Qt6::Sql
    Qt6::Network
    Qt6::DBus
    Qt6::Concurrent
    Qt6::WaylandClient
    whisper
    PkgConfig::AVCODEC
    PkgConfig::AVFORMAT
    PkgConfig::AVUTIL
    PkgConfig::SWRESAMPLE
    PkgConfig::RNNOISE
    PkgConfig::ONNXRUNTIME
    OpenSSL::Crypto
    ${QTKEYCHAIN_TARGET}
)

if(BLAS_LIBRARY)
    target_link_libraries(transcritor_core PUBLIC ${BLAS_LIBRARY})
endif()

if(WITH_FASTER_WHISPER AND WITH_FASTER_WHISPER_CUDA)
    # Caminho A: linka contra a .so do wheel (IMPORTED) + libgomp do wheel via -rpath-link.
    target_link_libraries(transcritor_core PUBLIC ctranslate2_wheel)
    target_link_options(transcritor_core PUBLIC ${CT2_LINK_FLAGS})
elseif(WITH_FASTER_WHISPER)
    # Caminho B: from-source (target ctranslate2).
    target_link_libraries(transcritor_core PUBLIC ctranslate2)
    target_include_directories(transcritor_core PRIVATE ${ctranslate2_SOURCE_DIR}/include)
endif()

# sherpa-onnx: propaga includes + HAS_SHERPA_ONNX + libs (cxx/c-api/onnxruntime)
# ao core e a quem dele depende (executável + testes). Como o ALIAS é INTERFACE
# com PUBLIC aqui, o adapter R1.3 (em src/backend/) já enxergará a CXX API. O
# rpath dos .so de runtime (incl. providers CUDA carregados por dlopen) é embutido
# nos CONSUMIDORES finais (executável + smoke + testes) — ver sherpa_onnx_apply_rpath.
if(WITH_SHERPA_ONNX)
    target_link_libraries(transcritor_core PUBLIC sherpa_onnx::cxx)
    sherpa_onnx_apply_rpath(transcritor_core)
endif()

if(Vulkan_FOUND)
    target_link_libraries(transcritor_core PUBLIC Vulkan::Vulkan)
endif()

# ── Executable ────────────────────────────────────────────────────────────────
add_executable(${PROJECT_NAME} src/main.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE transcritor_core)
# Embute o rpath dos .so do sherpa-onnx + CUDA no executável (runtime local).
if(WITH_SHERPA_ONNX)
    sherpa_onnx_apply_rpath(${PROJECT_NAME})
endif()

# ── Smoke do sherpa-onnx (R1.1): compila + LINKA + cria config provider=cuda ──
# Prova reprodutível de que a integração da lib está completa (headers + link +
# runtime). NÃO faz inferência pesada: só monta um OfflineRecognizerConfig
# (provider="cuda"), tenta criar o recognizer (sem modelo → handle nulo é OK e
# ESPERADO) e imprime OK. Vira um teste ctest (tests_sherpa_smoke) quando há
# sherpa, exercitando a cadeia de .so (incl. dlopen dos providers CUDA).
if(WITH_SHERPA_ONNX)
    add_executable(sherpa_smoke tools/sherpa_smoke.cpp)
    target_link_libraries(sherpa_smoke PRIVATE sherpa_onnx::cxx)
    sherpa_onnx_apply_rpath(sherpa_smoke)
    # Registra como ctest: prova link+load+config a cada `ctest`. As .so do dir
    # consolidado já têm RUNPATH=$ORIGIN (autossuficientes) e o binário tem o dir
    # no BUILD_RPATH — não precisa de LD_LIBRARY_PATH. Mantemos um prepend por
    # robustez (cinto e suspensório), sem depender dele.
    add_test(NAME tests_sherpa_smoke COMMAND sherpa_smoke)
    set_tests_properties(tests_sherpa_smoke PROPERTIES
        ENVIRONMENT "LD_LIBRARY_PATH=${SHERPA_ONNX_RUNTIME_LIB_DIR}:$ENV{LD_LIBRARY_PATH}")
    message(STATUS "sherpa-onnx: smoke target 'sherpa_smoke' + ctest 'tests_sherpa_smoke' habilitados.")
endif()

# ── Install ───────────────────────────────────────────────────────────────────
include(GNUInstallDirs)
install(TARGETS ${PROJECT_NAME} RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY resources/ DESTINATION ${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME}/resources)
# engines.json: catálogo de engines STT (run-time, não embarcado via resource em modo dev)
install(DIRECTORY config/ DESTINATION ${CMAKE_INSTALL_DATADIR}/${PROJECT_NAME}/config)
# Copia config/ ao lado do binário em build/ para facilitar execução sem install
file(COPY ${CMAKE_SOURCE_DIR}/config/ DESTINATION ${CMAKE_BINARY_DIR}/config)

# ── Compliance de licença no pacote (ID-298, deveres LGPL Qt6/FFmpeg) ─────────
# Instala os avisos/licenças em share/doc/transcritor-medico/ — quem recebe SÓ o
# RPM/TGZ passa a ver: licença do produto (AGPL-3.0), atribuições de terceiros,
# guia de compliance e os deveres LGPL (substituibilidade + aviso + ponteiro de
# fonte das libs LGPL). DESTINATION fixado no nome do PACOTE (transcritor-medico),
# não em PROJECT_NAME (transcritor): CMAKE_INSTALL_DOCDIR usa PROJECT_NAME por
# default e divergiria do path %doc esperado pelo RPM.
install(FILES
    "${CMAKE_SOURCE_DIR}/LICENSE.md"                  # AGPL-3.0 integral (produto)
    "${CMAKE_SOURCE_DIR}/NOTICE"                      # atribuições consolidadas
    "${CMAKE_SOURCE_DIR}/THIRD_PARTY_LICENSES.md"     # licenças + deveres LGPL + fonte
    "${CMAKE_SOURCE_DIR}/docs/COMPLIANCE_LICENCAS.md" # guia de compliance
    "${CMAKE_SOURCE_DIR}/packaging/LGPL_SOURCE_OFFER.md" # oferta de fonte das libs LGPL
    DESTINATION "${CMAKE_INSTALL_DATADIR}/doc/transcritor-medico"
)

# ── F4/ID-288: ferramenta de bancada para avaliação de modelos (EER) ──────────
# Fora do produto e fora do CI (OFF por default). Liga só sob demanda para a
# decisão de F4 (CAM++ vs WeSpeaker). Extrai embeddings pelo caminho REAL de
# produção (featurizer F3 + ONNX via GerenciadorEmbeddings) — não é re-impl.
option(BUILD_F4_EVAL_TOOL "Compila tools/f4_eval_embeddings (bancada de EER, F4/ID-288)" OFF)
if(BUILD_F4_EVAL_TOOL)
    add_executable(f4_eval_embeddings tools/f4_eval_embeddings.cpp)
    target_link_libraries(f4_eval_embeddings PRIVATE transcritor_core)
    message(STATUS "F4: f4_eval_embeddings habilitado (bancada de EER, nao vai pra CI).")
endif()

# ── Harness de screenshots da UI (revisão de design, fora do produto) ─────────
# Renderiza as telas com dados fictícios e salva PNGs em docs/ui_review/ via
# QT_QPA_PLATFORM=offscreen. NÃO entra no produto nem no CI (OFF por default).
# Ligar: cmake -B build -DBUILD_UI_SCREENSHOTS=ON && cmake --build build --target ui_screenshots
#        QT_QPA_PLATFORM=offscreen ./build/ui_screenshots "${PWD}/docs/ui_review"
option(BUILD_UI_SCREENSHOTS "Compila tools/ui_screenshots (captura de telas p/ revisão)" OFF)
if(BUILD_UI_SCREENSHOTS)
    add_executable(ui_screenshots tools/ui_screenshots.cpp)
    target_link_libraries(ui_screenshots PRIVATE transcritor_core)
    message(STATUS "UI: ui_screenshots habilitado (captura de telas, nao vai pra CI).")
endif()

# ── Tests ─────────────────────────────────────────────────────────────────────
enable_testing()
add_subdirectory(tests)

# ── CPack (ID-250) — distribuição reprodutível para Fedora ────────────────────
set(CPACK_GENERATOR "RPM;TGZ")
set(CPACK_PACKAGE_NAME "transcritor-medico")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VENDOR "Dr. Petrus Silva Costa")
set(CPACK_PACKAGE_CONTACT "petrus@transcritor")

# Compliance de licença (ADR-0006 / F1): o produto é AGPL-3.0 (commit df5a011,
# migrado de PolyForm Noncommercial). É NÃO-GPL-clássica nas DEPS de mídia:
# o runtime DEVE resolver o FFmpeg pela build LGPL `libavcodec-free`
# (Fedora `ffmpeg-free`, compilada SEM --enable-gpl, SEM x264/x265/xvidcore),
# tanto no nosso link direto a libav quanto no plugin libffmpegmediaplugin.so do
# Qt Multimedia. Exigimos `libavcodec-free` explicitamente em vez de deixar o Qt
# puxar a build GPL-enabled (RPM Fusion) por dependência transitiva.
# A linkagem ao FFmpeg-LGPL e ao Qt-LGPL DEVE ser dinâmica (dever LGPL:
# substituibilidade das libs + aviso + fonte) — já é o caso (libav via .so do
# sistema; Qt dinâmico). O empacotamento de release DEVE rodar
# scripts/check_no_gpl_libs.sh em ambiente limpo (sem RPM Fusion) como guarda.
set(CPACK_RPM_PACKAGE_REQUIRES "qt6-qtbase >= 6.4, qt6-qtmultimedia >= 6.4, libonnxruntime, libavcodec-free, libavformat-free, libavutil-free, libswresample-free")

# ── Metadados de licença/distribuição (ID-298, dever LGPL 2: aviso no pacote) ──
# CPACK_RESOURCE_FILE_LICENSE: TGZ copia o arquivo; RPM o usa como licença-base.
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_SOURCE_DIR}/LICENSE.md")
# Tag License do RPM: convenção Fedora exige DECLARAR todas as licenças efetivas
# do conteúdo distribuído (não só a do produto). AGPLv3 (produto), LGPLv3 (Qt6),
# LGPLv2+ (FFmpeg-free), ASL 2.0 (ONNX Runtime/CAM++/Vosk), BSD (pocketfft/RNNoise/
# OpenBLAS/QtKeychain), MIT (pyannote-seg). String fixada pelo devops-sre; o CLO
# pode refinar a enumeração depois se necessário.
set(CPACK_RPM_PACKAGE_LICENSE "AGPLv3 and LGPLv3 and LGPLv2+ and ASL 2.0 and BSD and MIT")
set(CPACK_RPM_PACKAGE_URL "https://codeberg.org/petrinhu/transcritor")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Transcritor médico offline (STT + diarização, AGPL-3.0)")

include(CPack)
