# 🩺 Transcritor Médico (voice-medical-transcriber)

O **Transcritor Médico** é um aplicativo desktop que grava consultas clínicas, gera uma **transcrição diarizada com timestamps** e exporta o resultado para que o médico cole numa LLM externa (ChatGPT, Claude, etc.) e obtenha o **prontuário SOAP** pronto, com foco em psiquiatria. Roda **100% offline, sem nuvem**. Os dados são gravados em banco SQLite **cifrado com AES-256-GCM**, com a chave-mestra guardada no keystore do sistema operacional. Projetado para **Fedora 43 + KDE Plasma 6 (Wayland)**.

> **Nota sobre proteção de dados:** o app foi desenhado com medidas técnicas de privacidade por padrão (processamento offline, criptografia em repouso, anonimização em logs). Isso descreve o que o software **faz tecnicamente** e **não constitui, por si só, uma declaração de conformidade com a LGPD**. A conformidade depende também de medidas organizacionais sob responsabilidade do controlador (o médico ou a clínica). Consulte [`docs/legal/`](docs/legal/) para a documentação de base legal, ROPA e orientações de uso conforme. Esses documentos são orientação técnica para alinhamento com advogado e não substituem aconselhamento jurídico.

---

## Para que serve / Fluxo

O app resolve um problema concreto da consulta medica: o medico precisa de um prontuario estruturado sem ditá-lo em tempo real. O fluxo e:

1. **Gravar** -- o app captura o audio da consulta e transcreve ao vivo (linha provisoria visivel durante a gravacao).
2. **Diarizar** -- ao encerrar, o app roda diarizacao em lote e associa cada trecho ao falante (`pessoa_0`, `pessoa_1`, ...). O medico renomeia os rotulos depois.
3. **Exportar** -- acao "Exportar diarizado" gera dois arquivos:
   - **`.srt`** -- timecode relativo `HH:MM:SS,mmm`, um bloco por segmento, com o rotulo do falante.
   - **`.txt`** -- formato `dd/MM/yyyy - HH:mm:ss.zzz | [falante]: texto` (data-hora absoluta, 24h).
4. **Colar numa LLM** -- o medico abre o `.txt` no ChatGPT, Claude ou outro modelo de sua preferencia e pede o prontuario SOAP com raciocinio clinico.

A LLM **nao faz parte do app** -- esse passo e externo e manual. O app e 100% offline; nenhum dado sai da maquina. A acuracia do Whisper large-v3 (WER baixo, fronteiras de palavra intactas) ja e suficiente para a LLM reconstruir a intencao clinica.

Especificacao do export: [`docs/superpowers/specs/2026-06-18-export-diarizado-srt-txt-design.md`](docs/superpowers/specs/2026-06-18-export-diarizado-srt-txt-design.md).

---

## Diferenciais Tecnologicos

*   **Transcricao diarizada com timestamps:** Cada fala e rotulada por falante e tem data-hora absoluta -- insumo direto para LLM gerar prontuario SOAP.
*   **STT de alta qualidade (GPU):** sherpa-onnx v1.13.3 + Whisper large-v3 ONNX rodando na GPU via CUDA (onnxruntime). Decode intermediario exibe linha provisoria ao vivo durante a gravacao.
*   **Diarizacao em lote (CPU multi-thread):** sherpa-onnx OfflineSpeakerDiarization (pyannote-segmentation-3.0 + CAM++ embedding + FastClustering). Roda apos o stop, nao trava o app. Rotulos genericos `pessoa_0, pessoa_1, ...` -- nunca assume automaticamente quem e o medico.
*   **Export SRT + TXT:** Dois formatos complementares para alimentar LLMs externas.
*   **Privacidade Stealth (Ctrl+P):** Desfoque instantaneo para ocultar dados sensiveis em ambientes compartilhados.
*   **Injicao Nativa Wayland:** Integracao via DBus com o KWin para escrita direta em qualquer prontuario eletronico.
*   **100% Offline / Zero-cloud:** Nenhum audio ou texto sai do computador. SQLite cifrado (AES-256-GCM), chave no keystore do SO. Ver [`docs/legal/`](docs/legal/) para documentacao de protecao de dados.

---

## Stack Tecnologica

*   **Linguagem:** C++23 (Smart Pointers, RAII, `std::expected`).
*   **Interface:** Qt6 Widgets, Wayland nativo.
*   **STT:** `sherpa-onnx` v1.13.3 + Whisper large-v3 ONNX, GPU via CUDA (onnxruntime). Chunking VAD-driven (~10s) com decode intermediario.
*   **Diarizacao:** `sherpa-onnx` OfflineSpeakerDiarization = pyannote-segmentation-3.0 + CAM++ embedding + FastClustering. Zero Python.
*   **Audio:** `FFmpeg` (libav), `FFTW3`.
*   **Injicao de Texto:** DBus (`org.kde.KWin.FakeInput`).
*   **Seguranca:** `OpenSSL` (AES-256-GCM), `QtKeychain` (chave-mestra no keystore do SO), `SQLite`.
*   **Build System:** `CMake`.

---

## 📖 Guia Rápido de Uso (F1)

### 🎤 Operação Básica
1.  **Iniciar:** `Ctrl+R` ou ícone de microfone.
2.  **Pausar/Retomar:** `Barra de Espaço` (atalho tátil) ou comando de voz "Pausar gravação".
3.  **Encerrar:** `Ctrl+T` ou ícone de parar.
4.  **Limpeza:** Comando de voz "Limpar tudo" ou "Apagar última frase".

### 🗣️ Comandos de Voz Médicos
*   **Seções:** "Nova seção Exame Físico", "Histórico da doença", "Hipótese diagnóstica".
*   **Listas:** "Iniciar lista", "Próximo item", "Encerrar lista".
*   **Pontuação:** "ponto", "vírgula", "interrogação", "novo parágrafo".

### ⌨️ Atalhos Principais
*   `F1`: Abre este guia de Ajuda integrado.
*   `Ctrl+S`: Salva a transcrição (Markdown, PDF, JSON).
*   `Ctrl+P`: Ativa/Desativa o **Modo Stealth** (Desfoque).
*   `Ctrl+D`: Abre o **Editor de Dicionário** (Siglas e Medicamentos).
*   `🌗 Click`: Alterna entre temas Light, Dark e Automático.

---

## 🛠 Instalação (Fedora 43+)

### 1. Dependencias Criticas
```bash
sudo dnf install qt6-qtmultimedia-devel qt6-qtwayland-devel cmake gcc-c++ \
                 portaudio-devel fftw-devel openssl-devel onnxruntime-devel \
                 qtkeychain-qt6-devel ffmpeg-devel
```

### 2. Compilação e Execução
```bash
git clone --recursive https://codeberg.org/drpetrus/voice-medical-transcriber.git
cd voice-medical-transcriber
mkdir build && cd build
cmake .. && make -j$(nproc)
./transcritor
```

---

## 📊 Monitoramento de Hardware
A Barra de Status exibe em tempo real:
*   **CPU:** Carga atual do processador (via `/proc/stat`).
*   **GPU:** Backend ativo (CUDA, Vulkan ou CPU) para inferência do Whisper.

---

## 🛠 Developer Tools & Auditing

### Architecture & Code Audit (CRust_Agent)

Understand project health, identify SOLID violations, and plan improvements:

```bash
# Comprehensive architectural analysis
@me: "Audita o projeto Transcritor médico — mapeia arquitetura e violações"

# Agent provides:
# ✅ Layer mapping (Frontend → Foundation → Backend)
# ✅ SOLID validation (SRP, OCP, LSP, ISP, DIP)
# ✅ Design pattern analysis
# ✅ Code smell detection (God classes, duplication)
# ✅ Test coverage assessment
# ✅ Prioritized action plan (3 phases)
# ✅ Tool/skill requirements
```

**Documentation:**
- Quick Start: `~/.claude/agents/QUICKSTART.md`
- Real Examples: `~/.claude/agents/EXAMPLES.md`
- Testing: `~/.claude/agents/TESTING.md`

### Testing & Quality Assurance

Run comprehensive tests from command line:

```bash
# Quick feedback (unit + static analysis) — 8 min
/testes_completos --quick

# Full suite (T1-T12: all tests, fuzz, CVE scan) — 30 min
/testes_completos --all --report

# Security focus (static, CVE, secrets, SQL audit) — 10 min
/testes_completos --security

# Unit tests with coverage (70%+ target)
/testes_completos --coverage
```

**Documentation:**
- Skill: `~/.claude/skills/testes-completos/SKILL.md`
- Test Matrix: `~/.claude/skills/testes-completos/references/test-matrix.md`
- FAQ: `~/.claude/skills/testes-completos/references/FAQ.md`

### Task & Progress Tracking

Manage project tasks and dependencies:

```bash
# View current tasks
/tabela_pendencias view

# Add new task
/tabela_pendencias add "Task description"

# Update task status
/tabela_pendencias update ID

# Generate progress report
/tabela_pendencias report
```

**Documentation:**
- Skill: `~/.claude/skills/tabela-pendencias/SKILL.md`

---

## 👨‍⚕️ Autor e Licença
*   **Autor:** Dr. Petrus Silva Costa.
*   **Início do Projeto:** 29 de março de 2026.
*   **Tecnologias:** C++23, Qt6, sherpa-onnx (Whisper large-v3 + pyannote/CAM++), ONNX Runtime.
*   **Licença:** GNU Affero General Public License v3.0 (AGPL-3.0).
*   **Contato:** [psilva.md@gmail.com](mailto:psilva.md@gmail.com)
*   **Repositório:** [Codeberg/drpetrus/voice-medical-transcriber](https://codeberg.org/drpetrus/voice-medical-transcriber)

---
*Forks e sugestões técnicas são bem-vindos via repositório oficial.*
