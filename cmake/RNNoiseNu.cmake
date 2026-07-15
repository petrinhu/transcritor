# ╔══════════════════════════════════════════════════════════════════════════╗
# ║ RNNoiseNu.cmake — vendoring reprodutível da rnnoise-nu (fork com sample     ║
# ║ rate configurável) para o estágio de supressão de ruído (ID-372).          ║
# ╠══════════════════════════════════════════════════════════════════════════╣
# ║ Por que vendorizar em vez de depender do pacote de sistema `rnnoise`       ║
# ║ (removido de CMakeLists.txt): a rnnoise vanilla é fixa em 48kHz/480        ║
# ║ amostras; alimentá-la com zero-pad 160→480 a partir de 16kHz destrói a     ║
# ║ voz (~400x de atenuação, causa-raiz do ID-311). A rnnoise-nu               ║
# ║ (github.com/GregorR/rnnoise-nu) expõe RNNOISE_PARAM_SAMPLE_RATE,           ║
# ║ permitindo processar frames de 480 amostras CHEIAS a 16kHz sem padding —   ║
# ║ é exatamente o backend que o Speech Note/dsnote usa (paridade, ver         ║
# ║ exemplo/dsnote-latest/src/denoiser.cpp).                                   ║
# ║                                                                             ║
# ║ Licença: BSD-3-Clause (Mozilla/Xiph/Jean-Marc Valin/Jean-Marc Borgerding), ║
# ║ compatível one-way com a AGPL-3.0 do projeto. Ratificado pelo líder        ║
# ║ (2026-07-15).                                                              ║
# ║                                                                             ║
# ║ Sem autotools: o repositório upstream usa autoconf/automake                ║
# ║ (configure.ac + Makefile.am), o que exigiria autoconf/automake/libtool     ║
# ║ como dependência de build dos pacotes rpm/deb/aur — indesejável para um    ║
# ║ vendoring de ~13 arquivos .c. `configure.ac` mostra que a lib (não os       ║
# ║ exemplos) não tem dependência externa além de libm, e cada .c faz          ║
# ║ `#ifdef HAVE_CONFIG_H` em torno do único include de config.h — como        ║
# ║ HAVE_CONFIG_H nunca é definido aqui, esse bloco é pulado e a lib compila    ║
# ║ direto com um alvo CMake `add_library(rnnoise_nu STATIC ...)` próprio,      ║
# ║ listando os fontes manualmente (Makefile.am confirma a lista exata).       ║
# ║ Reprodutibilidade (ID-03): FetchContent por URL + URL_HASH, sem /tmp.      ║
# ╚══════════════════════════════════════════════════════════════════════════╝

include_guard(GLOBAL)
include(FetchContent)

# ── Commit PINADO (o mesmo que o dsnote/Speech Note usa — paridade) ──────────
set(RNNOISE_NU_COMMIT "26269304e120499485438cd93acf5127c6908c68")
set(RNNOISE_NU_URL
    "https://github.com/GregorR/rnnoise-nu/archive/${RNNOISE_NU_COMMIT}.zip")
# MD5 fornecido/ratificado no brief do CTO (ID-372). Preferível SHA256, mas o
# projeto já aceita URL_HASH de outro algoritmo quando é o disponível na fonte
# (ver precedente de FetchContent pinado do QtKeychain/whisper.cpp por GIT_TAG).
set(RNNOISE_NU_MD5 "fafe9bbf0e2b15df4a628434bea99dd3")

FetchContent_Declare(
    rnnoisenu_src
    URL      "${RNNOISE_NU_URL}"
    URL_HASH "MD5=${RNNOISE_NU_MD5}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(rnnoisenu_src)

set(RNNOISE_NU_ROOT        "${rnnoisenu_src_SOURCE_DIR}")
set(RNNOISE_NU_INCLUDE_DIR "${RNNOISE_NU_ROOT}/include")
set(RNNOISE_NU_SRC_DIR     "${RNNOISE_NU_ROOT}/src")

if(NOT EXISTS "${RNNOISE_NU_INCLUDE_DIR}/rnnoise-nu.h")
    message(FATAL_ERROR
        "rnnoise-nu: header público 'rnnoise-nu.h' não encontrado em "
        "${RNNOISE_NU_INCLUDE_DIR} após extrair o zip. O layout do repositório "
        "mudou no commit pinado? Revise cmake/RNNoiseNu.cmake.")
endif()

# ── Fontes exatos, conforme Makefile.am (librnnoise_nu_la_SOURCES) ───────────
# Núcleo do denoiser + rede neural + FFT/LPC/pitch:
set(_rnnoise_nu_core
    "${RNNOISE_NU_SRC_DIR}/denoise.c"
    "${RNNOISE_NU_SRC_DIR}/rnn.c"
    "${RNNOISE_NU_SRC_DIR}/rnn_data.c"
    "${RNNOISE_NU_SRC_DIR}/pitch.c"
    "${RNNOISE_NU_SRC_DIR}/kiss_fft.c"
    "${RNNOISE_NU_SRC_DIR}/celt_lpc.c"
)
# Modelos treinados embutidos (pesos compilados no binário — sem download em
# runtime, ao contrário dos modelos ONNX do sherpa-onnx):
set(_rnnoise_nu_models
    "${RNNOISE_NU_SRC_DIR}/models/cb.c"
    "${RNNOISE_NU_SRC_DIR}/models/mp.c"
    "${RNNOISE_NU_SRC_DIR}/models/bd.c"
    "${RNNOISE_NU_SRC_DIR}/models/lq.c"
    "${RNNOISE_NU_SRC_DIR}/models/sh.c"
)
# Utilitários (rnnoise_get_model / leitura de modelo alternativo):
set(_rnnoise_nu_util
    "${RNNOISE_NU_SRC_DIR}/rnn_reader.c"
    "${RNNOISE_NU_SRC_DIR}/models.c"
)

foreach(_f IN LISTS _rnnoise_nu_core _rnnoise_nu_models _rnnoise_nu_util)
    if(NOT EXISTS "${_f}")
        message(FATAL_ERROR "rnnoise-nu: fonte esperado ausente: '${_f}'. O commit pinado mudou de layout?")
    endif()
endforeach()

add_library(rnnoise_nu STATIC
    ${_rnnoise_nu_core}
    ${_rnnoise_nu_models}
    ${_rnnoise_nu_util}
)
add_library(RNNoiseNu::rnnoise_nu ALIAS rnnoise_nu)

# Público: só o header da API (consumido por SupressorRuido). Privado: headers
# internos (arch.h, common.h, kiss_fft.h, ...) que os .c da lib incluem.
target_include_directories(rnnoise_nu
    PUBLIC  "${RNNOISE_NU_INCLUDE_DIR}"
    PRIVATE "${RNNOISE_NU_SRC_DIR}"
)

# libm: denoise.c/pitch.c usam lrintf/sqrtf/log10f etc (LT_LIB_M no configure.ac
# upstream). Em Linux/glibc é uma lib separada; em outras plataformas pode já
# estar embutida na libc — condicional evita erro de "-lm não encontrada".
if(UNIX AND NOT APPLE)
    target_link_libraries(rnnoise_nu PRIVATE m)
endif()

# C99 é suficiente para estes fontes (nada de C11/C17 específico observado);
# alinhado ao padrão do próprio configure.ac upstream.
set_target_properties(rnnoise_nu PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON)

# NÃO habilitamos -DRNNOISE_BUILD (só controlava dllexport no Windows via
# RNNOISE_EXPORT no header upstream) nem HAVE_CONFIG_H — ver comentário de
# topo. Warnings de terceiros não são hardening nosso: silenciar aqui não
# afeta transcritor_core (que mantém -Wall -Wextra -Wpedantic próprios).
target_compile_options(rnnoise_nu PRIVATE -w)

message(STATUS "rnnoise-nu (commit ${RNNOISE_NU_COMMIT}): fontes vendorizados em ${RNNOISE_NU_ROOT}")
message(STATUS "rnnoise-nu: alvo RNNoiseNu::rnnoise_nu disponível (STATIC, sem autotools).")
