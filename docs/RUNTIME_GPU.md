# RUNTIME_GPU.md — GPU (CUDA) em runtime: libs, build, rpath e fallback

**Escopo:** como o engine de STT/diarização **sherpa-onnx** (k2-fsa, Apache-2.0,
sobre onnxruntime) usa a **GPU NVIDIA (CUDA)** em runtime, quais bibliotecas
exige, como o **build as obtém de forma reprodutível**, e como o binário as
encontra (RPATH/`$ORIGIN`) sem depender de `LD_LIBRARY_PATH`.

> **Por que este doc existe:** o `CMakeLists.txt` o cita há tempo (no bloco do
> antigo `WITH_FASTER_WHISPER_CUDA`, ver histórico). A auditoria apontou a
> referência órfã. A partir da onda **reescrita-core-sherpa / R1.1**, este doc é
> a fonte de verdade do runtime GPU.

Histórico relevante:
- Stack validada empiricamente em `docs/specs/2026-06-16-spike-sherpa-resultado.md`.
- Integração reprodutível ao build: `cmake/SherpaOnnx.cmake` (R1.1).
- O empacotamento **distribuível** (bundle final p/ outras máquinas) é a onda
  **R3** — este doc cobre **build + runtime LOCAL** reprodutível.

---

## 1. Bibliotecas exigidas em runtime

O backend GPU é o `CUDAExecutionProvider` do onnxruntime. A lib
`libonnxruntime_providers_cuda.so` (≈315 MB, vem no tarball sherpa) é carregada
por **dlopen LAZY** pelo `libonnxruntime.so` quando algum modelo é criado com
`provider="cuda"`. Ela depende dinamicamente de **6 libs CUDA-12 / cuDNN-9**:

| Lib (`NEEDED`)      | Família | Wheel NVIDIA de origem        |
|---------------------|---------|-------------------------------|
| `libcublas.so.12`   | cuBLAS  | `nvidia-cublas-cu12`          |
| `libcublasLt.so.12` | cuBLAS  | `nvidia-cublas-cu12`          |
| `libcurand.so.10`   | cuRAND  | `nvidia-curand-cu12`          |
| `libcufft.so.11`    | cuFFT   | `nvidia-cufft-cu12`           |
| `libcudart.so.12`   | runtime | `nvidia-cuda-runtime-cu12`    |
| `libcudnn.so.9`     | cuDNN   | `nvidia-cudnn-cu12`           |

**Atenção (subcomponentes por dlopen):** `libcudnn.so.9` é um *stub* que abre os
seus subcomponentes (`libcudnn_graph.so.9`, `libcudnn_ops.so.9`,
`libcudnn_cnn.so.9`, `libcudnn_engines_*.so.9`, …) por dlopen — eles **não**
aparecem em `NEEDED`, mas precisam estar presentes. cuBLAS/cuFFT também podem
puxar `libnvJitLink.so.12`. Por isso o build instala o **conjunto completo** das
wheels, não apenas as 6 da tabela. As 5+1 wheels pinadas são:
`nvidia-cublas-cu12`, `nvidia-cuda-runtime-cu12`, `nvidia-curand-cu12`,
`nvidia-cufft-cu12`, `nvidia-cudnn-cu12`, `nvidia-nvjitlink-cu12`.

### Driver NVIDIA (não é a `libcuda.so` das wheels)
A `libcuda.so.1` (camada de driver/userspace) **vem do driver instalado no SO**,
não das wheels. É a única peça CUDA que precisa existir no host (driver ≥ o
exigido pelo runtime CUDA-12). Na máquina de dev: driver **595.80** (spike §1).

### O ollama NÃO basta
O `/usr/local/lib/ollama/` fornece cublas/cublasLt/cudart, mas **faltam
`libcurand.so.10` e `libcufft.so.11`** da família CUDA-12 (e o cudnn dele é do
bundle CUDA-13). Misturar runtime 12 com cudnn 13 é frágil. **Nunca** aponte o
runtime para o ollama. (Foi o que quebrou o CTranslate2 e a auditoria condenou.)

---

## 2. Como o build obtém as libs (reprodutível, sem `/tmp`, sem ollama)

Tudo em `cmake/SherpaOnnx.cmake`, atrás de `option(WITH_SHERPA_ONNX ... ON)`.

1. **Tarball sherpa-onnx CXX** (libs + includes + providers), via
   `FetchContent_Declare` com `URL` + `URL_HASH SHA256`:
   - `sherpa-onnx-v1.13.3-cuda-12.x-cudnn-9.x-linux-x64-gpu.tar.bz2`
   - SHA256 `ebf265973f241e1c203ae3262d2e642b4cf11d97763968f2bcb33416405521e8`
     (201.672.282 bytes).
2. **6 wheels NVIDIA CUDA-12** do PyPI (manylinux x86_64), cada uma por
   `URL` + `URL_HASH SHA256` (versões EXATAS validadas no spike):

   | Wheel | Versão | SHA256 |
   |---|---|---|
   | nvidia-cublas-cu12       | 12.9.2.10  | `e4f53a8ca8c5d6e8c492d0d0a3d565ecb59a751b19cfdaa4f6da0ab2104c1702` |
   | nvidia-cuda-runtime-cu12 | 12.9.79    | `25bba2dfb01d48a9b59ca474a1ac43c6ebf7011f1b0b8cc44f54eb6ac48a96c3` |
   | nvidia-curand-cu12       | 10.3.10.19 | `49b274db4780d421bd2ccd362e1415c13887c53c214f0d4b761752b8f9f6aa1e` |
   | nvidia-cufft-cu12        | 11.4.1.4   | `c67884f2a7d276b4b80eb56a79322a95df592ae5e765cf1243693365ccab4e28` |
   | nvidia-cudnn-cu12        | 9.23.2.1   | `a5e706320218dc7d661b0e13402f204eeccd07b18d061b4d60668f80e464dd1e` |
   | nvidia-nvjitlink-cu12    | 12.9.86    | `e3f1171dbdc83c5932a45f0f4c99180a70de9bd2718c1ab77d14104f6d7147f9` |

3. As `.so` das wheels (que são zips) são extraídas com `unzip -j` e
   **consolidadas** com as `.so` do sherpa/onnxruntime num único diretório:
   `build/sherpa-runtime/lib/`.
4. `patchelf --set-rpath '$ORIGIN'` é aplicado em `libonnxruntime.so`, nos
   `libonnxruntime_providers_*.so` e na cadeia `libsherpa-onnx-*.so` — assim
   cada lib acha as irmãs **no próprio diretório**, sem `LD_LIBRARY_PATH`.

### Cache de download
O `FETCHCONTENT_BASE_DIR` aponta por default para `~/.cache/transcritor-deps`
(override: `-DFETCHCONTENT_BASE_DIR=<dir>` ou env `TRANSCRITOR_DEPS_CACHE`).
Esse cache **sobrevive a `rm -rf build`** (não rebaixa ~800 MB toda vez), mas a
**fonte de verdade é a URL+hash**: numa máquina limpa o build rebaixa e produz o
mesmo resultado. O cache permanece **imutável** — as libs são **copiadas** para
`build/` antes de qualquer `patchelf`. **Nunca** se usa `/tmp` (efêmero).

### Ferramentas de build exigidas
`unzip` e `patchelf` (Fedora: `dnf install unzip patchelf`). O CMake falha com
mensagem clara se faltarem.

### Plataforma
Tarball/wheels são **linux-x64**. Em outra arquitetura o CMake aborta com
instrução p/ trocar as URLs/SHA256 ou compilar sherpa-onnx from-source.

---

## 3. Como o binário encontra as libs (RPATH / `$ORIGIN`)

**Achado de R1.1 (importante):** `RUNPATH` **não é transitivo** para bibliotecas
abertas via `dlopen` por *outra* biblioteca. O executável tem
`build/sherpa-runtime/lib` no `BUILD_RPATH` e acha `libsherpa-*`/`libonnxruntime`
por ele; mas o `libonnxruntime_providers_cuda.so` é aberto por `dlopen` pelo
`libonnxruntime.so` — e o loader resolve as **dependências do provider** pelo
`RUNPATH` do *provider* (ou por `LD_LIBRARY_PATH` do processo), **não** pelo do
executável. Sem tratamento, as 6 libs CUDA não são achadas e o provider falha com:

```
Failed to load library .../libonnxruntime_providers_cuda.so with error:
libcublasLt.so.12: cannot open shared object file: No such file or directory
```

**Solução adotada (sem `LD_LIBRARY_PATH`):** consolidar todas as `.so` num
diretório e gravar `RUNPATH=$ORIGIN` no `libonnxruntime.so` + providers (passo 4
acima). Como o provider e as libs CUDA ficam lado a lado, `$ORIGIN` resolve tudo.

- **Binários do projeto** (`transcritor`, `sherpa_smoke`, testes): recebem
  `build/sherpa-runtime/lib` no `BUILD_RPATH` via `sherpa_onnx_apply_rpath()`.
- **`LD_LIBRARY_PATH` não é necessário.** O smoke roda com `provider="cuda"`
  mesmo com a env limpa (`env -u LD_LIBRARY_PATH`). O ctest ainda faz um *prepend*
  do dir por robustez (cinto e suspensório), mas não depende dele.

### Empacotamento (R3 — fora do escopo de R1.1)
No bundle distribuível, copiar `build/sherpa-runtime/lib/` para junto do binário
(ex.: `<app>/lib/`) e manter o `$ORIGIN` já gravado resolve o runtime GPU sem
env. Decisões de tamanho (≈ provider 315 MB + cuDNN/cuBLAS centenas de MB) e de
fallback cross-vendor ficam para R3 (ver `feedback_app_distribuivel_canonico.md`).

---

## 4. Fallback CPU

`provider="cpu"` no `OfflineModelConfig`/`OfflineRecognizerConfig` roda 100% em
CPU — **sem nenhuma lib CUDA** (os `.so` CUDA nem são abertos). Use quando:
não há GPU NVIDIA, o driver é incompatível, ou a VRAM é insuficiente.

- Custo: STT em CPU mediu **RTF ≈ 1.97** (mais lento que tempo real) no spike
  (§2.4) — inviável p/ uso interativo com large-v3, aceitável p/ lotes/offline
  ou modelos menores (medium/small/distil).
- **Detectar o fallback silencioso:** se o CUDA falha no load, o onnxruntime
  pode cair p/ CPU **sem erro fatal** — e aí roda lento sem avisar. R1.3 deve
  integrar a detecção ao `DetectorGPU` já existente (ex.: confirmar processo na
  GPU via NVML, ou `debug=true` no 1º load e parsear o log do ORT). Política
  recomendada: `provider="cuda"` com fallback **explícito e logado** p/ CPU.

---

## 5. Verificação rápida (smoke)

O alvo `sherpa_smoke` (ligado por `WITH_SHERPA_ONNX=ON`) prova a integração:

```bash
cmake -G Ninja -B build -DWITH_SHERPA_ONNX=ON -DWITH_FASTER_WHISPER=OFF
cmake --build build --target sherpa_smoke

# Modo link-only (default; é o que o ctest 'tests_sherpa_smoke' roda):
./build/sherpa_smoke
#   imprime a versão do sherpa (carrega a cadeia de .so), monta um
#   OfflineRecognizerConfig com provider="cuda", e sai 0.

# Modo GPU real (opcional — exige os modelos Whisper large-v3 ONNX):
SHERPA_SMOKE_WHISPER_DIR=/caminho/para/sherpa-onnx-whisper-large-v3 \
  ./build/sherpa_smoke
#   cria o recognizer DE VERDADE na GPU (dlopen do provider CUDA + 6 libs).
```

Conferir a resolução das libs do provider:

```bash
LD_LIBRARY_PATH=build/sherpa-runtime/lib \
  ldd build/sherpa-runtime/lib/libonnxruntime_providers_cuda.so \
  | grep -E 'cublas|curand|cufft|cudart|cudnn'
# todas devem resolver para build/sherpa-runtime/lib/...  (nenhuma 'not found')

readelf -d build/sherpa-runtime/lib/libonnxruntime_providers_cuda.so | grep RUNPATH
# RUNPATH  [$ORIGIN]
```

---

## 6. Resumo (TL;DR)

- 6 libs CUDA-12/cuDNN-9 + subcomponentes cuDNN, obtidas por **wheels NVIDIA
  pinadas (URL+SHA256)** — **não** do ollama, **não** de `/tmp`.
- Tarball sherpa-onnx CXX pinado (URL+SHA256), zero-Python.
- Tudo consolidado em `build/sherpa-runtime/lib` com `RUNPATH=$ORIGIN` →
  **runtime GPU sem `LD_LIBRARY_PATH`**.
- Cache em `~/.cache/transcritor-deps` (override por flag/env), imutável,
  reprodutível em máquina limpa.
- Fallback `provider="cpu"` sem libs CUDA; R1.3 deve detectar o fallback.
