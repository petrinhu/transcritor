# ╔══════════════════════════════════════════════════════════════════════════╗
# ║ SherpaOnnx.cmake — integração reprodutível do engine STT/diarização        ║
# ║ sherpa-onnx (k2-fsa, Apache-2.0) sobre onnxruntime, COM CUDA (R1.1).        ║
# ╠══════════════════════════════════════════════════════════════════════════╣
# ║ Provê (quando WITH_SHERPA_ONNX=ON):                                         ║
# ║   • alvo INTERFACE `sherpa_onnx::cxx`  → includes + libs de link            ║
# ║       (libsherpa-onnx-cxx-api, -c-api, libonnxruntime) + HAS_SHERPA_ONNX     ║
# ║   • SHERPA_ONNX_RUNTIME_LIB_DIR  → dir CONSOLIDADO com TODAS as .so de       ║
# ║       runtime (sherpa + onnxruntime + providers CUDA + 6 libs CUDA-12),     ║
# ║       já com RUNPATH=$ORIGIN (autossuficiente: dispensa LD_LIBRARY_PATH)    ║
# ║   • função sherpa_onnx_apply_rpath(<target>) → embute o rpath no consumidor ║
# ║                                                                             ║
# ║ Reprodutibilidade (a auditoria condenou /tmp + CUDA do ollama):             ║
# ║   Tudo por URL + URL_HASH SHA256 (FetchContent). NENHUM path efêmero (/tmp)  ║
# ║   e NENHUMA dependência do ollama. O cache de download fica em               ║
# ║   FETCHCONTENT_BASE_DIR (default ~/.cache/transcritor-deps), reusável entre  ║
# ║   `rm -rf build`, mas a FONTE DE VERDADE é a URL+hash — máquina limpa         ║
# ║   reconstrói idêntico. O cache permanece IMUTÁVEL: as libs são COPIADAS p/   ║
# ║   build/ antes de qualquer patchelf. Detalhe operacional: docs/RUNTIME_GPU.md║
# ║                                                                             ║
# ║ Por que consolidar + $ORIGIN (achado de R1.1): o provider CUDA              ║
# ║ (libonnxruntime_providers_cuda.so) é carregado por dlopen PELO onnxruntime;  ║
# ║ RUNPATH NÃO é transitivo p/ libs abertas via dlopen por outra lib → sem      ║
# ║ $ORIGIN no próprio provider, as 6 libs CUDA não são achadas (a menos de       ║
# ║ LD_LIBRARY_PATH). Juntar tudo num dir + RUNPATH=$ORIGIN resolve sem env.     ║
# ╚══════════════════════════════════════════════════════════════════════════╝

include_guard(GLOBAL)
include(FetchContent)

# ── Versões PINADAS (reprodutibilidade) ───────────────────────────────────────
# Tarball C++ pré-compilado COM CUDA-12 / cuDNN-9 (release oficial k2-fsa).
# Zero-Python: traz includes (sherpa-onnx/c-api/cxx-api.h) + libs + providers.
set(SHERPA_ONNX_VERSION   "1.13.3")
set(SHERPA_ONNX_TARBALL_URL
    "https://github.com/k2-fsa/sherpa-onnx/releases/download/v${SHERPA_ONNX_VERSION}/sherpa-onnx-v${SHERPA_ONNX_VERSION}-cuda-12.x-cudnn-9.x-linux-x64-gpu.tar.bz2")
# SHA256 verificado por download+sha256sum em 2026-06-16 (R1.1). 201.672.282 bytes.
set(SHERPA_ONNX_TARBALL_SHA256
    "ebf265973f241e1c203ae3262d2e642b4cf11d97763968f2bcb33416405521e8")

# Libs CUDA-12 + cuDNN-9 que a libonnxruntime_providers_cuda.so carrega via
# dlopen LAZY (nem todas aparecem em NEEDED; o conjunto COMPLETO das wheels é o
# seguro — cuDNN tem subcomponentes _graph/_ops/_engines abertos por dlopen).
# Wheels NVIDIA oficiais do PyPI (manylinux x86_64), versões EXATAS que o spike
# validou (ver docs/specs/2026-06-16-spike-sherpa-resultado.md §1.1).
# Cada entrada: "<nome-amigável>|<URL>|<SHA256>".
set(_SHERPA_CUDA_WHEELS
    "cublas|https://files.pythonhosted.org/packages/cb/c0/0a517bfe63ccd3b92eb254d264e28fca3c7cab75d07daea315250fb1bf73/nvidia_cublas_cu12-12.9.2.10-py3-none-manylinux_2_27_x86_64.whl|e4f53a8ca8c5d6e8c492d0d0a3d565ecb59a751b19cfdaa4f6da0ab2104c1702"
    "cudart|https://files.pythonhosted.org/packages/bc/46/a92db19b8309581092a3add7e6fceb4c301a3fd233969856a8cbf042cd3c/nvidia_cuda_runtime_cu12-12.9.79-py3-none-manylinux2014_x86_64.manylinux_2_17_x86_64.whl|25bba2dfb01d48a9b59ca474a1ac43c6ebf7011f1b0b8cc44f54eb6ac48a96c3"
    "curand|https://files.pythonhosted.org/packages/31/44/193a0e171750ca9f8320626e8a1f2381e4077a65e69e2fb9708bd479e34a/nvidia_curand_cu12-10.3.10.19-py3-none-manylinux_2_27_x86_64.whl|49b274db4780d421bd2ccd362e1415c13887c53c214f0d4b761752b8f9f6aa1e"
    "cufft|https://files.pythonhosted.org/packages/95/f4/61e6996dd20481ee834f57a8e9dca28b1869366a135e0d42e2aa8493bdd4/nvidia_cufft_cu12-11.4.1.4-py3-none-manylinux2014_x86_64.manylinux_2_17_x86_64.whl|c67884f2a7d276b4b80eb56a79322a95df592ae5e765cf1243693365ccab4e28"
    "cudnn|https://files.pythonhosted.org/packages/e1/ef/276c358c6ab44efbe68e69977657cb80927e7ab6d45968d042e1083f45e5/nvidia_cudnn_cu12-9.23.2.1-py3-none-manylinux_2_27_x86_64.whl|a5e706320218dc7d661b0e13402f204eeccd07b18d061b4d60668f80e464dd1e"
    "nvjitlink|https://files.pythonhosted.org/packages/46/0c/c75bbfb967457a0b7670b8ad267bfc4fffdf341c074e0a80db06c24ccfd4/nvidia_nvjitlink_cu12-12.9.86-py3-none-manylinux2010_x86_64.manylinux_2_12_x86_64.whl|e3f1171dbdc83c5932a45f0f4c99180a70de9bd2718c1ab77d14104f6d7147f9"
)

# Plataforma: o tarball/wheels são linux-x64. Em outra arquitetura → erro claro.
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    message(FATAL_ERROR
        "WITH_SHERPA_ONNX=ON: o tarball/wheels pinados são linux-x64 "
        "(CMAKE_SYSTEM_PROCESSOR='${CMAKE_SYSTEM_PROCESSOR}'). "
        "Para outra arquitetura, troque as URLs/SHA256 em cmake/SherpaOnnx.cmake "
        "ou compile sherpa-onnx from-source.")
endif()

# Ferramentas externas exigidas.
find_program(UNZIP_EXECUTABLE   NAMES unzip)
find_program(PATCHELF_EXECUTABLE NAMES patchelf)
if(NOT UNZIP_EXECUTABLE)
    message(FATAL_ERROR "WITH_SHERPA_ONNX=ON exige 'unzip' p/ extrair as wheels CUDA. Instale: dnf install unzip")
endif()
if(NOT PATCHELF_EXECUTABLE)
    message(FATAL_ERROR "WITH_SHERPA_ONNX=ON exige 'patchelf' p/ tornar os .so autossuficientes (RUNPATH=\$ORIGIN). Instale: dnf install patchelf")
endif()

# ── 1. Tarball sherpa-onnx CXX (libs + includes + providers) ──────────────────
FetchContent_Declare(
    sherpa_onnx_cxx
    URL       "${SHERPA_ONNX_TARBALL_URL}"
    URL_HASH  "SHA256=${SHERPA_ONNX_TARBALL_SHA256}"
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(sherpa_onnx_cxx)
set(SHERPA_ONNX_ROOT        "${sherpa_onnx_cxx_SOURCE_DIR}")
set(SHERPA_ONNX_INCLUDE_DIR "${SHERPA_ONNX_ROOT}/include")
set(_sherpa_src_lib_dir     "${SHERPA_ONNX_ROOT}/lib")

if(NOT EXISTS "${SHERPA_ONNX_INCLUDE_DIR}/sherpa-onnx/c-api/cxx-api.h")
    message(FATAL_ERROR
        "sherpa-onnx: header cxx-api.h não encontrado em ${SHERPA_ONNX_INCLUDE_DIR} "
        "após extrair o tarball. O layout do release mudou? Revise SherpaOnnx.cmake.")
endif()

# ── 2. Dir de runtime CONSOLIDADO (no build/, NÃO no cache imutável) ──────────
# Recebe TODAS as .so de runtime: sherpa + onnxruntime + providers + libs CUDA.
set(SHERPA_ONNX_RUNTIME_LIB_DIR "${CMAKE_BINARY_DIR}/sherpa-runtime/lib"
    CACHE INTERNAL "Dir consolidado de .so do sherpa-onnx + CUDA (RUNPATH=\$ORIGIN)")
file(MAKE_DIRECTORY "${SHERPA_ONNX_RUNTIME_LIB_DIR}")

# 2a. Copia as .so do sherpa/onnxruntime/providers para o dir consolidado.
#     file(COPY) preserva mtime; só atualiza se mudou (idempotente em reconfig).
file(GLOB _sherpa_sos "${_sherpa_src_lib_dir}/*.so")
file(COPY ${_sherpa_sos} DESTINATION "${SHERPA_ONNX_RUNTIME_LIB_DIR}")

# 2b. Extrai as .so das wheels CUDA (cada wheel é um zip) para o MESMO dir.
foreach(_entry IN LISTS _SHERPA_CUDA_WHEELS)
    string(REPLACE "|" ";" _parts "${_entry}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _url)
    list(GET _parts 2 _sha)

    FetchContent_Declare(
        nvidia_${_name}
        URL       "${_url}"
        URL_HASH  "SHA256=${_sha}"
        DOWNLOAD_NO_EXTRACT TRUE          # é .whl (zip), extraímos seletivamente
    )
    FetchContent_MakeAvailable(nvidia_${_name})
    file(GLOB _whl "${nvidia_${_name}_SOURCE_DIR}/*.whl")
    list(LENGTH _whl _n)
    if(_n EQUAL 0)
        message(FATAL_ERROR "sherpa-onnx CUDA: wheel '${_name}' não baixou para ${nvidia_${_name}_SOURCE_DIR}.")
    endif()
    list(GET _whl 0 _whl_path)

    # -j: descarta hierarquia (nvidia/<comp>/lib/) e junta no dir plano; -o: sobrescreve.
    execute_process(
        COMMAND "${UNZIP_EXECUTABLE}" -o -q -j "${_whl_path}"
                "nvidia/*/lib/*.so*" -d "${SHERPA_ONNX_RUNTIME_LIB_DIR}"
        RESULT_VARIABLE _unzip_rc
        OUTPUT_QUIET)
    if(NOT _unzip_rc EQUAL 0)
        message(FATAL_ERROR
            "sherpa-onnx CUDA: falha ao extrair .so da wheel '${_name}' (${_whl_path}); unzip rc=${_unzip_rc}.")
    endif()
endforeach()

# 2c. Sanity: as 6 .so de NEEDED direto da provider_cuda + a própria provider.
foreach(_must libcublas.so.12 libcublasLt.so.12 libcurand.so.10
              libcufft.so.11 libcudart.so.12 libcudnn.so.9
              libonnxruntime.so libonnxruntime_providers_cuda.so
              libsherpa-onnx-cxx-api.so libsherpa-onnx-c-api.so)
    if(NOT EXISTS "${SHERPA_ONNX_RUNTIME_LIB_DIR}/${_must}")
        message(FATAL_ERROR
            "sherpa-onnx: lib obrigatória '${_must}' ausente em ${SHERPA_ONNX_RUNTIME_LIB_DIR} após consolidar.")
    endif()
endforeach()

# 2d. RUNPATH=$ORIGIN nas .so que fazem dlopen aninhado (onnxruntime + providers
#     + a cadeia sherpa). Assim cada lib acha suas irmãs no mesmo dir SEM
#     LD_LIBRARY_PATH.
#
#     RODA SEMPRE (a cada configure), SEM gate de stamp. Motivo: o file(COPY) de
#     2a compara mtime e RE-COPIA as .so do cache pristino numa reconfiguração —
#     porque o patchelf anterior ALTEROU o mtime do destino, então o copy vê
#     diferença e clobbera a versão patchelf'd pela versão SEM $ORIGIN do cache.
#     Um stamp ("patchelfar só 1×") fazia o re-patchelf ser PULADO após esse
#     clobber → libonnxruntime_providers_cuda.so ficava sem $ORIGIN → não achava
#     libcublasLt.so.12 irmã → o STT caía SILENCIOSAMENTE para CPU (ID-348).
#     Como copy (2a/2b) e patchelf (2d) ocorrem no MESMO passo de configure, o
#     patchelf incondicional SEMPRE segue o copy e restaura $ORIGIN. O custo é
#     desprezível: ~6 libs e --set-rpath do MESMO valor é idempotente (no-op).
foreach(_so libonnxruntime.so
            libonnxruntime_providers_cuda.so
            libonnxruntime_providers_shared.so
            libonnxruntime_providers_tensorrt.so
            libsherpa-onnx-c-api.so
            libsherpa-onnx-cxx-api.so)
    if(EXISTS "${SHERPA_ONNX_RUNTIME_LIB_DIR}/${_so}")
        execute_process(
            COMMAND "${PATCHELF_EXECUTABLE}" --set-rpath "$ORIGIN"
                    "${SHERPA_ONNX_RUNTIME_LIB_DIR}/${_so}"
            RESULT_VARIABLE _pe_rc OUTPUT_QUIET ERROR_VARIABLE _pe_err)
        if(NOT _pe_rc EQUAL 0)
            message(FATAL_ERROR "sherpa-onnx: patchelf falhou em '${_so}': ${_pe_err}")
        endif()
    endif()
endforeach()

# ── 3. Alvo INTERFACE consumível pelo resto do build ──────────────────────────
# Linka contra as .so do DIR CONSOLIDADO (já com $ORIGIN), não contra o cache.
add_library(sherpa_onnx_cxx_iface INTERFACE)
add_library(sherpa_onnx::cxx ALIAS sherpa_onnx_cxx_iface)
target_include_directories(sherpa_onnx_cxx_iface INTERFACE "${SHERPA_ONNX_INCLUDE_DIR}")
target_link_libraries(sherpa_onnx_cxx_iface INTERFACE
    "${SHERPA_ONNX_RUNTIME_LIB_DIR}/libsherpa-onnx-cxx-api.so"
    "${SHERPA_ONNX_RUNTIME_LIB_DIR}/libsherpa-onnx-c-api.so"
    "${SHERPA_ONNX_RUNTIME_LIB_DIR}/libonnxruntime.so")
target_compile_definitions(sherpa_onnx_cxx_iface INTERFACE HAS_SHERPA_ONNX)

# Função: embute o dir consolidado no BUILD_RPATH de um target. Como as .so já
# têm $ORIGIN, basta os binários acharem libsherpa/libonnxruntime aqui; o resto
# (providers + CUDA) é resolvido por $ORIGIN a partir delas. Sem LD_LIBRARY_PATH.
function(sherpa_onnx_apply_rpath _target)
    set_property(TARGET ${_target} APPEND PROPERTY
        BUILD_RPATH "${SHERPA_ONNX_RUNTIME_LIB_DIR}")
endfunction()

message(STATUS "sherpa-onnx ${SHERPA_ONNX_VERSION} (CUDA-12/cuDNN-9): includes em ${SHERPA_ONNX_INCLUDE_DIR}")
message(STATUS "sherpa-onnx: runtime consolidado (RUNPATH=\$ORIGIN) em ${SHERPA_ONNX_RUNTIME_LIB_DIR}")
message(STATUS "sherpa-onnx: HAS_SHERPA_ONNX definido; alvo sherpa_onnx::cxx disponível.")
