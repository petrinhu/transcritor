# Project Prompt for Claude — Full Qt6 C++ Linux App (whisper.cpp + diarization)

You are an expert C++ / Qt6 / Linux systems engineer. Generate the **complete, ready-to-clone Git repository** for Codeberg with the exact name: `voice-medical-transcriber`.

**Strict requirements (do not deviate):**

- **License**: PolyForm Noncommercial License 1.0.0 (create exact `LICENSE.md` with the official text).
- **All documentation in Markdown** (create every .md file listed below).
- **Architecture**: Strict 3-layer clean architecture (Backend / Middleware / Frontend) + full SOLID + modern C++20 POO. Every class must respect:
  - Single Responsibility
  - Open/Closed
  - Liskov Substitution
  - Interface Segregation
  - Dependency Inversion
- **Backend**: audio capture (QtMultimedia + PipeWire fallback), whisper.cpp inference, speaker diarization, file I/O.
- **Middleware**: VAD, audio normalization, speaker embedding management, thread pool, GPU detection.
- **Frontend**: Qt6 Widgets GUI (main window, record/start/stop, config panel, live preview, speaker list).

**Core features**:
- Real-time transcription **and** offline file processing (WAV/MP3).
- Local Whisper (whisper.cpp compiled as submodule).
- GPU acceleration: automatic detection and use of NVIDIA CUDA **or** AMD Vulkan (ROCm fallback) if available; fallback to CPU. Show in UI which backend is active.
- Speaker identification:
  - Doctor: pre-configured (save embedding in config).
  - Up to 4 additional patients detected at runtime (online clustering + embedding comparison).
  - Output format: `[HH:MM:SS.mmm] [médico]` or `[HH:MM:SS.mmm] [pessoa1]` ... `[pessoa4]`
- Microphone: use default system mic (PipeWire/PulseAudio) with manual selection dialog.
- Whisper models: in-app downloader with clear explanations (tiny, base, small, medium, large-v3). Store in `~/.config/voice-medical-transcriber/models/`.
- Output file: structured Markdown + JSON sidecar (easy to import into any LLM for medical report generation). Example:
[00:01:23.450] [médico] Bom dia.
[00:01:30.120] [pessoa1] Olá doutor.
- GUI only (desktop application, no systemd service).

**Project structure** (create this tree, but not only):
transcritor/
├── LICENSE.md
├── README.md
├── ARCHITECTURE.md
├── CLAUDE.md                  ← contract + full pendências table
├── TODO.md
├── CMakeLists.txt
├── .gitignore
├── cmake/
├── src/
│   ├── main.cpp
│   ├── backend/
│   ├── middleware/
│   ├── frontend/
│   └── utils/
├── include/
├── models/                    ← .gitkeep
├── resources/
├── tests/
└── scripts/build-fedora.sh

**Mandatory files to generate** (all in one response, each in a separate code block with full path):

1. `README.md` (Portuguese, installation on Fedora 43+, build instructions)
2. `LICENSE.md` (PolyForm Noncommercial 1.0.0 full text)
3. `ARCHITECTURE.md` (detailed layer diagram + SOLID justification)
4. `CLAUDE.md` (full contract: POO + SOLID + 3-layer rules + **numbered table of pendências** with columns: Nº | Pendência | Prioridade (Alta/Média/Baixa) | Dificuldade (Fácil/Média/Alta) | Status (✔ verde ou ✗ vermelho))
5. `TODO.md`
6. `CMakeLists.txt` (complete, with whisper.cpp as FetchContent, Qt6, CUDA/Vulkan detection, onnxruntime optional for embeddings)
7. All source files (skeleton + full comments explaining layer responsibility)
8. `scripts/build-fedora.sh` (dnf commands + cmake build)

**Additional rules**:
- Use only free/open-source libraries (Qt6, whisper.cpp, PipeWire, onnxruntime or libtorch-free alternative, no proprietary).
- All identifiers in Portuguese (snake_case): `capturador_audio`, `processador_diarizacao`, `configuracao_medico`, etc.
- Comments in Portuguese.
- Ready for `git init && git remote add origin https://codeberg.org/YOURUSER/voice-medical-transcriber.git`
- First commit message: "Initial commit - estrutura completa com contrato SOLID"

**Testes**

# Plano de Verificação FINAL para o projeto voice-medical-transcriber

Quero que você me entregue um plano de verificação FINAL e exaustivo ANTES de qualquer distribuição (beta ou release), focado apenas em:

1. Verificações de código (qualidade, corretude, boas práticas)
2. Verificações de segurança e CVE/dependências
3. QA (testes funcionais, regressão, precisão científica)
4. Verificação de UX/UI (consistência visual, usabilidade médica, acessibilidade mínima)

Regras obrigatórias para sua resposta:
- Use APENAS ferramentas e comandos que sejam gratuitos, open-source e disponíveis via gerenciadores de pacotes padrão (dnf no Fedora, apt no Debian/Ubuntu, pacman no Arch).
- NÃO mencione ferramentas pagas (PVS-Studio, Coverity, SonarCloud pago, Squish, etc.).
- NÃO sugira instalação de ferramentas que exijam conta/login ou chave paga.
- Gere um checklist numerado e detalhado que eu possa executar sozinho, com os comandos exatos (dnf/apt/pacman install quando necessário, flags recomendadas, etc.).
- Para cada item importante, explique brevemente POR QUE ele é crítico no contexto de um software médico de transcrição de voz (precisão de fala, diarização e relatório clínico).
- Priorize: precisão científica (WER/DER + fidelidade médica) > robustez > segurança > UX.
- **Avalie e estime** você mesmo o hardware mínimo e recomendado para rodar o aplicativo de forma aceitável (considerando Whisper large-v3 em tempo real, diarização online, QGraphicsView para preview de áudio, GPU CUDA/Vulkan, gravação contínua).
- Inclua verificação de compatibilidade com as principais distribuições Linux: Fedora (atual ~44 em março/2026), Debian (estável 12/13 ou testing), Arch Linux (rolling + derivados como Manjaro/EndeavourOS). Liste pacotes equivalentes e diferenças de nomes entre dnf/apt/pacman.

Estrutura da sua resposta:
1. Lista de pacotes a instalar em cada distro (Fedora via dnf, Debian/Ubuntu via apt, Arch via pacman) antes de começar
2. Estimativa de hardware mínimo e recomendado (com justificativa técnica para Whisper + diarização)
3. Verificações de código (análise estática + sanitizers + valgrind)
4. Verificações de segurança / CVE / hardening
5. QA e testes funcionais (incluindo validação científica com WER, DER, datasets médicos e comparação com transcrição manual)
6. Verificação final de UX/UI
7. testar em container (ou outro tipo) para as distros linux mais usadas, incluindo manjaro e arch
7. Ordem sugerida de execução + tempo estimado aproximado para cada etapa
8. Critérios claros de "pronto para distribuição" (o que deve estar zerado ou aceitável)

**Tabela pendencias**
crie um md de pendencias contendo uma tabela de pendências com numeracao, pendencia, prioridade, dificuldade e status com check verde ou x vermelho (colocar isso no claude.md)

Seja o mais técnico e específico possível. Não invente ferramentas que não existam nas distros. Foque em clang-tidy, cppcheck, valgrind, trivy, checksec, GammaRay (gamray), ctest, sox, ffmpeg, pavucontrol, etc. Tudo gratuito e disponível via repositórios oficiais.
