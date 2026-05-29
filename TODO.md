# TODO — Tabela Mestra de Pendências

**Fonte única da verdade. Versão 2026-04-24 — Análise completa + multi-engine STT + diarização C++.**

**Modelo anterior:** Opus 4.7 (1M) · **Próxima sessão recomendada:** Sonnet 4.6 (high effort) lendo `memory/handoff_analise_2026_04_24.md` antes de tudo.

---

## 📊 Status Geral (Atualizado 2026-05-26 — Auditoria 4 agentes)

- ✅ **~46 prontas** (~27%): IDs 00-12, 14-20, 26-29, 90, 110-111, 114, 119-129, 130, 143-148
- ⚠️ **~7 parciais**: IDs 30, 34, 35, 54, 56, 57, 58
- ❌ **~124 por fazer** (~72%): 13, 21-25, 31-33, 36-53, 55, 59-89, 91-118, 131-142, 145-167, T01-T17, A01-A18
- **Discrepâncias auditadas 2026-04-24:** ID-13 redefinido; IDs 27-29 commitados ✅
- **Auditoria 2026-05-26:** 25 novos IDs (143-167); IDs 57/58 promovidos para ⚠️ (cobertos em test_formatador_markdown.cpp); ID-130 promovido para ⚠️ (Tasks 1-3 done)
- **Sessão 2026-05-26 (cont.):** ID-130 Task 4 ✅, ID-143 ✅, ID-144 ✅

**Total de itens:** 173 (148 base + 25 novos auditoria 2026-05-26)

---

## 🎨 Legenda de colunas

**Status:** ✅ pronto · ❌ pendente · ⚠️ parcial · 🚧 em progresso
**Refazer (🟢/🟡/🔴):**
- 🟢 **fazer/refazer**: item a fazer do zero OU item pronto que viola arquitetura/LGPD e precisa reescrita
- 🟡 **adaptar**: pronto mas requer ajuste pequeno (ex: expandir p/ multi-engine)
- 🔴 **não mexer**: pronto OK OU item descartado (não faz mais sentido)

**Modelos STT (para IDs que lidam com engine):** 🇧🇷=serve pt-BR · 🇺🇸=só inglês · 🌍=multilíngue · N/A=não aplicável

---

## Tabela Principal

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Estado Auditado |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **00** | ARCH | Interfaces (ports) obrigatórias: `IMotorTranscricao`, `IMotorDiarizacao`, `ICriptografia`, `IRepositorioSessao`, `IAudioCaptura` (DIP) | CRÍTICA | Alta | ✅ | 🟡 | N/A | Pronta, mas precisa absorver IEngineFactory (ID-130) |
| **01** | INFRA | CMake Fedora 43, Qt6, Ninja, todas deps | CRÍTICA | Média | ✅ | 🔴 | N/A | 8 testes verdes; preservar |
| **02** | INFRA | FetchContent: whisper.cpp v1.7.2, ONNX, FFTW3, RNNoise | CRÍTICA | Média | ✅ | 🟡 | 🇧🇷 | Adicionar CTranslate2 + Vosk como deps opcionais (ID-131/132) |
| **03** | INFRA | Build reproduzível: RPATH $ORIGIN, zero warnings, glslc | CRÍTICA | Média | ✅ | 🔴 | N/A | Preservar |
| **04** | INFRA | GPU runtime: GGML_VULKAN=ON, DetectorGPU Vulkan (NVIDIA/AMD/Intel → CPU fallback) | CRÍTICA | Média | ✅ | 🟡 | N/A | Expandir `DetectorGPU` p/ retornar VRAM total (requerido por ID-135) |
| **05** | SEGURANÇA | AES-256-GCM com seed aleatória por sessão | CRÍTICA | Alta | ✅ | 🔴 | N/A | 6 testes verdes; sólido |
| **06** | SEGURANÇA | Áudios sempre criptografados com seed aleatória por arquivo | CRÍTICA | Alta | ✅ | 🔴 | N/A | Sólido |
| **07** | DATABASE | SQLite único criptografado: PBKDF2/Argon2id KEK→DEK, WAL mode | CRÍTICA | Alta | ✅ | 🔴 | N/A | 7 testes verdes |
| **08** | BACKEND | MotorWhisper: wrapper whisper.cpp + GPU via DetectorGPU + multi-modelo | CRÍTICA | Alta | ✅ | 🟡 | 🇧🇷🌍 | Vira **um dos N** adapters (ID-130); manter como default |
| **09** | BACKEND | GerenciadorModelos: download assíncrono + listagem + SHA-256 | CRÍTICA | Alta | ✅ | 🟡 | 🌍 | Expandir catálogo p/ novos engines (ID-137) |
| **10** | BACKEND | MotorDiarizacao: ECAPA-TDNN via ONNX + identificarFalante + registrarMedico | CRÍTICA | Alta | ✅ | 🟡 | N/A | Manter como baseline; migra p/ pyannote-C++ em ID-138 |
| **11** | AUDIO | CapturadorAudio: QAudioSource, hotplug, lista dispositivos, low-latency | CRÍTICA | Média | ✅ | 🔴 | N/A | 13 testes verdes |
| **12** | AUDIO | ProcessadorVAD: energia RMS + hangover + sensibilidade | CRÍTICA | Média | ✅ | 🟡 | N/A | Será substituído pelo VAD neural (ID-139), mantido como fallback |
| **13** | AUDIO | **REDEFINIDO 2026-04-24:** Buffer streaming unificado para multi-engine STT — alimenta whisper.cpp/CT2/Vosk/Parakeet via contrato comum `IAudioFrame` | CRÍTICA | Média | ❌ | 🟢 | 🌍 | Originalmente "Buffer circular 3s zero-copy" (fantasma); redefinido para servir multi-engine |
| **14** | AUDIO | SupressorRuido: RNNoise integration, processamento in-place | CRÍTICA | Média | ✅ | 🔴 | N/A | Sólido |
| **15** | DATAMODEL | `SegmentoTranscricao {ts_ms, falante_id, texto, confianca}` | CRÍTICA | Média | ✅ | 🔴 | N/A | 14 testes; Q_DECLARE_METATYPE |
| **16** | DATAMODEL | `AliasMap<falante_id → display_name>` persistido no SQLite criptografado | CRÍTICA | Média | ✅ | 🔴 | N/A | 10 testes verdes |
| **17** | DATAMODEL | Nome do médico configurável (QSettings + DoctorLock) | CRÍTICA | Fácil | ✅ | 🔴 | N/A | Sólido |
| **18** | DATAMODEL | DoctorLock: captura 5s + embedding médico + nome → persiste criptografado | CRÍTICA | Média | ✅ | 🟡 | N/A | DIP fix pendente (ID-121) — injetar IAudioCaptura |
| **19** | DATAMODEL | DoctorLock → Foundation → MotorDiarizacao::registrarMedico conectado | CRÍTICA | Média | ✅ | 🔴 | N/A | 5 testes verdes |
| **20** | WIZARD | SetupWizard: "mostrar ao iniciar" checkbox | CRÍTICA | Fácil | ✅ | 🟡 | N/A | Expandir com recomendador de engine (ID-135) |
| **21** | WIZARD | SetupWizard: página download STT — lista engines+modelos + campo URL/FTP | CRÍTICA | Média | ❌ | 🟢 | 🇧🇷🌍 | Multi-engine: whisper/faster-whisper/vosk/parakeet/qwen3 |
| **22** | WIZARD | SetupWizard: página download diarização (ECAPA-TDNN + pyannote-C++ models) | CRÍTICA | Alta | ❌ | 🟢 | N/A | |
| **23** | WIZARD | SetupWizard: configuração microfone + teste áudio ao vivo | CRÍTICA | Fácil | ❌ | 🟢 | N/A | |
| **24** | WIZARD | Aviso se modelo STT ou diarização não encontrado → link Wizard | CRÍTICA | Fácil | ❌ | 🟢 | N/A | |
| **25** | SESSÃO | Diálogo iniciar: Nova Sessão / Continuar | CRÍTICA | Média | ❌ | 🟢 | N/A | |
| **26** | SESSÃO | Salvar sessão: segmentos + AliasMap + nome médico + refs áudio criptografados | CRÍTICA | Alta | ✅ | 🔴 | N/A | 11 testes verdes |
| **27** | SESSÃO | Carregar sessão: decrypt + recarregar editor + ListaFalantes + AliasMap | CRÍTICA | Alta | ✅ | 🔴 | N/A | Commit `a8f9707` 2026-04-24 |
| **28** | DIARIZAÇÃO | Display rich text: `[dd/mm/yyyy - hh:mm:ss.d - utc+x] - [nome]: texto` | CRÍTICA | Média | ✅ | 🔴 | N/A | Commit `a8f9707` |
| **29** | DIARIZAÇÃO | ListaFalantes: rename inline + AliasMap rebind retroativo + export | CRÍTICA | Média | ✅ | 🔴 | N/A | Commit `a8f9707` |
| **30** | DIARIZAÇÃO | Limite 9 falantes (PACIENTE_1..9) + aviso visual | CRÍTICA | Fácil | ⚠️ | 🟡 | N/A | Lógica ok; falta UI warning |
| **31** | EXPORT | Export .txt: `[timestamp] - [nome]: texto`, um segmento/linha | CRÍTICA | Fácil | ❌ | 🟢 | N/A | |
| **32** | EXPORT | Clipboard export (mesmo formato .txt) | CRÍTICA | Fácil | ❌ | 🟢 | N/A | |
| **33** | BACKEND | ModelChecksum: SHA-256 integridade todos modelos | Alta | Fácil | ❌ | 🟢 | 🌍 | |
| **34** | BACKEND | GerenciadorBanco: schema v1, prepared statements, audit log | Alta | Alta | ⚠️ | 🟡 | N/A | Schema ok; audit log ausente |
| **35** | BACKEND | LeitorEscritorArquivos: leitura WAV/FFmpeg + export multiformato | Alta | Média | ⚠️ | 🟡 | N/A | Áudio cifrado ok; export pendente |
| **36** | MIDDLEWARE | SanitizadorMedico: dicionário JSON, siglas PT-BR 2000+ termos | Alta | Média | ❌ | 🟢 | 🇧🇷 | |
| **37** | MIDDLEWARE | AnonimizadorLGPD: CPF/RG/nomes/e-mails/telefones | Alta | Média | ❌ | 🟢 | N/A | |
| **38** | MIDDLEWARE | ProcessadorComandos: regex de voz (pontuação, seções médicas) | Alta | Média | ❌ | 🟢 | N/A | |
| **39** | MIDDLEWARE | GerenciadorDicionario: CRUD termos médicos (JSON criptografado) | Alta | Média | ❌ | 🟢 | N/A | |
| **40** | MIDDLEWARE | InjetorTexto: DBus `org.kde.KWin.FakeInput` Wayland | Alta | Alta | ✅ | 🟢 | tests_injetor_texto | Injeção via clipboard + Ctrl+V sintético (FakeInput keycodes evdev); `authenticate()` na conexão DBus; LGPD: hint `x-kde-passwordManagerHint=secret` (klipper não arquiva) + restauro do clipboard pós-paste. Falta: wiring no pipeline (auto-type opcional do texto transcrito) |
| **41** | MIDDLEWARE | DetectorGPU: Vulkan enumeration + getNomeBackend + temSuporteGpu | Alta | Média | ✅ | 🟡 | N/A | Expandir getVRAMTotal (ID-04 depende) |
| **42** | MIDDLEWARE | GerenciadorPrompts: especialidades médicas p/ contextualizar STT | Alta | Média | ❌ | 🟢 | 🌍 | Útil só p/ engines que suportam prompt (Whisper, Qwen3) |
| **43** | AUDIO | NormalizadorAudio: auto-gain, fator configurável | Alta | Média | ❌ | 🟢 | N/A | |
| **44** | AUDIO | Visualizador FFT: espectrograma FFTW3 conectado CapturadorAudio | Alta | Média | ❌ | 🟢 | N/A | |
| **45** | SEGURANÇA | Auto-save incremental criptografado (30s, mín 10s) | Alta | Média | ❌ | 🟢 | N/A | |
| **46** | SEGURANÇA | Backup emergência + dirty session flag + N sessões recuperação | Alta | Média | ❌ | 🟢 | N/A | |
| **47** | LGPD | Expurgo de dados + data retention + wipe criptográfico | Alta | Média | ❌ | 🟢 | N/A | |
| **48** | LGPD | Logs anonimizados antes de persistência | Alta | Média | ❌ | 🟢 | N/A | |
| **49** | CONFIG | PainelConfiguracoes: abas Áudio/IA/Modelos/Privacidade/Export/Aparência | Alta | Alta | ❌ | 🟢 | N/A | |
| **50** | CONFIG | Aba Sessões: listar/visualizar/deletar (wipe seguro) | Alta | Alta | ❌ | 🟢 | N/A | |
| **51** | CONFIG | Toggle "exibir wizard ao iniciar" (sync com Wizard) | Alta | Fácil | ❌ | 🟢 | N/A | |
| **52** | CONFIG | Aba Modelos: lista STT engines+modelos + voice fingerprint + URL/FTP | Alta | Alta | ❌ | 🟢 | 🌍 | |
| **53** | CONFIG | Config: seleção dispositivo áudio + teste ao vivo | Alta | Fácil | ❌ | 🟢 | N/A | |
| **54** | UI | JanelaPrincipal: QTextEdit rich, ListaFalantes, PreviewAudio, StatusBar | Alta | Alta | ⚠️ | 🟡 | N/A | Parcial — rich text commit a8f9707 |
| **55** | UI | Atalhos: Espaço, Ctrl+S, Ctrl+P, F1 | Alta | Fácil | ❌ | 🟢 | N/A | |
| **56** | EXPORT | Export .md: Markdown com cabeçalho sessão + segmentos/falante | Alta | Fácil | ⚠️ | 🟡 | N/A | Formatador existe, wiring pendente |
| **57** | EXPORT | Export .json: metadados + array SegmentoTranscricao + AliasMap | Alta | Média | ⚠️ | 🟡 | N/A | Lógica coberta em `test_formatador_markdown.cpp` (12 funções JSON); falta wiring UI |
| **58** | EXPORT | Export .srt: legenda SRT + identificação falante | Alta | Média | ⚠️ | 🟡 | N/A | Lógica coberta em `test_formatador_markdown.cpp` (11 funções SRT); falta wiring UI |
| **59** | BACKEND | MotorWhisper: confidence score (média prob tokens) | Média | Média | ❌ | 🟢 | 🇧🇷 | |
| **60** | MIDDLEWARE | HotSwapModel: troca modelo STT sem reiniciar | Média | Alta | ❌ | 🟢 | 🌍 | Fundamental no multi-engine — hot swap entre engines também |
| **61** | AUDIO | PreviewAudio: waveform display QGraphicsView | Média | Média | ❌ | 🟢 | N/A | |
| **62** | UI | QToolBar: gravar/parar/export/config/stealth/tema | Média | Fácil | ❌ | 🟢 | N/A | |
| **63** | UI | QMenuBar: Arquivo/Editar/Visualizar/Ajuda | Média | Fácil | ❌ | 🟢 | N/A | |
| **64** | UI | StatusBar: backend GPU, modelo, confiança, CPU% | Média | Fácil | ❌ | 🟢 | N/A | |
| **65** | UI | Motor temas Light/Dark QSS (troca dinâmica) | Média | Fácil | ❌ | 🟢 | N/A | |
| **66** | UI | Indicador confiança por segmento (barra ou %) | Média | Média | ❌ | 🟢 | N/A | |
| **67** | DIARIZAÇÃO | ListaFalantes: pulse animation quem está falando | Média | Fácil | ❌ | 🟢 | N/A | |
| **68** | EXPORT | Export .pdf: relatório médico formatado | Média | Alta | ❌ | 🟢 | N/A | |
| **69** | SEGURANÇA | Modo Stealth (Ctrl+P): QGraphicsBlurEffect Wayland | Média | Fácil | ❌ | 🟢 | N/A | |
| **70** | UI | MiniPainel flutuante always-on-top | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **71** | UI | JanelaAjuda (F1): Markdown viewer README.md interno | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **72** | UI | Assets: ícones SVG médicos + .qrc com temas | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **73** | UI | Ícone de tema dinâmico toolbar (sol/lua) | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **74** | BACKEND | GerenciadorDownload: HTTP/HTTPS/FTP async + SHA-256 + retry + cancel | Alta | Alta | ❌ | 🟢 | 🌍 | |
| **75** | BACKEND | Catálogo modelos: JSON curado (engine, nome, URL, SHA-256, tamanho, idiomas, VRAM mín) | Alta | Média | ❌ | 🟢 | 🌍 | **Expandido em ID-137** |
| **76** | SEGURANÇA | Crash recovery dialog + retomada/descarte criptografado | Alta | Média | ❌ | 🟢 | N/A | |
| **77** | WIZARD | Aviso VRAM insuficiente ao selecionar modelo + fallback CPU/RAM | Alta | Fácil | ❌ | 🟢 | 🌍 | Será implementado como parte do recomendador (ID-135) |
| **78** | UI | Aviso senha incorreta: QMessageBox + 3 tentativas → close | Alta | Fácil | ❌ | 🟢 | N/A | |
| **79** | UX | Aviso modelo diarização ausente | Alta | Fácil | ❌ | 🟢 | N/A | |
| **80** | UX | Alerta dispositivo áudio desconectado + reconectar/encerrar | Alta | Média | ❌ | 🟢 | N/A | |
| **81** | UX | Indicador VAD na StatusBar (Silêncio/Voz/Sem sinal) | Alta | Fácil | ❌ | 🟢 | N/A | |
| **82** | UX | Diferenciar senha incorreta vs banco corrompido | Alta | Fácil | ❌ | 🟢 | N/A | |
| **83** | UX | Diálogo falha export (msg SO) | Alta | Fácil | ❌ | 🟢 | N/A | |
| **84** | UX | Aviso SHA-256 inválido pós-download + Re-download/Cancel | Alta | Fácil | ❌ | 🟢 | 🌍 | |
| **85** | UX | Indicador permanente CPU fallback na StatusBar | Alta | Fácil | ❌ | 🟢 | N/A | |
| **86** | UX | Alerta falha auto-save na StatusBar | Alta | Fácil | ❌ | 🟢 | N/A | |
| **87** | UX | Toast confirmação sessão salva manual Ctrl+S | Média | Fácil | ❌ | 🟢 | N/A | |
| **88** | UX | Aviso médico não configurado + Configurar/Continuar | Alta | Fácil | ❌ | 🟢 | N/A | |
| **89** | LGPD | Aviso LGPD ao copiar clipboard + checkbox "não mostrar" | Alta | Fácil | ❌ | 🟢 | N/A | |
| **90** | SEGURANÇA | IDerivadorChave + DerivadorArgon2id (DIP) + HKDF-SHA256 | EXTREMA | Média | ✅ | 🔴 | N/A | 13 testes verdes |
| **110** | INFRA | GPU Context Pool: moodycamel ConcurrentQueue MPMC | CRÍTICA | Média | ✅ | 🔴 | N/A | Sólido |
| **111** | BACKEND | STT Multi-Threading: 4 contextos Whisper dinâmicos (VRAM) | CRÍTICA | Alta | ✅ | 🟡 | 🇧🇷🌍 | Adaptar para multi-engine pool (ID-130) |
| **112** | BACKEND | Diarization Async: thread separada paralela c/ encrypt, fallback | CRÍTICA | Média | ❌ | 🟢 | N/A | Design pronto, blocked by ID-138 |
| **113** | INFRA | Performance Monitoring: latency P50/P95/P99 + 6 pontos | Alta | Média | ❌ | 🟢 | N/A | |
| **114** | DATAMODEL | AliasMap LRU Cache: load-on-demand, 20-slot, LGPD zeroing | CRÍTICA | Média | ✅ | 🔴 | N/A | 8 testes verdes |
| **115** | INFRA | Pipeline Integration: wire all stages + backpressure | CRÍTICA | Alta | ❌ | 🟢 | N/A | |
| **116** | UI | QSS/Resource Paths: "No file name specified" ao carregar temas | Alta | Fácil | ❌ | 🟢 | N/A | |
| **117** | AUDIO | Microphone input-level validation no Wizard | Alta | Fácil | ❌ | 🟢 | N/A | |
| **118** | INFRA | std::expected<T,E> Migration: GerenciadorBanco, Criptografia, Modelos | Alta | Alta | ❌ | 🟢 | N/A | Dep: A18 |
| **119** | INFRA | Foundation QtConcurrent lifetime fix (UAF guard) | CRÍTICA | Baixa | ✅ | 🔴 | N/A | QVector<QFuture>+mutex, 19/19 |
| **120** | BACKEND | GerenciadorModelos threading refactor (QPointer + deleteLater) | CRÍTICA | Média | ✅ | 🔴 | N/A | 19/19 testes |
| **121** | FRONT | DoctorLock DIP fix (injetar IAudioCaptura) | IMPORTANTE | Baixa | ✅ | 🔴 | N/A | IQObjectAdapter mixin; null-guard em iniciar/finalizar |
| **122** | FRONT | JanelaPrincipal DIP fix: GerenciadorModelos via Foundation port | IMPORTANTE | Média | ✅ | 🔴 | N/A | IGerenciadorModelos port criado; Foundation expõe accessor |
| **123** | FOUND | IAudioCaptura::asQObject() removal (ISP violation) | IMPORTANTE | Alta | ✅ | 🔴 | N/A | IQObjectAdapter separado; IAudioCaptura com 5 métodos |
| **124** | FRONT | Hardware monitor fora da UI thread (QtConcurrent) | CRÍTICA | Baixa | ✅ | 🔴 | N/A | 19/19 testes |
| **125** | FRONT | QGraphicsBlurEffect leak: reutilizar instância | IMPORTANTE | Trivial | ✅ | 🔴 | N/A | blurEffect_ em Impl; setEnabled toggle; criado uma vez |
| **126** | FRONT | ListaFalantes delete item: takeItem + delete | IMPORTANTE | Trivial | ✅ | 🔴 | N/A | clear() já é seguro; comentário-guarda no código |
| **127** | INFRA | QSettings keys centralizadas (`include/utils/settings_keys.hpp`) | COSMÉTICA | Baixa | ✅ | 🔴 | N/A | SK:: namespace; bug "ai/modelo" -> kAiModeloPadrao corrigido |
| **128** | INFRA | Padronização headers: todos `#pragma once` | COSMÉTICA | Baixa | ✅ | 🔴 | N/A | 45 headers convertidos |
| **129** | FRONT | Dialogs responsivos: QSizePolicy + minimumSize | COSMÉTICA | Média | ✅ | 🔴 | N/A | setFixedSize -> setMinimumSize + setSizeGripEnabled |

---

## 🆕 Novos IDs (2026-04-24) — Multi-Engine STT + Diarização C++ Pura

### Multi-Engine STT (decisão usuário: "D — escolha no Wizard + recomendação por hardware/língua")

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **130** | ARCH | **`IEngineFactory` + `EngineRegistry`:** factory abstrata que instancia o `IMotorTranscricao` escolhido (whisper/ct2/vosk/parakeet/qwen3); registro com metadados (nome, idiomas suportados, VRAM mínima, formato de modelo) | CRÍTICA | Alta | ✅ | 🟡 | 🌍 | Tasks 1-4 ✅ — commit 8f47b42 |
| **131** | BACKEND | **Adapter `MotorFasterWhisper`:** wrapper CTranslate2 via libctranslate2; mesmo `IMotorTranscricao`; 4x mais rápido que whisper.cpp; suporta todos idiomas Whisper | Alta | Alta | ✅ | 🟢 | 🇧🇷🌍 | dep: FetchContent CTranslate2; Int8/Int16 quantization |
| **132** | BACKEND | **Adapter `MotorVosk`:** wrapper libvosk (Kaldi-based); extremamente leve (CPU ≤500MB RAM); modelo PT-BR oficial disponível | Média | Média | ❌ | 🟢 | 🇧🇷 | Ideal para hardware mínimo; modo offline puro |
| **133** | BACKEND | **Adapter `MotorParakeet`:** wrapper ONNX Runtime c/ modelo Parakeet-TDT-0.6B-v3 convertido p/ ONNX; sem pt-BR oficial (pt europeu) — oferecido como opção avançada | Baixa | Alta | ❌ | 🟡 | 🇺🇸🌍 | Só expor se usuário seleciona idioma ≠ pt |
| **134** | BACKEND | **Adapter `MotorQwen3ASR`:** wrapper ONNX Runtime para Qwen3-ASR 1.7B (52 idiomas inclui pt-BR); Apache 2.0; pode ser overkill para VRAM <4GB | Baixa | Alta | ❌ | 🟢 | 🇧🇷🌍 | Requer quantização GGUF/ONNX |
| **135** | WIZARD | **Recomendador de engine no Wizard:** detecta (a) GPU via `DetectorGPU`, (b) VRAM total, (c) RAM total, (d) idioma escolhido; retorna tupla `(engine, modelo, qualidade esperada)` com explicação humana. Ex.: `"Dr. Petrus, sua RTX 3050 6GB + pt-BR → Faster-Whisper Small int8 (P95 <3s)"` | CRÍTICA | Alta | ❌ | 🟢 | 🇧🇷🌍 | Depende de ID-130, 04 (VRAM), 21 (página download) |
| **136** | MIDDLEWARE | **HotSwap engine em runtime:** trocar entre engines durante a sessão sem restart (drain queue → swap pool → resume); UI: dropdown na StatusBar | Média | Alta | ❌ | 🟢 | 🌍 | Extensão do ID-60 para cross-engine |
| **137** | BACKEND | **Catálogo expandido em `config/engines.json`:** para cada engine lista modelos disponíveis com URL, SHA-256, tamanho MB, VRAM mín GB, idiomas, WER médio, licença; editável manualmente pelo usuário | Alta | Média | ❌ | 🟢 | 🌍 | Substitui ID-75 legado |

### Diarização 100% C++23 (Estratégia D Híbrida — decisão usuário 2026-04-24)

**Regra dura:** ZERO Python no runtime. Modelos PyTorch convertidos para `.onnx` UMA VEZ em dev-time via `scripts/convert_models.py` isolado (não vai pro binário). Runtime consome apenas `.onnx` via ONNX Runtime C++. Detalhes em `memory/handoff_analise_2026_04_24.md` §7.11.

**Insight-chave:** consulta médica com DoctorLock é **classificação com âncora**, não **clustering**. Logo, Agglomerative+PLDA é dispensado — a lógica greedy do ID-10 é reutilizada.

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **138** | BACKEND | **Port `pyannote/segmentation-3.0` → ONNX (C++23):** sliding window 5s; log-mel spec via FFTW3; Powerset decoder em C++ combinando 7 classes → decisão de turno + overlap | CRÍTICA | Alta | ❌ | 🟢 | N/A | ~6 MB, MIT. Detecta quem fala quando + overlap |
| **139** | BACKEND | **Port `speechbrain/spkrec-ecapa-voxceleb` → ONNX (C++23):** embedding 192-dim por chunk; MFCC/FBank pre-proc em C++; L2-norm. Alternativa leve: WeSpeaker ResNet34 (MIT, ~16MB) | CRÍTICA | Alta | ❌ | 🟢 | N/A | ~20 MB, Apache 2.0. Superior ao ECAPA-TDNN atual |
| **140** | — | **DESCARTADO 2026-04-24** — Clustering Agglomerative+PLDA era overkill p/ caso clínico 2-3 falantes. Substituído por classificação greedy com âncora DoctorLock (reuso ID-10). Se Sonnet sentir necessidade, PARAR e perguntar | — | — | 🔴 | 🔴 | N/A | Preservado no ID só p/ histórico |
| **141** | MIDDLEWARE | **VAD neural Silero-VAD ONNX (C++23):** substitui VAD RMS (ID-12); estado LSTM manual entre janelas em `std::vector<float>`; 8ms/frame CPU | Alta | Média | ❌ | 🟢 | N/A | 2.3 MB, MIT. Mais robusto a ruído |
| **142** | BACKEND | **`MotorDiarizacaoPyannoteCpp` (C++23):** `IMotorDiarizacao` que encadeia 138+139+141 + **classificação greedy com âncora** (cos>0.85 MÉDICO / >0.70 PACIENTE_N / senão novo até 9); seleção runtime via `QSettings["diarizacao/motor"]="ecapa"\|"pyannote"`; teste automático `ldd \| grep python` deve retornar vazio | CRÍTICA | Alta | ❌ | 🟢 | N/A | Orquestrador final. **Sem clustering.** Fallback ECAPA se modelos falharem ao carregar |

---

## 🆕 Achados Auditoria 2026-05-26 (IDs 143–167)

**Fonte:** 4 agentes paralelos (SOLID/camadas, cobertura de testes, segurança/LGPD, Qt patterns). Todos os problemas confirmados com file:line.

### Segurança & LGPD — EXTREMA/CRÍTICA

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **143** | SEGURANÇA | **Data race MotorDiarizacao + ultimoFalante** — `pimpl_->falantes.push_back()` e `pimpl_->ultimoFalante` acessados sem mutex por múltiplos `QtConcurrent::run` concorrentes → UB, corrupção de embeddings biométricos, possível crash silencioso | EXTREMA | Fácil | ✅ | 🟢 | N/A | commit b563753 — mutexFalantes_ em MotorDiarizacao::Impl + mutexFalante_ em Foundation::Impl |
| **144** | SEGURANÇA | **Backup emergência com chave AES determinística** — `realizarBackupEmergencia` instancia `Criptografia` default (IKM=vazio → chave pública/idêntica em toda instalação); temp file grava transcrição em claro antes de cifrar (recuperável por forense) | EXTREMA | Média | ✅ | 🟢 | N/A | commit HEAD — `criptoBkp_` com chave aleatória por instalação (RAND_bytes → QSettings); criptografar/descriptografar em memória via criptografarTexto/descriptografarTexto (zero disco em claro) |
| **145** | SEGURANÇA | **Export PII em claro** — `exportarTranscricao` grava .txt/.md/.pdf em `Documents/` sem criptografia, sem `AnonimizadorLGPD`, sem audit log; violação LGPD Art.6 (segurança) e Art.11 (dado de saúde) | EXTREMA | Média | ✅ | 🟢 | N/A | commit HEAD — AnonimizadorLGPD aplicado ao conteúdo antes de gravar; LOG_INFO(LGPD_AUDIT) sem PII registra formato/segmentos/filename |
| **146** | SEGURANÇA | **Embedding biométrico em claro** — `GerenciadorEmbeddings::salvarEmbeddingMedico` serializa vetor float[512] (dado biométrico LGPD Art.11) sem criptografia via QDataStream | EXTREMA | Média | ✅ | 🟢 | N/A | commit HEAD — API exige `ICriptografia*` obrigatório; fail-secure se null; serializa via base64+criptografarTexto |
| **147** | SEGURANÇA | **Criptografia fail-open + chave AES não zerada** — `EVP_Encrypt*`/`EVP_Decrypt*` sem checar retorno → falha silenciosa pode gravar dado não cifrado; `~Criptografia() = default` → chave AES 256-bit permanece na heap após destruição; `criptografarArquivo` usa `fromUtf8` em dados binários (corrompe áudio) | CRÍTICA | Alta | ✅ | 🟢 | N/A | commit HEAD — checks em todas EVP calls + return {} fail-secure; destrutor com OPENSSL_cleanse(chave_) |
| **148** | LGPD | **`nome_medico` em QSettings em claro** — `doctor/nome_medico` gravado via `QSettings::setValue` em `~/.config/...` texto claro; inconsistente com SQLite que cifra `nome_medico_enc` com KEK | CRÍTICA | Fácil | ✅ | 🟢 | N/A | commit HEAD — DoctorLock grava SK::kDoctorNomeMedicoEnc (AES-GCM) e remove plaintext; MotorDiarizacao lê enc com fallback plaintext legado |
| **149** | SEGURANÇA | **`salvarAudio()` API plaintext pública** — `LeitorEscritorArquivos::salvarAudio` grava WAV em claro; não é chamado hoje mas é API pública que viola mandato "áudio nunca em plaintext" | Alta | Trivial | ✅ | 🟢 | N/A | `[[deprecated]]` apontando p/ `salvarAudioCriptografado` (ID-06); não chamado → sem warning de uso. Commit 4a9f937 |
| **150** | SEGURANÇA | **Pipeline processarAudio desconectado do store cifrado** — `processarAudio` emite `novaTranscricao(seg)` mas nunca chama `repositorioSegmentos_->salvarSegmento`; toda infra KEK/DEK existe mas transcrições só vivem em RAM + backup com chave fixa | CRÍTICA | Alta | ✅ | 🟢 | N/A | `foundation.cpp:210-265`. Wire obrigatório ao `salvarSegmento` cifrado com DEK. Blocks ID-45 (auto-save) |
| **151** | LGPD | **qInstallMessageHandler ausente + Logger sem anonimização + bug setFileName** — sem handler: qDebug vaza para journald; Logger grava em arquivo sem `AnonimizadorLGPD`; bug: `pimpl_->arquivo` nunca recebe `setFileName` → `open()` sempre falha silenciosamente | Alta | Média | ✅ | 🟢 | tests_logger | `setFileName` corrigido; anonimizador injetado por DIP (`std::function`, default identidade) — `main.cpp` injeta `AnonimizadorLGPD`; `qInstallMessageHandler` roteia qXxx p/ Logger (sem recursão, escreve direto em stderr); path por `TRANSCRITOR_LOG_PATH`; mutex multi-thread. Commit 4a9f937 |
| **152** | INFRA | **SQLite sem secure_delete + sem VACUUM pós-delete** — `deletarSessao` faz `DELETE` SQL sem `PRAGMA secure_delete=ON`; dados decifráveis ficam em páginas livres do WAL após expurgo | Alta | Fácil | ✅ | 🟢 | tests_banco | `PRAGMA secure_delete=ON` em `abrirBanco`; `VACUUM` pós-delete; CASCADE remove segmentos+alias; getter `secureDeleteAtivo()`. Commit 4a9f937 |

### Arquitetura & SOLID

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **153** | ARCH | **HotSwapModel Middleware→Backend violação** — `hot_swap_model.hpp:7` inclui `backend/motor_whisper.hpp` e armazena `std::shared_ptr<MotorWhisper>` (concreto); Middleware nunca deve depender de adaptadores Backend | CRÍTICA | Fácil | ✅ | 🟢 | N/A | Substituir por `std::shared_ptr<IMotorTranscricao>`; remover include Backend do header público |
| **154** | ARCH | **JanelaPrincipal inclui concretos Backend** — `janela_principal.cpp:37-43` inclui `leitor_escritor_arquivos.hpp`, `motor_diarizacao.hpp`, `motor_whisper.hpp`; `abrirArquivo()` tem corpo vazio — nenhum include justificado | CRÍTICA | Fácil | ✅ | 🟢 | N/A | Remover os 3 includes; Frontend usa apenas interfaces Foundation |
| **155** | ARCH | **SetupWizard DIP violation** — `setup_wizard.cpp:139` instancia `GerenciadorModelos` concreto (`make_unique<GerenciadorModelos>(this)`); inclui `capturador_audio.hpp`; ModelPage/EcapaPage duplicam ~90% da estrutura | Alta | Média | ✅ | 🟢 | tests_frontend | Porta `IDownloadModelos` (QObject abstrato c/ sinais); `GerenciadorModelos` reparentado; base `ModelDownloadPage` (Template Method, ~130 linhas DRY) consome a porta injetada; `SetupWizard` = único composition root. Commit 1b58397 |
| **156** | ARCH | **JanelaPrincipal instancia infraestrutura concreta** — `realizarBackupEmergencia` e `verificarSessaoPerdida` instanciam `Criptografia` local; `adicionarTermoDicionario` instancia `GerenciadorDicionario` diretamente | Alta | Média | ✅ | 🟢 | suite completa | Cripto local da `iniciarGravacao` era duplicata da `criptoBkp_` (mesma kBackupChave) → reusa o membro; `criptoBkp_` mantém chave própria (ID-144). Dicionário: nova porta `IGerenciadorDicionario` (ISP, 2 métodos) + `unique_ptr` na UI. Commit 36b6052 |
| **157** | ARCH | **GerenciadorBanco.hpp expõe tipos concretos no header público** — inclui `backend/derivador_argon2id.hpp` e `utils/criptografia.hpp`; qualquer cliente inclui transitivamente OpenSSL | Média | Média | ✅ | 🟢 | tests_banco | Membros → `unique_ptr<ICriptografia>` (KEK+DEK distintos) + `unique_ptr<IDerivadorChave>`; concretos no .cpp; header só interfaces leves. `g++ -H` confirma 0 OpenSSL. Commit 599d754 |
| **158** | ARCH | **Foundation SRP + ausência de IFoundation** — 14+ métodos públicos (container DI + proxy + sessão + setters); sem `IFoundation` impede mock de `JanelaPrincipal` em testes de integração | Média | Alta | 🟡 parcial | 🟢 | suite completa | **Fase 1 ✅** (commit 62542be): porta `IFoundation` (QObject abstrato), Foundation reparentado, sinais de wiring fora da interface, ADR-0001. **Fase 2 pendente**: injeção por construtor via `composition_root` — mais invasiva que o previsto (`banco_`/`aliasCache_` são colaboradores de runtime da UI; exige injetar ports não-owning). Sem isso, mock da UI não destrava |

### Qt6/C++ Runtime

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **159** | QT | **QThread sem `finished→deleteLater` em GerenciadorModelos** — `QThread::create(...)` em `gerenciador_modelos.cpp:458` sem conexão `finished→deleteLater`; se `validarDownload()` chamado 2x, `QThread*` anterior fica sem dono | Alta | Trivial | ✅ | 🟢 | tests_backend | `connect(thread, finished, thread, deleteLater)` antes de `start()`. Commit 4936745 |
| **160** | QT | **Qt::X11BypassWindowManagerHint em MiniPainel (Wayland-only)** — `mini_painel.cpp:12` usa flag X11 (proibido, zero X11); silenciosamente ignorado em Wayland; always-on-top pode não funcionar; `setFixedSize(220,80)` viola regra dialogs responsivos | Alta | Trivial | ✅ | 🟢 | N/A | Removido `X11BypassWindowManagerHint`; `setFixedSize`→`setMinimumSize`. Commit 4936745 |
| **161** | QT | **emit de worker thread sem invokeMethod + SK:: hardcoded em exportarTranscricao** — `foundation.cpp:260` emite `novaTranscricao` direto de QtConcurrent (deve usar `invokeMethod Qt::QueuedConnection`); `janela_principal.cpp:858,864` hardcoded "ui/tipo_pasta_saida"/"ui/pasta_saida" em vez de `SK::` | Alta | Trivial | ✅ | 🟢 | tests_foundation | `emit`+`salvarSegmento` empacotados em `invokeMethod(Qt::QueuedConnection)` (QSqlDatabase thread-affinity); strings → `SK::kUiTipoPastaSaida`/`SK::kUiPastaSaida`. Commit 4936745 |

### Testes

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **162** | TESTE | **Renomear 160 funções `teste*` → `tdd_*/atdd_*`** — 7 suites com prefixo incorreto; invisíveis para grep/CI/skill `/testes_completos`; count real ~317 funções vs 157 declarado no inventário | Alta | Fácil | ✅ | 🟢 | todas as suites | 170 slots `teste*` renomeados p/ `tdd_*` (atdd_* já convertidos antes); varredura global confirma ZERO `void teste*` em `tests/`; 25/25 suites passando |
| **163** | TESTE | **Testes SupressorRuido (ID-14 ✅ sem cobertura)** — ID-14 marcado ✅ mas nenhuma suite cobre `SupressorRuido`; regressões em RNNoise 10ms @16kHz são invisíveis | Alta | Fácil | ❌ | 🟢 | N/A | Criar `tests/test_supressor_ruido.cpp` com tdd_ para padding, processamento in-place, fallback |
| **164** | TESTE | **GerenciadorEmbeddings stub não testado + sem ID no TODO** — `extrairEmbedding()` retorna float[512]=0.0f explicitamente; sem teste contratual mínimo; componente sem mapeamento de ID | Alta | Média | ❌ | 🟢 | N/A | `gerenciador_embeddings.cpp:9-10`. Criar testes contratuais; planejar implementação ONNX (relacionado a ID-139, VoxCeleb2) |
| **165** | TESTE | **Testes NormalizadorAudio AGC** — implementação AGC real (suavização exponencial, clamp ganho) existe; `calcularFatorGanho` possivelmente dead code; sem nenhum teste | Média | Fácil | ❌ | 🟢 | N/A | `normalizador_audio.cpp`. Criar `test_normalizador_audio.cpp`; verificar se `calcularFatorGanho` é chamado |
| **166** | TESTE | **Testes HotSwapModel + fix emTroca_ RAII** — implementação real com mutex/atomic sem testes; `emTroca_` pode ficar `true` permanentemente se `carregarModelo()` lançar (sem RAII guard) | Média | Média | ✅ | 🟢 | tests_hot_swap_model | Scope guard RAII reseta `emTroca_` no unwinding (exceção ou retorno); try/catch engole exceção→false. Suite com 8 testes (regressão do bug + serialização por mutex com 8 threads). Commit 1b6dfdb |
| **167** | TESTE | **Foundation::processarAudio pipeline end-to-end** — VAD→STT→diarização→emit nunca testado com mocks; `test_acceptance.cpp` contorna pipeline emitindo sinal diretamente | Alta | Alta | ❌ | 🟢 | N/A | Adicionar `atdd_` injetando amostras via `IAudioCaptura` mock e verificando `novaTranscricao` emitido após pipeline |

---

## 🆕 Achados Auditoria 2026-05-27 (IDs 168–205) — 4 agentes (security, architect, qa, code-reviewer)

> Revisão multi-agente do estado pós-correções 149/151/152/155/156/157/40/162/166/158-Fase1. IDs que referenciam "complementa ID-XX" indicam lacuna remanescente de fix já marcado ✅ (commit original mantido). Achados de cripto convergem para a raiz: **chave mestra em QSettings plaintext (ID-169)**.

### Segurança & LGPD

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **168** | SEGURANÇA | **`descriptografarTexto` fail-open** — `criptografia.cpp:129-160` não checa retorno de `EVP_DecryptInit/Update/SET_TAG`; falha de init retorna lixo como "plaintext" sem erro. Caminho de cifragem foi blindado mas o de decifragem não | CRÍTICA | Fácil | ✅ | 🟢 | tests_utils | Checa cada `EVP_*` + cleanup; `OPENSSL_cleanse` do plaintext em toda saída; `fromUtf8(data,len)`. 4 testes (tamper ciphertext/tag, blob inválido) + assertiva forte em ChaveDiferente. Commit fdc0f15 |
| **169** | SEGURANÇA | **Chave mestra do banco em QSettings plaintext** — `janela_principal.cpp:229-247`: `SK::kBackupChave` é chave aleatória gravada em `~/.config` em claro e usada como senha Argon2id da KEK; quem lê o config lê a senha → KEK/DEK de TODA a base médica neutralizadas | CRÍTICA | Alta | ✅ | 🟢 | tests_armazenamento_seguro | Keystore do SO via QtKeychain (ADR-0002, Opção A). Port `IArmazenamentoSeguro` + adapter + `ChaveMestra::resolver/doProcesso` (migração KEK-invariante, fail-secure). 4 call sites wired. 9 testes (migração + fail-secure). Commit be353b8 |
| **170** | SEGURANÇA | **HKDF sem salt + RAND_bytes não validado** — `criptografia.cpp:32-77`: `gerarChaveDerivada` faz HKDF sem salt → chave AES determinística por "senha"; `RAND_bytes` do IV (linha 82) sem checagem de retorno | CRÍTICA | Média | 🟡 parcial | 🟢 | tests_utils | **IV ✅** (commit 3466b2b): `RAND_bytes(IV)` checa `!=1` → fail-secure (evita nonce-reuse GCM). **PENDENTE**: HKDF sem salt (chave AES determinística por senha) + validar `EVP_KDF_derive`. Cuidado: mudar derivação muda KEK → migração KEK-invariante |
| **171** | LGPD | **Export deixa texto livre em claro** — `janela_principal.cpp:~997` grava `.txt/.md/.json/.pdf` fora do banco cifrado; `AnonimizadorLGPD` só remove PII estruturada (CPF/RG/tel), nome de paciente/diagnóstico/queixa permanecem | CRÍTICA | Média | ❌ | 🟢 | N/A | Tratar export como dado médico (cifrar saída ou confirmação explícita); regex ≠ desidentificação. **Complementa ID-145** |
| **172** | SEGURANÇA | **Banco novo abre com qualquer senha** — `gerenciador_banco.cpp:115-187`: `kek_check` só existe após 1ª escrita; qualquer senha "abre" um banco recém-criado e grava `kek_check` com ela; sem rejeição de KEK derivada de senha vazia | ALTA | Média | ❌ | 🟢 | N/A | Exigir marcador de inicialização/`kek_check` obrigatório; rejeitar senha vazia |
| **173** | SEGURANÇA | **WAL/-shm não zerado por secure_delete** — `gerenciador_banco.cpp:125-131`: páginas com PII cifrada residem no `-wal` após DELETE/VACUUM até checkpoint; `VACUUM` não cobre WAL | ALTA | Fácil | ❌ | 🟢 | N/A | `wal_checkpoint(TRUNCATE)` após `deletarSessao` (ou journal_mode=DELETE p/ dados sensíveis). **Complementa ID-152** |
| **174** | LGPD | **Coluna `falante` em claro** — `gerenciador_banco.cpp:267-287`: `salvarSegmento` grava `falante` TEXT sem cifra (pode conter nome real do médico decifrado de `identificarFalante`); `display_name` é cifrado em `alias_map` mas o `falante` de segmentos não | ALTA | Média | ❌ | 🟢 | N/A | Cifrar a coluna ou garantir só IDs sintéticos opacos (nunca nome real) |
| **175** | LGPD | **Embeddings biométricos sem zeroing** — `motor_diarizacao.cpp:24,79-135` (`embeddingMedico`/`falantes`) e `gerenciador_embeddings.cpp:64-66`: vetores biométricos (dado sensível) em heap; `reset()` faz `clear()` (não zera), `embeddingMedico` nunca apagado | ALTA | Média | ❌ | 🟢 | N/A | `OPENSSL_cleanse` dos embeddings em reset/dtor; usar `SecureBuffer`. **Complementa ID-146** |
| **176** | LGPD | **Áudio PCM do worker não zerado** — `foundation.cpp:232-249`: `audioParaProcessar` (PCM da consulta) copiado por valor pro lambda QtConcurrent e nunca zerado ao fim | ALTA | Fácil | ❌ | 🟢 | N/A | `OPENSSL_cleanse` da cópia ao final do worker, ou `SecureBuffer` móvel |
| **177** | SEGURANÇA | **SecureBuffer move não zera origem** — `secure_buffer.hpp:31-38`: move-ctor/assign usam `std::move` do vector sem zerar a origem; bytes sensíveis podem persistir na memória liberada | MÉDIA | Fácil | ❌ | 🟢 | N/A | Zerar explicitamente a origem pós-move antes de devolver ao alocador |
| **178** | SEGURANÇA | **Modelos sem pin de hash** — `gerenciador_modelos.cpp:206-216` + `model_checksum.cpp:52-65`: hashes esperados vazios, política "sem hash → aceita"; arquivo adulterado (MITM/CDN) é carregado e executado pelo ONNX runtime; checksum inválido pós-download não rejeita | MÉDIA | Média | ❌ | 🟢 | N/A | Embutir SHA-256 oficiais; recusar carregamento sem hash verificado (fail-secure) |
| **179** | SEGURANÇA | **`baixarModeloDeUrl` aceita URL arbitrária** — `gerenciador_modelos.cpp:506-546`: aceita `ftp://`/host qualquer, grava como modelo executado; só disclaimer textual | MÉDIA | Fácil | ❌ | 🟢 | N/A | Restringir a `https://` + allowlist de host; hash obrigatório pós-download |
| **180** | SEGURANÇA | **Cifragem de arquivo via QString corrompe binário** — `leitor_escritor_arquivos.cpp:163-189`: `criptografar/descriptografarArquivo` passam binário por `QString::fromUtf8/toUtf8`, corrompendo bytes não-UTF8 | MÉDIA | Fácil | ❌ | 🟢 | N/A | Operar em `QByteArray` puro; ou remover a API se não usada |
| **181** | LGPD | **CNS/Cartão Nacional de Saúde não anonimizado** — `anonimizador_lgpd.cpp`: sem regra para CNS (15 dígitos); identificador de saúde escapa da anonimização | ALTA | Fácil | ❌ | 🟢 | N/A | Adicionar regra regex CNS + teste de regressão |
| **182** | LGPD | **Consolidado PII residual em memória/logs (BAIXA)** — `sessionSeed`/base64 da KEK como `QString` não-zerada (`foundation.cpp:293-309`, `gerenciador_banco.cpp:166`); backup `remove()` sem secure-delete (`janela_principal.cpp:870-892`); `injetor_texto.cpp:100` restaura clipboard sem hint; `gerenciador_dicionario.cpp:91` loga nome de medicamento; `zeroarMapPII` COW pode não atingir cópias | BAIXA | Média | ❌ | 🟢 | N/A | Itens menores agrupados; zerar QString intermediárias, secure-delete no backup, hint na restauração, remover valor do log |

### Arquitetura & SOLID

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **183** | ARCH | **`IFoundation::comandos()` vaza concreto** — `IFoundation.hpp:51`/`foundation.hpp:62`: a porta retorna `ProcessadorComandos*` (concreto de Middleware) na assinatura da abstração; UI fica acoplada ao concreto (`janela_principal.cpp:527,534,541`) | CRÍTICA | Média | ❌ | 🟢 | N/A | Extrair `IProcessadorComandos` (port Foundation); `comandos()` retorna a interface |
| **184** | ARCH | **SetupWizard usa estáticos Backend** — `setup_wizard.cpp:122,296`: `CapturadorAudio::listaDispositivos()` e `GerenciadorModelos::listarModelosDisponiveis()` (estáticos concretos) furam a injeção por porta | ALTA | Média | ❌ | 🟢 | N/A | Expor listagens via porta (`IDownloadModelos`/novo `IAudioDevices`). **Lacuna do ID-155** |
| **185** | ARCH | **Composition root na UI + God object** — `janela_principal.cpp:181-251` (~1094 linhas) constrói Foundation/EngineRegistry/Banco/AliasLRU/formatadores e acumula UI+gravação+persistência+export+tema; `main.cpp` não injeta nada | ALTA | Alta | ❌ | 🟢 | N/A | Mover wiring p/ `AppBootstrap`/`main.cpp`; injetar `IFoundation`+deps; extrair colaboradores (Controlador Gravacao/Sessao/Export). **Engloba ID-158 Fase 2** |
| **186** | ARCH | **`processarAudio` método longo** — `foundation.cpp:214-292` (78 linhas) mistura conversão PCM→float, supressão, buffering 3s, gestão de `QFuture` e o pipeline inline | MÉDIA | Média | ❌ | 🟢 | N/A | Extrair `converterPCM`, gestão de buffer e corpo do `QtConcurrent::run`; manter orquestrador curto |
| **187** | ARCH | **Portas falíveis retornam `bool`** — `IRepositorioSessao`/`IMotorTranscricao`/`IDownloadModelos`/`IRepositorioSegmentos`: `bool` opaco contradiz `std::expected` decidido (ID-118); `std::expected` não aparece no repo | MÉDIA | Alta | ❌ | 🟢 | N/A | Migrar para `std::expected<T,E>` começando pela persistência. **Concretiza ID-118** |

### Qt6/C++ Runtime

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **188** | INFRA | **`avcodec_find_decoder` nullptr não checado** — `leitor_escritor_arquivos.cpp:61-62`: codec desconhecido retorna `nullptr`; `parameters_to_context`/`open2` a seguir = UB/crash | CRÍTICA | Fácil | ❌ | 🟢 | N/A | Checar `codec != nullptr` após linha 61; early-return com cleanup |
| **189** | QT | **DoctorLock calibra com capturador em uso** — `doctor_lock.cpp:83`/`foundation.cpp:303`: `iniciarCalibracao` chama `capturador_->iniciar()` que pode já estar em uso pela sessão; 2º `iniciar()` retorna false silencioso e `singleShot(5s,finalizar)` dispara sobre buffer vazio | CRÍTICA | Média | ❌ | 🟢 | N/A | DoctorLock verificar que nenhuma sessão está ativa; ou API de calibração que pausa o pipeline |
| **190** | INFRA | **`pimpl_->ativa` não-atômico (data race)** — `foundation.cpp:215-233`: `bool ativa` checado sem sync enquanto `pararSessao` o seta `false` de outro contexto → UB | CRÍTICA | Fácil | ❌ | 🟢 | N/A | `std::atomic<bool>`; ou garantir `pararSessao` só na main thread (assert + doc) |
| **191** | INFRA | **`swr_init` retorno não checado + leak** — `leitor_escritor_arquivos.cpp:81`: falha de init → `swr_convert` sobre contexto inválido (silêncio/crash); contextos não liberados em falha | ALTA | Fácil | ❌ | 🟢 | N/A | Checar `swr_init`; liberar `swr_ctx`/`codec_ctx`/`fmt_ctx` e retornar `{}` |
| **192** | QT | **MiniPainel leak** — `janela_principal.cpp:663-664`: `new MiniPainel()` sem parent, membro raw não-owning, dtor `= default` não deleta → leak ao reabrir | ALTA | Fácil | ❌ | 🟢 | N/A | `std::unique_ptr<MiniPainel>` ou `this` como parent |
| **193** | QT | **QFutureWatcher de hardware dangling** — `janela_principal.cpp:1061-1077`: `new QFutureWatcher` a cada 2s, lambda captura `this`; se janela destruída antes do `finished` → acesso pendurado | ALTA | Média | ❌ | 🟢 | N/A | `QPointer<JanelaPrincipal>` na captura, ou único watcher membro reusado quando `!isRunning()` |
| **194** | INFRA | **SupressorRuido descarta amostras de borda** — `supressor_ruido.cpp:43-54`: `buffer_sobra` (membro previsto) não é usado; amostras que não completam frame de 160 são ignoradas → distorção sistemática a cada chunk de 3s | ALTA | Média | ❌ | 🟢 | N/A | Guardar resto em `buffer_sobra` e pré-pender ao próximo frame. Relaciona ID-163 |
| **195** | QT | **CapturadorAudio singleShot dangling** — `capturador_audio.cpp:175-180`: `singleShot(1000,this,...)` em recuperação de `FatalError`; `this` pode ser destruído antes → chama `parar()/iniciar()` sobre objeto morto | MÉDIA | Fácil | ❌ | 🟢 | N/A | `QPointer` na captura + checar validade |
| **196** | PERF | **`QThread::msleep` trava main thread** — `gerenciador_modelos.cpp:383-388`: throttle de bandwidth com `msleep` dentro do slot `processarFimRequest` (main thread) congela a UI | MÉDIA | Média | ❌ | 🟢 | N/A | Mover throttle p/ worker thread ou `QTimer::singleShot` sem bloquear |

### Testes

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **197** | TESTE | **thread_pool sem teste de concorrência** — `thread_pool.cpp` (77 linhas, mutex/cv/futures/workers) sem nenhuma suite | CRÍTICA | Média | ❌ | 🟢 | N/A | N tarefas concorrentes executam 1x, sem deadlock no dtor, futures corretos sob TSan |
| **198** | TESTE | **GCM tamper ausente** — `criptografia.cpp`: nenhum teste flipa byte de ciphertext/tag VÁLIDO; `tdd_ChaveDiferente` usa `!=` (assertiva fraca) em vez de exigir falha de auth | CRÍTICA | Fácil | ✅ | 🟢 | tests_utils | Coberto junto com ID-168 (commit fdc0f15): tamper de ciphertext+tag, blob inválido, ChaveDiferente reforçado p/ `isEmpty()` |
| **199** | TESTE | **AnonimizadorLGPD 4/7 regras sem teste** — só CPF/email cobertos; RG, telefone, data, nome não testados | ALTA | Fácil | ❌ | 🟢 | N/A | 1 teste por regra com boundary (telefone c/s DDD e 9º dígito) |
| **200** | TESTE | **gerenciador_dicionario sem suite** — 93 linhas de correção de termos clínicos (erro muda diagnóstico) sem teste | ALTA | Fácil | ❌ | 🟢 | N/A | Substituição, no-op sem match, idempotência, case-handling |
| **201** | TESTE | **deletarSessao não verifica irrecuperabilidade** — testado só por "some da lista" + `secureDeleteAtivo()` (lê PRAGMA); ninguém verifica PII irrecuperável pós-VACUUM | ALTA | Média | ❌ | 🟢 | N/A | Varrer bytes do `.db` pós-delete e assertar ausência do ciphertext |
| **202** | TESTE | **gerenciador_modelos download e2e** — resume `.part`, throttle efetivo e rejeição por checksum inválido pós-download não exercitados | ALTA | Alta | ❌ | 🟢 | N/A | Fake `QNetworkReply`/file URL: verificar resume, throttle, e `downloadErro` em checksum divergente |
| **203** | TESTE | **formatador_pdf sem teste** — único formatador sem suite (export médico crítico) | ALTA | Fácil | ❌ | 🟢 | N/A | Gerar PDF, verificar header `%PDF`, não-vazio, título custom, segmentos vazios |
| **204** | TESTE | **gerenciador_prompts sem teste** — prompts por especialidade afetam acurácia do Whisper | ALTA | Fácil | ❌ | 🟢 | N/A | Por `Especialidade`: prompt não-vazio e estável; desconhecida → default determinístico |
| **205** | TESTE | **Consolidado gaps menores (MÉDIA/BAIXA)** — `painel_configuracoes` round-trip QSettings; `preview_audio` buffer/zeroing; `leitor_escritor` sanitização de path-traversal de saída; `motor_faster_whisper` concorrência sob TSan; smoke UI (`theme_manager`, `janela_ajuda`, `mini_painel`, `dialogo_sessao`) | MÉDIA | Média | ❌ | 🟢 | N/A | Suites pequenas por componente conforme prioridade |

---

## 🆕 Auditoria bigtech 2026-05-28 (IDs 206–251) — Cósimo/solo, 5 lentes (seg, LGPD, arch, QA, devops)

> Pipeline `/bigtech`: porte solo c/ Segurança+Compliance elevados (dado médico art.11 + biometria). 5 auditores read-only via workflow. Achados deduplicados entre lentes e contra IDs 143-205; `ref` aponta ID que o achado complementa/refina. Nada já tabelado foi reaberto.

### Segurança & Cripto

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **236** | SEG | **`RAND_bytes` não checado em material de chave** — `gerenciador_banco.cpp:191` (DEK), `:150` (salt Argon2id), `resolvedor_chave_mestra.cpp:18` (chave-mestra), `foundation.cpp:296-300` (session seed): falha silenciosa de entropia → DEK/salt/chave previsível protegendo TODA a base. Mais severo e distinto do IV do ID-170 | CRÍTICA | Fácil | ✅ | 🟢 | tests_banco/sessao | Checa `!=1` nos 4 sítios → fail-secure (aborta abertura/sessão; `gerarChaveNova` retorna vazio → resolver `unexpected`). Commit a7b4719. ref ID-170 (IV ainda pendente) |
| **237** | SEG | **`salvarSegmento` grava BLOB vazio como sucesso** — `gerenciador_banco.cpp:273-287` ignora retorno de `criptoDek_->criptografarTexto`; se a cifra falha (fail-secure → vazio) grava BLOB vazio e `q.exec()` retorna true → perda silenciosa de PII disfarçada de sucesso | ALTA | Fácil | ✅ | 🟢 | tests_banco | Check `isEmpty()` pós-cifra em **7 sítios**: segmento, DEK/título/nome-médico (salvarSessao), salvarAlias/atualizarAlias, kek_check, salvarAudioCriptografado, doctor_lock. Os 4 últimos achados na **verificação adversarial** (3 céticos). Commits a7b4719 + 3466b2b |
| **238** | SEG | **`descriptografarTexto` ambíguo vazio-vs-falha** — `criptografia.cpp:129-160` retorna `QString()` tanto p/ falha GCM quanto p/ plaintext vazio legítimo; consumidores usam `isEmpty()` como sinal de falha → tamper vira "texto vazio válido" e vazio legítimo vira "falha" | ALTA | Média | ❌ | 🟢 | N/A | Retornar `std::optional`/`std::expected`; separar round-trip de vazio do tamper. ref ID-168/187 |
| **212** | SEG | **Path traversal em `baixarModeloDeUrl`** — `gerenciador_modelos.cpp:527` concatena `nomeDestino` cru no caminho; `../` grava `.part` fora do dir de modelos (faceta do NOME, distinta da URL do ID-179) | ALTA | Fácil | ❌ | 🟢 | N/A | Allowlist `[A-Za-z0-9._-]`, rejeitar `..`/separadores, validar `canonicalPath` dentro do dir. ref ID-179 |
| **209** | SEG | **ReDoS na regex de nome do AnonimizadorLGPD** — `anonimizador_lgpd.cpp:23-24` usa grupo aninhado com quantificador `([A-Z][a-z]+\s*){2,}` (catastrophic backtracking); texto longo sem match trava a thread de anonimização | MÉDIA | Fácil | ❌ | 🟢 | N/A | Reescrever sem quantificador-de-grupo aninhado + limitar tamanho de entrada + teste adversarial. ref ID-199 |
| **215** | SEG | **`ModelChecksum::validar` fail-open** — `model_checksum.cpp:27-31` retorna true se `hashEsperado` vazio; combinado com `getHashEsperado` retornando "" p/ todos, nenhum modelo ONNX/GGML é verificado antes de carregar/executar | BAIXA | Média | ❌ | 🟢 | N/A | `validar()` fail-secure (hash vazio → recusa) + embutir SHA-256 oficiais. ref ID-178 |
| **213** | SEG | **Chave-mestra legada não zerada no resolvedor** — `resolvedor_chave_mestra.cpp:42,59,88`: no fail-secure por keyring indisponível, lê a chave do QSettings p/ `QString legado` e retorna sem `OPENSSL_cleanse` (só o caminho de migração faz `fill`) | BAIXA | Fácil | ❌ | 🟢 | N/A | Tratar material de chave em `QByteArray` + cleanse em TODOS os caminhos de saída. ref ID-182 |

### LGPD — técnica

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **216** | LGPD | **Coluna `titulo` da sessão em CLARO no SQLite** — `gerenciador_banco.cpp:65,204-206,240`: `titulo TEXT NOT NULL` gravado/lido sem cifra (enquanto `dek_enc`/`nome_medico_enc` são cifrados); título de consulta pode conter nome do paciente (art.11) exposto a quem ler o `.db` | CRÍTICA | Média | ✅ | 🟢 | tests_banco | (1) SQLite: coluna aditiva `titulo_enc BLOB` cifrada c/ KEK + `ALTER` idempotente + fallback legado. (2) **QSettings**: título também vazava em claro em `kSessaoUltimaDescricao` (achado adversarial) → removido, descrição derivada do banco. Commits a7b4719 + 3466b2b. ref ID-174 |
| **224** | LGPD | **`AnonimizadorLGPD` é pseudonimizador (nome enganoso)** — `anonimizador_lgpd.cpp:30-40` faz masking por regex (reversível), não anonimização irreversível (art.5 III); nome induz falsa conformidade e saída ainda é dado pessoal | ALTA | Fácil | ❌ | 🟢 | N/A | Renomear → `Pseudonimizador`/`MascaradorPII`; documentar que saída segue sob LGPD. ref ID-171 |
| **225** | LGPD | **Regra de nome só captura após cabeçalho** — `anonimizador_lgpd.cpp:22-24`: nome do paciente citado solto no corpo clínico (comum em fala) escapa do masking → vaza em export/log que confiam neste componente | ALTA | Média | ❌ | 🟢 | N/A | Documentar limite de cobertura; tratar export como dado de saúde (cifrar/confirmar), não confiar no regex. ref ID-171 |
| **226** | LGPD | **Embedding biométrico sem retenção/revogação** — `gerenciador_embeddings.cpp:28-67`/`motor_diarizacao.cpp`: template biométrico de voz (art.11/art.5 II) persistido cifrado sem prazo de expiração nem mecanismo de revogação/exclusão declarado (faceta processual, distinta do zeroing do ID-175) | ALTA | Média | ❌ | 🟢 | N/A | Declarar retenção + função de revogação/exclusão do template acionável pelo titular. ref ID-175 |
| **210** | LGPD | **Regras CPF/telefone sem âncora/cobertura** — `anonimizador_lgpd.cpp:11,17`: telefone sem `\b` e sem variante sem-hífen; CPF só 11 dígitos contíguos; ordem das regras pode mascarar parcial | MÉDIA | Fácil | ❌ | 🟢 | N/A | Ancorar, cobrir variantes, revisar ordem/ganância + testes de boundary. ref ID-181 |
| **211** | LGPD | **Log e `.db` world-readable (0644)** — `logger.cpp:35-43` e `janela_principal.cpp:241-244` criam arquivos com umask default; trilha de auditoria + metadados/timestamps do banco legíveis por outros usuários locais | MÉDIA | Trivial | ❌ | 🟢 | N/A | `QFile::setPermissions(ReadOwner\|WriteOwner)` no log, `.db`, `-wal`, `-shm` (como o dicionário já faz). ref T16 |
| **227** | LGPD | **Dicionário JSON em claro** — `gerenciador_dicionario.cpp:14-36`: `medicamentos.json`/`siglas.json` em `AppDataLocation` sem cifra; ID-39 previa JSON criptografado, não implementado | MÉDIA | Média | ❌ | 🟢 | N/A | Cifrar JSON com KEK ou marcar explicitamente que não podem conter PII. ref ID-39 |
| **214** | LGPD | **`qDebug` loga nome de medicamento** — `gerenciador_dicionario.cpp:91`: nome do medicamento (vinculável a paciente/prescrição) não é coberto pelas regras de anonimização → vaza p/ arquivo/journald | BAIXA | Trivial | ❌ | 🟢 | N/A | Logar só evento/contagem, não o valor. ref ID-182 |
| **228** | LGPD | **Coluna `data` (timestamp) em claro** — `gerenciador_banco.cpp:204-205,240`: isolado baixo risco, mas + agenda permite inferir vínculo paciente-consulta (metadado de saúde) | BAIXA | Média | ❌ | 🟢 | N/A | Avaliar cifrar ou aceitar como metadado técnico documentado no RIPD. ref ID-174 |

### LGPD — documental (Cláudio/CLO — exige validação jurídica)

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **217** | DOC | **RIPD/DPIA ausente** (LGPD art.38) — nenhuma avaliação de impacto para dado sensível de saúde (art.11) + biometria de voz (art.5 II), apesar de risco alto | CRÍTICA | Média | ❌ | 🟢 | N/A | Produzir RIPD/DPIA: categorias, finalidade, base legal, riscos, medidas téc/org; validar c/ DPO/jurídico |
| **218** | DOC | **Base legal art.11 não documentada** — coleta de voz/transcrição/embedding sem hipótese legal registrada (tutela da saúde art.11 II f, ou consentimento específico e destacado) | CRÍTICA | Média | ❌ | 🟢 | N/A | Mapear cada operação → base legal art.7/art.11 e registrar; validar c/ DPO/jurídico |
| **219** | DOC | **Sem consentimento/aviso de gravação ao paciente** — app grava voz + diarização biométrica + injeta em prontuário sem aviso/registro de ciência do titular | CRÍTICA | Média | ❌ | 🟢 | N/A | Definir aviso de gravação + captura de consentimento (quando for a base) com timestamp+versão; validar c/ DPO/jurídico |
| **220** | DOC | **README declara conformidade LGPD sem lastro** — `README.md:3,13` afirma "privacidade absoluta (LGPD)"; `CONTRACT.md` sem seção LGPD/saúde, sem política de privacidade | ALTA | Fácil | ❌ | 🟢 | N/A | Qualificar/remover a alegação OU produzir o lastro (RIPD, aviso, ROPA) antes de afirmar |
| **221** | DOC | **ROPA + Encarregado/DPO ausentes** (art.37/art.41) — sem registro de operações de tratamento nem identificação do Encarregado com canal de contato | ALTA | Média | ❌ | 🟢 | N/A | Criar ROPA e nomear/publicar o Encarregado |
| **222** | DOC | **Política de retenção/expurgo ausente** — conflito não resolvido entre minimização (art.16 LGPD) e dever de guarda de prontuário (CFM ~20 anos); sem expurgo automático | ALTA | Média | ❌ | 🟢 | N/A | Política de retenção por categoria conciliando CFM × art.16; implementar expurgo automatizado. ref ID-47 |
| **223** | DOC | **Direitos do titular + plano de breach ausentes** — sem procedimento p/ art.18 (acesso/correção/eliminação/portabilidade) nem runbook de incidente/notificação ANPD (art.48) | ALTA | Média | ❌ | 🟢 | N/A | Documentar pipeline de atendimento ao titular (prazos) + runbook de breach + notificação ANPD |

### Arquitetura & SOLID

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **229** | ARCH | **Foundation (core) instancia concretos Middleware** — `foundation.hpp:49-54`+`foundation.cpp:166-175`: `Impl` detém `unique_ptr` de VAD/Supressor/Sanitizador/Anonimizador/Comandos concretos e os cria em `inicializar()`; core acoplado a Middleware concreto sem porta (distinto do 183, que é só a assinatura de `comandos()`) | ALTA | Alta | ❌ | 🟢 | N/A | Criar portas Foundation p/ os estágios do pipeline (ou `IPipelineEstagio`) e injetar; concretos no composition root. ref ID-183/185 |
| **230** | ARCH | **`IAudioCaptura` deveria ser porta QObject (ADR-0001)** — contrato empurra sinais (`amostrasProntas`/`erro`) mas é interface pura + workaround `dynamic_cast<IQObjectAdapter*>` + `connect` por string em 3 call sites (`foundation.cpp:109`, `doctor_lock.cpp:22`, `janela_principal.cpp:511`) → perde checagem em compile-time, contradiz ADR-0001 | ALTA | Média | ❌ | 🟢 | N/A | Promover `IAudioCaptura` a porta QObject (+`.cpp` âncora); eliminar `IQObjectAdapter` e connects por string |
| **231** | ARCH | **`ICriptografia` trafega segredo como `QString` copiável** — `ICriptografia.hpp:17`: `setChaveMestre(const QString&)` + `descriptografarTexto→QString`; QString é COW e não-zerável → o contrato impede `OPENSSL_cleanse` e força resíduo de segredo/PII em heap | MÉDIA | Média | ❌ | 🟢 | N/A | Receber/retornar `SecureBuffer`/`QByteArray` movível zerável no contrato da porta. ref ID-182 |
| **232** | ARCH | **Acoplamento temporal em setters de wiring** — `foundation.hpp:65`: `setEngineFactory`/`setRepositorioSegmentos`/`setAliasCache` devem ser chamados ANTES de `inicializar()`; ordem errada cai no fallback `MotorWhisper` silenciosamente; nada no tipo impede | MÉDIA | Média | ❌ | 🟢 | N/A | Injetar por construtor/parâmetro de `inicializar()`, não por setter mutável; ou assert de pré-condição. ref ID-185/158-F2 |
| **243** | ARCH | **`ThreadPool` é dead code** — `thread_pool.{cpp,hpp}` sem nenhum call site em `src/`/`include/` (pipeline usa QtConcurrent); testar (ID-197) cobriria código que não roda em produção | MÉDIA | Média | ❌ | 🟢 | N/A | Decidir: remover (dead code) OU wire no pipeline; só então os testes do ID-197. ref ID-197 |
| **235** | ARCH | **`EngineRegistry` thread-safety por convenção** — `EngineRegistry.hpp:11`+`engine_registry.cpp:6`: `registrar()`/`criar()` sobre `entries_` sem sync, garantido só por comentário+`Q_ASSERT` (some em release); frágil se HotSwap/runtime (ID-136) registrar engine pós-boot | BAIXA | Média | ❌ | 🟢 | N/A | `entries_` imutável pós-build (`freeze()`/const) ou mutex; invariante como pré-condição forte |
| **234** | ARCH | **`IProcessadorComandos` (porta) ausente** — `ProcessadorComandos` forward-declarado como "classe sem interface — ID futuro" em 3 headers (Foundation port + concreto); marcador nunca virou ID rastreável | BAIXA | Média | ❌ | 🟢 | N/A | Abrir a porta `IProcessadorComandos`; remover forward-decls de concreto Middleware dos headers Foundation. ref ID-183 |
| **233** | ARCH | **`SecureBuffer` não controla realloc do `std::vector`** — `secure_buffer.hpp:51`: `limpar()` faz cleanse mas `resize()`/`insert()` do vector subjacente pode realocar e deixar cópia do buffer antigo NÃO zerada antes do free (faceta distinta do move do ID-177) | BAIXA | Média | ❌ | 🟢 | N/A | Alocador que zera no `deallocate` OU capacidade fixa proibindo realloc. ref ID-177 |

### Testes & QA

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **239** | TESTE | **Data race do ID-143 sem teste de regressão** — `test_motor_diarizacao.cpp` é single-thread; o `mutexFalantes_` (fix ID-143) não tem teste de concorrência → remoção futura do `lock_guard` passaria despercebida (regressão de UB) | ALTA | Média | ❌ | 🟢 | N/A | N threads em `identificarFalante`/`registrarMedico`/`reset` sob TSan; assertar ausência de corrupção. ref ID-143 |
| **240** | TESTE | **Formatadores sem teste de injection** — `formatador_markdown.cpp:27` escreve nome/texto crus sem escapar (links `[..](javascript:..)`, `![](http://..)` exfiltrando ao renderizar, HTML embutido); 5 formatadores sem teste adversarial | ALTA | Média | ❌ | 🟢 | N/A | Política de escaping (ou doc "saída não confiável") + testes adversariais (MD/HTML/control-chars). ref ID-203 |
| **241** | TESTE | **`FormatadorPDF` título não escapado (bug)** — `formatador_pdf.cpp:20`: nome/texto usam `toHtmlEscaped` mas o título é interpolado cru no `<h1>`; título com `<` quebra o markup do QTextDocument | MÉDIA | Trivial | ❌ | 🟢 | N/A | `titulo.toHtmlEscaped()` na linha 20 + teste com `<` no título. ref ID-203 |
| **244** | TESTE | **Ramos de erro do GerenciadorBanco não testados** — `carregarSessao` id inexistente (`:227`), DEK decifra vazio (`:230`), `salvarSegmento` sessaoId≤0 (`:271`), `deletarSessao` exec falho (`:257`); só happy path; bool opaco esconde causas | MÉDIA | Média | ❌ | 🟢 | N/A | Teste por ramo de `false`; concretizar `std::expected` (ID-187) p/ diferenciar causas. ref ID-187 |
| **242** | TESTE | **Teste de move do SecureBuffer não prova zeroing** — `test_utils.cpp:251` só verifica `tamanho()==0` da origem; não inspeciona bytes zerados nem wipe no dtor → falsa confiança de "move seguro" | MÉDIA | Fácil | ❌ | 🟢 | N/A | Estender p/ inspecionar buffer movido/destruído e provar zeroing + wipe no dtor. ref ID-177 |
| **251** | TESTE | **"ZERO Python no runtime" sem verificação** — mandato (ID-142) não tem teste automatizado; nada checa `ldd` do binário final p/ libpython/torch transitiva via ONNX | BAIXA | Fácil | ❌ | 🟢 | N/A | Teste/CI que roda `ldd` no binário instalado e falha se achar `libpython`/`torch`. ref ID-142 |

### Infra / Build / Supply-chain / CI (devops)

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Notas |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **206** | INFRA | **Build sem flags de hardening** — `CMakeLists.txt:22-25` + `scripts/build-fedora.sh:39`: faltam `_FORTIFY_SOURCE=3`, `-fstack-protector-strong`, `-fstack-clash-protection`, `-fcf-protection`, `-D_GLIBCXX_ASSERTIONS`, PIE (`-fPIE/-pie`), full RELRO (`-Wl,-z,relro,-z,now`); binário que processa PII de saúde sem mitigações de exploração | ALTA | Fácil | ❌ | 🟢 | N/A | Bloco de hardening em `CMAKE_CXX_FLAGS_RELEASE`+linker; alinhar `build-fedora.sh` |
| **207** | INFRA | **Sem CI/CD** — ausência de `.forgejo/workflows`/`.woodpecker.yml`: zero gates automatizados (build, ctest, ASan/UBSan/TSan, semgrep, gitleaks, trivy/grype) em push/PR; regressões de cripto/LGPD passam | ALTA | Média | ❌ | 🟢 | N/A | Pipeline com build+ctest+sanitizers+SAST+secret-scan+SCA como gate de merge. ref T02/T04/T05/T08/T12 |
| **245** | SEG | **Scan de CVE teatral** — `reports/cve_grype.txt`/`trivy_table.txt` contêm só "comando não encontrado"; trivy/grype/syft/cosign ausentes na máquina → T05/T12 dão falsa sensação de execução, nenhum scan real jamais rodou | ALTA | Média | ❌ | 🟢 | N/A | Instalar trivy/grype; scan real sobre deps FetchContent+RPMs; falhar build em CVE crítico; remover stubs enganosos. ref T05 |
| **208** | INFRA | **FetchContent sem pin de SHA** — `CMakeLists.txt`: whisper v1.7.2, ctranslate2 v4.7.2, qtkeychain 0.15.0, moodycamel v1.0.4 usam `GIT_TAG` móvel; tag pode ser reescrita upstream → build não-reprodutível + janela de supply-chain (anula ID-03 p/ deps) | MÉDIA | Trivial | ❌ | 🟢 | N/A | Pinar cada `GIT_TAG` ao commit SHA-1 completo (tag legível em comentário). ref ID-03 |
| **246** | SEG | **Sem SBOM nem assinatura de artefato** — nenhum syft/cyclonedx gera SBOM, nenhum cosign assina o binário/pacote → cadeia de deps não-auditável, integridade do distribuído não-verificável | MÉDIA | Média | ❌ | 🟢 | N/A | SBOM (syft/cyclonedx) anexo à release + assinar com cosign; verificar na instalação |
| **247** | INFRA | **`exemplo/dsnote-main` (70MB) versionado + conflito de licença** — código de terceiro completo (MPL-2.0, patches 9.7MB, simdjson 1.2MB) no repo; infla `.git` p/ 54MB num repo em `~/IDrive` (sync nuvem) e mistura MPL-2.0 com PolyForm Noncommercial do projeto | MÉDIA | Trivial | ❌ | 🟢 | N/A | `git rm --cached exemplo/dsnote-main` + `.gitignore` ou submodule/referência externa |
| **248** | INFRA | **Sem pre-commit hook** — `.pre-commit-config.yaml` ausente apesar de gitleaks/yamllint/cppcheck instalados; nada impede commit de secret/YAML inválido/regressão estática local | MÉDIA | Fácil | ❌ | 🟢 | N/A | `.pre-commit-config.yaml` com gitleaks+yamllint+cppcheck+clang-format. ref T08 |
| **249** | INFRA | **`Testing/Temporary/CTestCostData.txt` versionado** — artefato de build do CTest no repo (só `build/` está no `.gitignore`, `Testing/` não) → ruído + diffs espúrios | BAIXA | Trivial | ❌ | 🟢 | N/A | `git rm --cached` + `Testing/` no `.gitignore` |
| **250** | INFRA | **CPack sem generator definido** — `CMakeLists.txt:374`: `CPACK_GENERATOR` não definido (cai em TGZ/STGZ); app desktop Wayland sem caminho de distribuição reprodutível (AppImage/Flatpak/RPM) | BAIXA | Média | ❌ | 🟢 | N/A | Definir `CPACK_GENERATOR` (RPM Fedora + AppImage/Flatpak) ou manifest Flatpak com runtimes pinados |

---

## 🧪 Testes & Auditoria (legado, mantidos)

| ID | Grupo | Descrição Técnica | Prioridade | Dif | Status | Refazer | Modelos | Estado |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **T01** | TESTE | Testes Unitários: cobertura ≥70% (QtTest + GTest + LCOV) | Alta | Alta | ❌ | 🟢 | N/A | Pendente |
| **T02** | TESTE | Análise Estática: Clang-Tidy + CppCheck zero erros reais | Alta | Média | ❌ | 🟢 | N/A | |
| **T03** | TESTE | Fuzzing AFL++ parsers (JSON, sanitizador, comandos) | Média | Alta | ❌ | 🟢 | N/A | |
| **T04** | TESTE | ASan + UBSan zero leaks, zero UB | Alta | Alta | ❌ | 🟢 | N/A | |
| **T05** | TESTE | Trivy (sem CVEs críticos) | Média | Média | ❌ | 🟢 | N/A | |
| **T06** | TESTE | DBus FakeInput + SQLite Hurl | Média | Média | ❌ | 🟢 | N/A | |
| **T07** | TESTE | Radare2 (symbols, strings hardcoded) | Média | Média | ❌ | 🟢 | N/A | |
| **T08** | TESTE | Gitleaks (zero secrets git history) | Alta | Fácil | ❌ | 🟢 | N/A | |
| **T09** | TESTE | Nmap (zero portas abertas — 100% local) | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **T10** | TESTE | SQL Injection: prepared statements auditados | Alta | Média | ❌ | 🟢 | N/A | |
| **T11** | TESTE | Fuzzing DBus FakeInput | Média | Alta | ❌ | 🟢 | N/A | |
| **T12** | TESTE | CVEs dependências: Grype | Média | Média | ❌ | 🟢 | N/A | |
| **T13** | TESTE | Auditoria protocolo DBus (KWin/Wayland) | Alta | Média | ❌ | 🟢 | N/A | |
| **T14** | TESTE | Baseline performance RSS/CPU/GPU 30min | Média | Fácil | ❌ | 🟢 | N/A | |
| **T15** | TESTE | Property-Based Testing SanitizadorMedico | Alta | Média | ❌ | 🟢 | N/A | |
| **T16** | TESTE | Auditoria Permissões: arquivos cripto chmod 0600 | Baixa | Fácil | ❌ | 🟢 | N/A | |
| **T17** | TESTE | Visual/Screenshot Testing: Headless Wayland (Weston) | Média | Alta | ❌ | 🟢 | N/A | |
| **A01** | AUDIT | Descoberta e Modelagem: mapa classes/deps/camadas | Alta | Alta | ❌ | 🟢 | N/A | |
| **A02** | AUDIT | Auditoria arquitetura: Clean Arch/DIP/SRP | Alta | Alta | ❌ | 🟢 | N/A | |
| **A03** | AUDIT | UI/UX + A11y: contraste, teclado, tooltips | Média | Média | ❌ | 🟢 | N/A | |
| **A04** | AUDIT | QA C++: Rule 5/0, RAII, smart pointers | Alta | Alta | ❌ | 🟢 | N/A | |
| **A05** | AUDIT | Análise Estática + Dinâmica Clang-Tidy + Valgrind | Alta | Alta | ❌ | 🟢 | N/A | |
| **A06** | AUDIT | Cobertura de testes LCOV ≥70% módulo | Alta | Média | ❌ | 🟢 | N/A | |
| **A07** | AUDIT | Dependências/Acoplamento CA/CE/instabilidade | Média | Média | ❌ | 🟢 | N/A | |
| **A08** | AUDIT | Consistência .hpp vs .cpp sem stubs | Alta | Média | ❌ | 🟢 | N/A | |
| **A09** | AUDIT | Arquitetural Geral por camada (Front/Mid/End) | Alta | Alta | ❌ | 🟢 | N/A | |
| **A10** | AUDIT | Relatório Final de Auditoria consolidado | Alta | Alta | ❌ | 🟢 | N/A | |
| **A11** | AUDIT | Qt Signals/Slots: UniqueConnection + disconnect destructor | Alta | Média | ❌ | 🟢 | N/A | |
| **A12** | AUDIT | Qt5→Qt6 deprecated APIs zero | Alta | Média | ❌ | 🟢 | N/A | |
| **A13** | AUDIT | UI Layout & Responsividade: sem fixed sizes | Média | Média | ❌ | 🟢 | N/A | |
| **A14** | AUDIT | QObject Parent/Child Ownership | Alta | Média | ❌ | 🟢 | N/A | |
| **A15** | AUDIT | Null Pointer Safety: findChild/parent/qobject_cast | Alta | Média | ❌ | 🟢 | N/A | |
| **A16** | AUDIT | UI Thread Blocking: zero sleep/exec/SQL síncrono | Alta | Média | ❌ | 🟢 | N/A | |
| **A17** | AUDIT | String Type Consistency: QString padrão público | Média | Fácil | ❌ | 🟢 | N/A | |
| **A18** | AUDIT | Error Handling Modernization std::expected | Alta | Média | ❌ | 🟢 | N/A | Blocks ID-118 |
| **A19** | AUDIT | Follow-up 2026-04-23: 22 achados → IDs 119-129 | Alta | — | ✅ | 🔴 | N/A | Catalogado |

---

## 🧪 Inventário de Suites de Teste (Atualizado 2026-05-26)

Mapeamento entre testes em `tests/*.cpp` e IDs cobertos. **Total real: ~317 funções (157 tdd_/atdd_ + 160 teste* ainda com prefixo incorreto — ver ID-162).**

| Suite | Arquivo | IDs Cobertos | Testes |
|:---|:---|:---|:---|
| `tests_acceptance` | `test_acceptance.cpp` | 00 | 2 |
| `tests_infra` | `test_infra.cpp` | 01, 02, 03, 04 | 18 |
| `tests_backend` | `test_backend.cpp` | 08, 09 | 12 |
| `tests_banco` | `test_banco.cpp` | 07 | 10 |
| `tests_kdf` | `test_kdf.cpp` | 90 | 11 |
| `tests_utils` | `test_utils.cpp` | 05, 06 | — |
| `tests_middleware` | `test_middleware.cpp` | 36, 37, 38 | parcial |
| `tests_vad` | `test_processador_vad.cpp` | 12 | 15 |
| `tests_whisper` | `test_motor_whisper.cpp` | 08 | 11 |
| `tests_diarizacao` | `test_motor_diarizacao.cpp` | 10 | 27 |
| `tests_capturador_audio` | `test_capturador_audio.cpp` | 11 | 11 |
| `tests_alias_map` | `test_alias_map.cpp` | 16 | 10 |
| `tests_segmento` | `test_segmento_transcricao.cpp` | 15 | 2 |
| `tests_doctor_lock` | `test_doctor_lock_wiring.cpp` | 17, 18, 19 | 7 |
| `tests_whisper_context_pool` | `test_whisper_context_pool.cpp` | 110 | 8 |
| `tests_alias_map_lru_cache` | `test_alias_map_lru_cache.cpp` | 114 | 8 |
| `tests_frontend` | `test_frontend.cpp` | 20 | 23 |
| `tests_formatadores` | `test_formatador_markdown.cpp` + `_txt.cpp` | 56, 57 (JSON), 58 (SRT) | 2 tdd_ + ~57 teste* |
| `tests_engine_registry` | `test_engine_registry.cpp` | 130 | 8 |
| `tests_sessao` | `test_sessao.cpp` | 26, 27, 28, 29 | 9 |
| `tests_lista_falantes` | `test_lista_falantes.cpp` | 29 | 8 |
| `fuzz_leitor` | `fuzz_leitor.cpp` | T03 | ⚠️ harness pronto, não executado |

**IDs sem cobertura direta (candidatos a novos testes):** 13, 14 (sem testes — ver ID-163), 21-25, 31-35, 39-55, 59-89, 112-113, 115-117, 131-142, T01-T17 sistêmicos.
**Novos IDs de teste descobertos pela auditoria 2026-05-26:** 162-167.

---

## 📌 Prioridade sugerida (atualizada 2026-05-26 pós-auditoria)

### Fase 0 — Segurança Imediata (EXTREMA/CRÍTICA — antes de qualquer feature nova)
1. ~~**ID-143** Data race mutex~~ ✅ commit b563753
2. ~~**ID-144** Backup com chave de sessão real~~ ✅ commit HEAD
3. ~~**ID-145** Export LGPD compliance + audit log~~ ✅ commit HEAD
4. ~~**ID-146** Cifrar embedding biométrico~~ ✅ commit HEAD
5. ~~**ID-147** Criptografia fail-secure + zeroing chave AES~~ ✅ commit HEAD
6. ~~**ID-148** nome_medico fora do QSettings plaintext~~ ✅ commit HEAD

### Fase 1 — Multi-Engine STT (base funcional)
7. ~~**ID-130 Task 4**~~ ✅ commit 8f47b42
8. **ID-131** MotorFasterWhisper (mesmos modelos, 4× mais rápido)
9. **ID-135** Wizard recomendador de engine (coração da decisão "D")

### Fase 2 — Correções Arquiteturais (compliance SOLID)
10. **ID-153/154** HotSwapModel + JanelaPrincipal inclui concretos
11. **ID-150** Wire pipeline → salvarSegmento cifrado
12. **ID-162** Renomear 160 funções teste* (métricas corretas)

### Fase 3 — Fluxo Sessão + UI Completa
13. IDs 21-25, 31-32, 50-54 — ciclo sessão + UI
14. IDs 138-142 — pyannote C++ (diarização neural)

### Fase 4 — Testes + Auditoria
15. IDs 163-167 (testes SupressorRuido, GerenciadorEmbeddings, NormalizadorAudio, HotSwapModel, pipeline e2e)
16. T01-T17, A01-A18 — sistêmicos

**NÃO começar por:** IDs 70-73 (UI refinamento), 116-117 (cosméticos).

---

*Atualizado: 2026-05-28 por Opus 4.8 (1M) — auditoria bigtech (/bigtech, Cósimo solo+seg/compliance elevado), 5 lentes via workflow (seg/LGPD/arch/QA/devops), IDs 206–251 (deduplicados vs 143-205) | Anterior: Opus 4.7 2026-05-27 (IDs 168–205 + fechados 168/169/198) | Sonnet 4.6 2026-05-26 | Opus 4.7 2026-04-24 | Fonte única de verdade | Contrato: docs/CONTRACT.md §8.3*
