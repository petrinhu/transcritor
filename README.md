# 🩺 Transcritor Médico (voice-medical-transcriber)

O **Transcritor Médico** é uma ferramenta de transcrição clínica que roda **100% localmente** no computador do médico, sem enviar áudio ou texto para a nuvem. Os dados são gravados em banco SQLite **cifrado com AES-256-GCM**, com a chave-mestra guardada no keystore do sistema operacional. Projetado especificamente para o ecossistema **Fedora 43 + KDE Plasma 6 (Wayland)**.

> **Nota sobre proteção de dados:** o app foi desenhado com medidas técnicas de privacidade por padrão (processamento offline, criptografia em repouso, anonimização em logs). Isso descreve o que o software **faz tecnicamente** e **não constitui, por si só, uma declaração de conformidade com a LGPD**. A conformidade depende também de medidas organizacionais sob responsabilidade do controlador (o médico ou a clínica). Consulte [`docs/legal/`](docs/legal/) para a documentação de base legal, ROPA e orientações de uso conforme. Esses documentos são orientação técnica para alinhamento com advogado e não substituem aconselhamento jurídico.

---

## 🌟 Diferenciais Tecnológicos

*   **Identificação Biométrica (Diarização):** Motor ONNX (ECAPA-TDNN) que distingue automaticamente o médico do paciente com alta precisão.
*   **Privacidade Stealth (Ctrl+P):** Filtro de desfoque neural instantâneo para ocultar dados sensíveis em ambientes compartilhados.
*   **Comandos de Voz Estruturais:** Formatação de seções médicas (HDA, Conduta, Exame Físico) e listas inteligentes por voz.
*   **Injeção Nativa Wayland:** Integração via DBus com o KWin para escrita direta em qualquer prontuário eletrônico.
*   **Processamento 100% Offline:** Nenhuma amostra de áudio ou texto sai do seu computador. Persistência em SQLite cifrado (AES-256-GCM), chave no keystore do SO. Ver [`docs/legal/`](docs/legal/) para a documentação de proteção de dados.

---

## 💻 Stack Tecnológica

*   **Linguagem:** C++23 (Modern C++, Smart Pointers, RAII, `std::expected`).
*   **Interface:** Qt6 (Widgets) com suporte nativo a Wayland.
*   **IA de Transcrição:** `whisper.cpp` (OpenAI Whisper local).
*   **IA de Biometria:** `ONNX Runtime` (Modelo ECAPA-TDNN).
*   **Processamento de Áudio:** `RNNoise` (Supressão), `FFmpeg` (libav), `FFTW3`.
*   **Injeção de Texto:** `DBus` (`org.kde.KWin.FakeInput`).
*   **Segurança:** `OpenSSL` (AES-256-GCM), `SQLite` (Persistência Criptografada).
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

### 1. Dependências Críticas
```bash
sudo dnf install qt6-qtmultimedia-devel qt6-qtwayland-devel cmake gcc-c++ \
                 portaudio-devel fftw-devel openssl-devel onnxruntime-devel \
                 rnnoise-devel ffmpeg-devel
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
*   **Tecnologias:** C++23, Qt6, Whisper.cpp, RNNoise, ONNX Runtime.
*   **Licença:** GNU Affero General Public License v3.0 (AGPL-3.0).
*   **Contato:** [psilva.md@gmail.com](mailto:psilva.md@gmail.com)
*   **Repositório:** [Codeberg/drpetrus/voice-medical-transcriber](https://codeberg.org/drpetrus/voice-medical-transcriber)

---
*Forks e sugestões técnicas são bem-vindos via repositório oficial.*
