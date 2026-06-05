# Instalação (build a partir do código-fonte)

> **Tipo:** How-to · **Público:** desenvolvedores e integradores · **Plataforma:** Fedora 43/44

Este guia mostra como compilar o Transcritor Médico a partir do código-fonte e rodá-lo.
Não há pacote binário oficial pré-construído ainda (pré-1.0). A receita abaixo espelha
o que o pipeline de CI faz (ver [`.forgejo/workflows/ci.yml`](../src/branch/main/.forgejo/workflows/ci.yml)).

[← Voltar ao Home](Home)

---

## Pré-requisitos

- **Fedora 43 ou 44** (a referência de build/CI é `fedora:44`).
- **C++23** (gcc-c++) e **CMake ≥ 3.20** com gerador **Ninja**.
- Sessão **KDE Plasma 6 (Wayland)** para usar a injeção de texto em runtime
  (não é necessária para compilar ou rodar os testes em modo headless).

---

## 1. Instalar as dependências de sistema

A lista abaixo é a usada no job `build-test` do CI. O RPM Fusion (free) é necessário
para o `ffmpeg-devel`.

```bash
sudo dnf -y install dnf-plugins-core
sudo dnf -y install \
  "https://mirrors.rpmfusion.org/free/fedora/rpmfusion-free-release-$(rpm -E %fedora).noarch.rpm"

sudo dnf -y install \
  gcc-c++ cmake ninja-build pkgconf-pkg-config git \
  qt6-qtbase-devel qt6-qtmultimedia-devel qt6-qttools-devel \
  qt6-qtwayland-devel qtkeychain-qt6-devel \
  openssl-devel rnnoise-devel onnxruntime-devel fftw-devel \
  ffmpeg-devel vulkan-loader-devel vulkan-headers glslc \
  cppcheck clang-tools-extra
```

O que cada grupo cobre:

| Dependência | Para quê |
|---|---|
| `gcc-c++`, `cmake`, `ninja-build`, `pkgconf-pkg-config`, `git` | Toolchain de build. |
| `qt6-qtbase/multimedia/tools/wayland-devel` | Qt6 (Widgets, Multimedia, Wayland). |
| `qtkeychain-qt6-devel` | Guarda da chave-mestra no keystore do SO (ADR-0002). |
| `openssl-devel` | AES-256-GCM, Argon2id, HKDF. |
| `rnnoise-devel` | Supressão de ruído em tempo real. |
| `onnxruntime-devel` | Inferência ECAPA-TDNN (diarização) e engines ONNX. |
| `fftw-devel` | Transformadas usadas no processamento de áudio. |
| `ffmpeg-devel` | libav (codec/format/util/swresample) para decodificação de áudio. |
| `vulkan-loader-devel`, `vulkan-headers`, `glslc` | Backend GPU Vulkan do whisper.cpp (compila shaders SPIR-V). |
| `cppcheck`, `clang-tools-extra` | Análise estática (gate de qualidade). |

> **glslc opcional, mas recomendado.** Sem ele, o CMake emite um aviso e os shaders
> SPIR-V do backend Vulkan não são recompilados. O build continua.

---

## 2. Obter o código

```bash
git clone https://codeberg.org/petrinhu/transcritor.git
cd transcritor
```

Dependências como **whisper.cpp** (tag `v1.7.2`), **moodycamel::concurrentqueue** e,
quando ausente do sistema, **QtKeychain** são resolvidas em tempo de configuração via
`FetchContent`, com tags fixadas para build reproduzível. Não há submódulos Git a
inicializar.

---

## 3. Configurar e compilar (Release)

```bash
cmake -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

cmake --build build -j"$(nproc)"
```

O modo **Release** ativa o hardening de segurança definido em
[`CMakeLists.txt`](../src/branch/main/CMakeLists.txt) (ID-206): `_FORTIFY_SOURCE=3`,
`-fstack-protector-strong`, `-fstack-clash-protection`, `-D_GLIBCXX_ASSERTIONS`,
PIE + full RELRO e, em x86_64, `-fcf-protection=full` (CET). Esses flags só fazem
efeito com otimização, por isso não são aplicados em Debug.

> **Cache de dependências.** Para acelerar reconfigurações, aponte o `FetchContent`
> para um diretório persistente:
> `-DFETCHCONTENT_BASE_DIR="$HOME/.cache/transcritor-deps"`.

---

## 4. Rodar

O `config/` (com o `engines.json`) é copiado para `build/` em tempo de configuração,
então o binário roda direto da árvore de build:

```bash
./build/transcritor
```

No **primeiro uso**, o aplicativo abre o **SetupWizard** obrigatório (selecionar
engine STT, baixar modelos, configurar microfone). Ver [Configuração](Configuracao).

---

## 5. Rodar os testes (opcional)

```bash
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure
```

O `QT_QPA_PLATFORM=offscreen` roda a suíte em modo headless (sem display nem áudio
real). Detalhes em [Contribuindo](Contribuindo).

---

## Opções de build (engines STT opcionais)

Por padrão, **apenas whisper.cpp** é compilado. Os demais engines ficam em modo
*stub* (não bloqueiam o app: `carregarModelo()` → false, `transcrever()` → vazio) até
serem habilitados por flag de CMake. Veja a referência completa em
[Motores STT](Motores-STT).

| Flag CMake | Engine | Default | Observações |
|---|---|---|---|
| `-DWITH_FASTER_WHISPER=ON` | Faster-Whisper (CTranslate2 v4.7.2) | OFF | Compila CTranslate2 (CPU-only INT8) via FetchContent. |
| `-DWITH_VOSK=ON` | Vosk (Kaldi) | OFF | Requer `libvosk` no sistema; aponte `-DVOSK_ROOT=...` se necessário. |
| `-DWITH_PARAKEET=ON` | Parakeet-TDT (ONNX) | OFF | Usa o ONNX Runtime já requerido; só define `HAS_PARAKEET`. |
| `-DWITH_QWEN3=ON` | Qwen3-ASR 1.7B (ONNX) | OFF | Usa o ONNX Runtime já requerido; modelo 1.7B pede VRAM ≥ 4GB. |

Exemplo habilitando faster-whisper:

```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DWITH_FASTER_WHISPER=ON
cmake --build build -j"$(nproc)"
```

---

## Instalação no sistema e empacotamento (opcional)

```bash
sudo cmake --install build               # instala binário + resources + config
```

O projeto também declara empacotamento via **CPack** (geradores `RPM` e `TGZ`,
ID-250). O RPM declara dependências de runtime `qt6-qtbase`, `qt6-qtmultimedia` e
`libonnxruntime`.

```bash
cd build && cpack                        # gera os pacotes a partir do build
```

---

[← Voltar ao Home](Home) · Próximo: [Configuração](Configuracao)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `.forgejo/workflows/ci.yml` e `CMakeLists.txt`.*
