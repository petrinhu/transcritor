# Plano de Implementação — Onda R0 (De-risco + Limpeza)

> **Para workers agênticos:** executar via `superpowers:subagent-driven-development` (um agente especialista por tarefa, revisão entre tarefas). Steps com checkbox `- [ ]`. Regra do projeto: a thread principal coordena/integra/commita; os agentes implementam. Build + `ctest` verdes no fluxo principal antes de cada commit.

**Goal:** De-riscar a virada para sherpa-onnx (spike de prova-de-vida na GPU) e limpar o terreno (remover dead code + corrigir a regressão de segurança do WIP) ANTES de reescrever o core STT.

**Architecture:** R0 NÃO toca a arquitetura nova. Valida a premissa (sherpa-onnx roda na RTX 3050 4GB) e prepara o codebase. **R1-R3 (adapters sherpa-onnx, chunking VAD-driven, diarização `pessoa_x`, UI, distribuição) serão detalhadas em plano próprio APÓS o relatório do spike R0a** — escrever o código de R1 sem o spike violaria "medir antes de construir".

**Tech Stack:** C++23/Qt6, sherpa-onnx (onnxruntime), whisper.cpp, CMake, QtTest/Catch2.

Ref: design `docs/specs/2026-06-16-reescrita-core-sherpa.md`. Auditoria: `tool-results/{b6i0data0,b0ts3cbjn,b8ua1lc73}.txt`.

Dependências: **R0b e R0c são independentes do spike** (podem rodar em paralelo com R0a). R1 depende do relatório de R0a.

---

### Tarefa R0a — Spike de prova-de-vida do sherpa-onnx (EXPLORATÓRIO)

**Natureza:** validação/medição, NÃO TDD. Código descartável e isolado (executável `spike_sherpa` fora da árvore de produção). Entregável = relatório que alimenta o plano R1.
**Agente:** ml-engineer (com WebSearch/WebFetch).
**Objetivo:** provar empiricamente que o sherpa-onnx roda Whisper large-v3 ONNX na RTX 3050 4GB (provider CUDA) e diariza 2 vozes, medindo VRAM e qualidade pt-BR.

- [ ] **Passo 1** — Investigar API + artefatos: releases `k2-fsa/sherpa-onnx`; classes `OfflineRecognizer` (Whisper) e `OfflineSpeakerDiarization`; modelos ONNX exatos (Whisper large-v3 encoder/decoder/tokens; `pyannote-segmentation-3.0`; reuso do CAM++ já baixado); como habilitar provider CUDA (onnxruntime-gpu). Documentar URLs, tamanhos, SHA-256.
- [ ] **Passo 2** — Obter os modelos ONNX num diretório de teste (NÃO commitar; `.gitignore` já ignora `*.onnx`).
- [ ] **Passo 3** — Build mínimo isolado linkando sherpa-onnx (FetchContent pinado OU lib do sistema), provider CUDA.
- [ ] **Passo 4** — Rodar STT sobre um áudio pt-BR real (>10s) na GPU. Medir VRAM de pico (`nvidia-smi`) e latência. Capturar o texto.
- [ ] **Passo 5** — Rodar `OfflineSpeakerDiarization` sobre áudio com 2 vozes; confirmar separação em 2 clusters (speaker_0/speaker_1).
- [ ] **Passo 6** — Escrever `docs/specs/2026-06-16-spike-sherpa-resultado.md`: API real (assinaturas usadas), modelos+URLs+SHA, VRAM medida, qualidade pt-BR, latência, "como integrar" (o que R1/R2 precisam), e **veredicto GO/NO-GO**.

**Critério de aceitação:** texto pt-BR legível + VRAM de pico < 4GB + diarização separa 2 vozes. **Se NO-GO** (não cabe / qualidade ruim / API inviável): PARAR e reportar ao líder antes de R1 — a decisão de stack volta à mesa (fallback documentado: whisper.cpp/Vulkan já cobre STT; sherpa-onnx só p/ diarização).

---

### Tarefa R0b — Remover dead code (mecânico; paralelo ao spike)

**Agente:** backend-engineer.

**Remover:** `src/backend/motor_{vosk,parakeet,qwen3_asr}.cpp` + `include/backend/motor_{vosk,parakeet,qwen3_asr}.hpp`; `src/middleware/normalizador_audio.{cpp,hpp}`; `tests/test_normalizador_audio.cpp`.
**Modificar:** `CMakeLists.txt:234-283` (blocos WITH_VOSK/WITH_PARAKEET/WITH_QWEN3 + SOURCES); `config/engines.json` + `resources/engines.json` (entradas vosk/parakeet/qwen3-asr); `tests/test_motor_whisper.cpp:11-13,244-305` (includes + blocos de teste dos motores removidos); `tests/CMakeLists.txt` (registro de test_normalizador_audio).

- [ ] **Passo 1** — Revalidar com `grep` que `MotorVosk|MotorParakeet|MotorQwen3ASR|NormalizadorAudio` não têm call sites fora dos próprios arquivos/testes (a auditoria confirmou; reconfirmar antes de remover).
- [ ] **Passo 2** — Remover os arquivos e ajustar CMake/engines.json/testes.
- [ ] **Passo 3** — Rebuild FORÇADO (`touch` + `cmake --build`) — o compilador é a verdade (clangd dá falso-positivo após mexer em build/headers).
- [ ] **Passo 4** — `ctest` completo: 100% verde (contagem anterior menos os testes removidos).
- [ ] **Passo 5** — Commit: `refactor: remove dead code (motores Vosk/Parakeet/Qwen3 + NormalizadorAudio)`.

**Critério:** build limpo + `ctest` verde; nenhuma referência órfã.

---

### Tarefa R0c — Corrigir regressão de segurança do WIP + commitar BUG1/2/3

**Agente:** backend-engineer (revisão: security-engineer).
**Contexto:** o WIP não-commitado tem 3 fixes bons (BUG1 id do modelo; BUG2 página de identificação; BUG3 microfone selecionado) MAS reintroduz o nome do médico em PLAINTEXT no QSettings (regressão ID-148/169; o repo sincroniza para nuvem).

**Modificar:** `src/frontend/setup_wizard.cpp` (PaginaIdentificacao: cifrar o nome em `kDoctorNomeMedicoEnc` espelhando `doctor_lock.cpp:182-200`; `initializePage()` ler de `kDoctorNomeMedicoEnc` com fallback ao legado espelhando `doctor_lock.cpp:42-65`; remover a gravação plaintext em `kDoctorNomeMedico` ~linha 479). **Test:** `tests/test_frontend.cpp` (após validatePage: `kDoctorNomeMedico` plaintext NÃO existe; `kDoctorNomeMedicoEnc` existe e decifra para o nome).

- [ ] **Passo 1** — Ler `doctor_lock.cpp:42-65,182-200` (padrão de cifra/leitura já correto a espelhar).
- [ ] **Passo 2** — Escrever o teste que FALHA (plaintext não-gravado / enc gravado).
- [ ] **Passo 3** — Aplicar a cifra no setup_wizard espelhando o doctor_lock; remover o plaintext.
- [ ] **Passo 4** — build + `ctest` verde; confirmar o novo teste passa.
- [ ] **Passo 5** — Commit do WIP completo. Atenção: pre-commit (clang-format autofix) faz re-stash — se abortar, `git add -A && git commit` de novo (não encadear dois commits). Mensagem: `fix(wizard/painel/audio): id puro do modelo + pagina identificacao (nome cifrado) + microfone selecionado (BUG 1/2/3 + regressao plaintext)`.

**Critério:** nome do médico cifrado (zero plaintext em QSettings); build + `ctest` verde; WIP commitado.

---

## Self-review
- **Spec coverage:** R0 cobre o item "R0" do design (spike + dead code + WIP). R1-R3 ficam para plano próprio pós-spike (decisão explícita, não lacuna).
- **Placeholders:** as tarefas dão arquivos/critérios/comandos exatos e delegam o COMO aos agentes especialistas (que leem o código real) — coerente com a regra do projeto. O spike R0a é exploratório por natureza (não há código a fabricar).
- **Consistência:** chaves `kDoctorNomeMedicoEnc`/`kDoctorNomeMedico` e o padrão-fonte `doctor_lock.cpp` batem com a auditoria (lente segurança).
