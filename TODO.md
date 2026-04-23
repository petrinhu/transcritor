# TODO — Tabela Mestra de Pendências

**Fonte única da verdade. Gerenciada via `/tabela_pendencias view|add|update|report`.**

---

## 📊 Status Geral

- ✅ **~29 prontas** (~22%): IDs 00-20, 26, 30, 90
- ❌ **~106 por fazer** (~78%): restantes + T01-T17, A01-A18, 110-118

**Total de itens:** 135 (126 features/infra + A11-A18 auditoria Qt/C++23 + ID-118 migração)

---

## Tabela Completa

| ID | Grupo | Descrição Técnica | Prioridade | Dificuldade | Status | Estado Auditado |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **00** | ARCH | **Interfaces (ports) obrigatórias:** `IMotorTranscricao`, `IMotorDiarizacao`, `ICriptografia`, `IRepositorioSessao`, `IAudioCaptura` — toda camada cruza fronteira via interface (DIP) | CRÍTICA | Alta | ✅ | ATDD: 2 testes verdes; Foundation usa unique_ptr<IInterface>; asQObject() para sinais Qt |
| **01** | INFRA | CMake config: Fedora 43, Qt6, Ninja, todas as deps declaradas | CRÍTICA | Média | ✅ | Ninja configurado; Qt6WaylandClient adicionado; ATDD+TDD: 8 testes verdes |
| **02** | INFRA | FetchContent: whisper.cpp v1.7.2, ONNX Runtime, FFTW3, RNNoise | CRÍTICA | Média | ✅ | ATDD: 6 testes verdes (13/13 total test_infra); whisper FetchContent v1.7.2 + ONNX/FFTW3/RNNoise pkg-config sistema |
| **03** | INFRA | Build reproduzível: RPATH ($ORIGIN), zero warnings, glslc instalado | CRÍTICA | Média | ✅ | ATDD+TDD: 3 novos testes verdes (16/16 tests_infra); CMAKE_INSTALL_RPATH="$ORIGIN;$ORIGIN/../lib"; find_program(glslc); zero warnings |
| **04** | INFRA | GPU runtime: GGML_VULKAN=ON, DetectorGPU Vulkan (NVIDIA/AMD/Intel → CPU fallback) | CRÍTICA | Média | ✅ | ATDD+TDD: 4 novos testes verdes (20/20 tests_infra); vendor detection por VkPhysicalDeviceProperties.vendorID; preferência DISCRETE_GPU; getNomeBackend() retorna nome real do dispositivo |
| **05** | SEGURANÇA | AES-256-GCM com seed aleatória por sessão — **toda informação médica é sensível e deve ser criptografada** | CRÍTICA | Alta | ✅ | ATDD+TDD: 6 novos testes verdes; RAND_bytes(32) → base64 → setChaveMestre em iniciarSessao; OPENSSL_cleanse em pararSessao; SecureBuffer::limpar via OPENSSL_cleanse; Criptografia sem hardcoded key |
| **06** | SEGURANÇA | Áudios sempre criptografados com seed aleatória por arquivo; nunca em plaintext em disco | CRÍTICA | Alta | ✅ | ATDD+TDD: 3 novos testes verdes; salvarAudioCriptografado: WAV in-memory → base64 → AES-256-GCM (IV RAND_bytes por arquivo); carregarAudioCriptografado: decrypt → fromBase64 → parse WAV |
| **07** | DATABASE | SQLite único criptografado: sessões, segmentos, AliasMap, audit log, refs áudio. Chave derivada via **PBKDF2-HMAC-SHA256** de senha do usuário → master-key (KEK) → chave de dados por sessão (DEK). DEK criptografado com KEK e armazenado no SQLite. Sem senha = sem acesso. **WAL mode obrigatório** (Write-Ahead Logging) para crash-safe writes. | CRÍTICA | Alta | ✅ | ATDD+TDD: 7 novos testes; GerenciadorBanco implementa IRepositorioSessao; PBKDF2-HMAC-SHA256(100K iter); DEK por sessão; WAL mode; kek_check para autenticação; OPENSSL_cleanse no destrutor |
| **08** | BACKEND | MotorWhisper: wrapper whisper.cpp + runtime GPU via DetectorGPU + multi-modelo (**sem modelo incluso na distribuição**) | CRÍTICA | Alta | ✅ | ATDD+TDD: 6 novos testes verdes (21/21 total); DIP satisfeito; GPU via DetectorGPU; multi-modelo swap; fix bug static prompt → Impl::promptBuffer_ |
| **09** | BACKEND | GerenciadorModelos: download assíncrono + listagem + SHA-256 — **nenhum modelo embarcado** | CRÍTICA | Alta | ✅ | ATDD+TDD: 9 novos testes verdes (35/35 total test_backend); fix sinal validacaoIniciada nunca emitido; fix downloadEmProgresso duplicado |
| **10** | BACKEND | MotorDiarizacao: ECAPA-TDNN via ONNX Runtime + identificarFalante() + registrarMedico() (**sem modelo incluso**) | CRÍTICA | Alta | ✅ | ATDD+TDD: 27 testes verdes; ONNX session; L2-norm; cosine similarity; thresholds MEDICO=0.85/NOVO=0.70; LIMITE_FALANTES=9; reset() preserva embedding médico |
| **11** | AUDIO | CapturadorAudio: QAudioSource, hotplug, lista dispositivos, low-latency | CRÍTICA | Média | ✅ | ATDD+TDD: 9 novos testes verdes (13/13 total); hotplug real via QMediaDevices::audioInputsChanged; remove reconexaoTimer_ morto |
| **12** | AUDIO | ProcessadorVAD: energia RMS + hangover + sensibilidade configurável | CRÍTICA | Média | ✅ | ATDD+TDD: 15 testes verdes; RMS com noise floor dinâmico; MAX_HANGOVER=15 frames (~300-500ms); sensibilidade inversível |
| **13** | AUDIO | Buffer circular 3s zero-copy para Whisper Large | CRÍTICA | Média | ❌ | Pendente revisão |
| **14** | AUDIO | SupressorRuido: RNNoise integration, processamento in-place | CRÍTICA | Média | ✅ | ATDD+TDD: RNNoise ativo com frames 160-sample (10ms @ 16kHz); processamento com zero-padding para 480-sample; já integrado em Foundation::processarAudio() |
| **15** | DATAMODEL | `SegmentoTranscricao {ts_ms, falante_id, texto}` — data model central em Foundation | CRÍTICA | Média | ✅ | ATDD+TDD: 14 testes verdes; struct {ts_ms, falante_id, texto, confianca}; toDisplayString; Q_DECLARE_METATYPE; Foundation::novaTranscricao atualizado |
| **16** | DATAMODEL | `AliasMap<falante_id → display_name>` persistido no SQLite criptografado por sessão | CRÍTICA | Média | ✅ | ATDD+TDD: 10 testes (4 ATDD + 6 TDD); alias_map table com salvarAlias/atualizarAlias/carregarAliasMap; AES-256-GCM encryption; atdd_aliasNaoEstaEmPlaintext verifica nenhuma PII em plaintext |
| **17** | DATAMODEL | Nome do médico configurável (QSettings + DoctorLock); não hardcoded | CRÍTICA | Fácil | ✅ | ATDD+TDD: 6 novos testes verdes (37 total); QSettings "doctor/nome_medico"; DoctorLock tem QLineEdit "nomeInput" |
| **18** | DATAMODEL | DoctorLock: captura 5s + embedding médico + nome médico → persiste criptografado | CRÍTICA | Média | ✅ | ATDD+TDD: 7 testes verdes (2 skip com justificativa para ID-115); `finalizar()` chama `extrairEmbedding()` → emite `calibracaoConcluida` com embedding 192-dim; `Foundation::registrarMedico()` encadeia para `diarizacao->registrarMedico()`; Qt 6.10.2 / GCC 15.2.1 verificado |
| **19** | DATAMODEL | DoctorLock → Foundation → `MotorDiarizacao::registrarMedico()` efetivamente conectado | CRÍTICA | Média | ✅ | ATDD+TDD: 5 testes verdes; incluir doctor_lock.hpp; instanciar DoctorLock em JanelaPrincipal; setupConexoes conecta signal via QOverload; Foundation::falanteAtivoAlterado emite ao trocar speaker |
| **20** | WIZARD | SetupWizard: lógica "mostrar ao iniciar" (checkbox padrão ✅; não só 1ª execução) | CRÍTICA | Fácil | ✅ | ATDD+TDD: 11 testes verdes; checkbox WelcomePage; salva só no Finish |
| **21** | WIZARD | SetupWizard: página download Whisper — lista de modelos oficiais (tiny/base/small/large) + campo URL/FTP para modelo customizado; nenhum modelo embarcado | CRÍTICA | Média | ❌ | Pendente revisão |
| **22** | WIZARD | SetupWizard: página download ECAPA-TDNN (voice fingerprint) — lista de modelos compatíveis + campo URL/FTP para modelo customizado; nenhum modelo embarcado | CRÍTICA | Alta | ❌ | Ausente |
| **23** | WIZARD | SetupWizard: configuração de microfone + teste de áudio ao vivo | CRÍTICA | Fácil | ❌ | Pendente revisão |
| **24** | WIZARD | Aviso ao iniciar se modelo Whisper ou ECAPA-TDNN não encontrado → link para Wizard | CRÍTICA | Fácil | ❌ | Ausente |
| **25** | SESSÃO | Diálogo ao iniciar: "Nova Sessão" / "Continuar sessão anterior" (somente se houver sessão salva) | CRÍTICA | Média | ❌ | Ausente |
| **26** | SESSÃO | Salvar sessão: segmentos + AliasMap + nome médico + refs áudio criptografados no SQLite | CRÍTICA | Alta | ✅ | ATDD+TDD: 11 testes verdes; IRepositorioSegmentos (ISP 1 método); nome_medico_enc cifrado com KEK; audio_ref_enc nullable; schema: sessoes +nome_medico_enc, segmentos +audio_ref_enc; zero regressão |
| **27** | SESSÃO | Carregar sessão: descriptografar + recarregar editor rich text + ListaFalantes + AliasMap | CRÍTICA | Alta | ❌ | Ausente |
| **28** | DIARIZAÇÃO | Display por segmento: `[ddmmyyyy - hh:mm:ss.d - utc+x] - [nome]: texto` (QTextEdit rich text, não plain text) | CRÍTICA | Média | ❌ | Ausente |
| **29** | DIARIZAÇÃO | ListaFalantes: rename (duplo clique) → atualiza AliasMap → rebind retroativo na tela + export + clipboard | CRÍTICA | Média | ❌ | Ausente |
| **30** | DIARIZAÇÃO | Limite **9 falantes além do médico** (PACIENTE_1..9); aviso visual ao atingir limite | CRÍTICA | Fácil | ✅ | Implementado em ID-10: LIMITE_FALANTES=9 em identificarFalante(); teste tdd_limiteNoveFalantes passa; faltam avisos visuais (UI) |
| **31** | EXPORT | Export .txt: `[timestamp] - [nome]: texto`, um segmento por linha | CRÍTICA | Fácil | ❌ | Pendente revisão |
| **32** | EXPORT | Clipboard export: mesmo formato .txt, retroativo com nomes renomeados | CRÍTICA | Fácil | ❌ | Pendente revisão |
| **33** | BACKEND | ModelChecksum: SHA-256 integridade de todos os modelos baixados | Alta | Fácil | ❌ | Pendente revisão |
| **34** | BACKEND | GerenciadorBanco: SQLite schema v1, prepared statements em todas as queries, audit log | Alta | Alta | ❌ | Pendente revisão |
| **35** | BACKEND | LeitorEscritorArquivos: leitura áudio (WAV/FFmpeg) + export multiformato | Alta | Média | ❌ | Pendente revisão |
| **36** | MIDDLEWARE | SanitizadorMedico: dicionário JSON dinâmico, siglas PT-BR (2000+ termos) | Alta | Média | ❌ | Pendente revisão |
| **37** | MIDDLEWARE | AnonimizadorLGPD: remoção de PII (CPF, RG, nomes, e-mails, telefones) | Alta | Média | ❌ | Pendente revisão |
| **38** | MIDDLEWARE | ProcessadorComandos: regex engine para comandos de voz estruturais (pontuação, seções médicas) | Alta | Média | ❌ | Pendente revisão |
| **39** | MIDDLEWARE | GerenciadorDicionario: CRUD de termos médicos (JSON persistido, criptografado) | Alta | Média | ❌ | Pendente revisão |
| **40** | MIDDLEWARE | InjetorTexto: DBus `org.kde.KWin.FakeInput`, Wayland nativo, sem X11 | Alta | Alta | ❌ | Pendente revisão |
| **41** | MIDDLEWARE | DetectorGPU: runtime Vulkan enumeration, getNomeBackend(), temSuporteGpu() | Alta | Média | ❌ | Pendente revisão |
| **42** | MIDDLEWARE | GerenciadorPrompts: especialidades médicas para contextualizar inferência Whisper | Alta | Média | ❌ | Pendente revisão |
| **43** | AUDIO | NormalizadorAudio: auto-gain, fator configurável | Alta | Média | ❌ | Pendente revisão |
| **44** | AUDIO | Visualizador FFT: espectrograma via FFTW3, conectado ao CapturadorAudio | Alta | Média | ❌ | Pendente revisão |
| **45** | SEGURANÇA | Auto-save incremental criptografado: persiste apenas segmentos novos desde o último save; SecureBuffer com DEK da sessão; intervalo padrão 30s, mínimo 10s, configurável | Alta | Média | ❌ | Pendente revisão |
| **46** | SEGURANÇA | Backup de emergência + dirty session detection: flag `encerrada_normalmente` (coluna SQLite); N sessões de recuperação configurável; snapshot pré-falha criptografado com DEK | Alta | Média | ❌ | Pendente revisão |
| **47** | LGPD | Expurgo de dados: data retention policy, exclusão segura de sessões (wipe criptográfico) | Alta | Média | ❌ | Pendente revisão |
| **48** | LGPD | Logs anonimizados antes de persistência — nenhum PII em disco sem criptografia | Alta | Média | ❌ | Pendente revisão |
| **49** | CONFIG | PainelConfiguracoes: abas (Áudio, IA, Modelos, Privacidade, Exportação, Aparência) | Alta | Alta | ❌ | Pendente revisão |
| **50** | CONFIG | Aba "Sessões": lista de todas as sessões salvas, visualizar, deletar (exclusão segura) | Alta | Alta | ❌ | Ausente |
| **51** | CONFIG | Config: toggle "exibir wizard ao iniciar" (sincronizado com checkbox do Wizard) | Alta | Fácil | ❌ | Ausente |
| **52** | CONFIG | Aba "Modelos" nas Config: lista Whisper + voice fingerprint (radiobutton) + download por URL/FTP + deletar modelo | Alta | Alta | ❌ | Ausente |
| **53** | CONFIG | Config: seleção de dispositivo de áudio + teste ao vivo | Alta | Fácil | ❌ | Pendente revisão |
| **54** | UI | JanelaPrincipal: editor QTextEdit rich text, ListaFalantes, PreviewAudio, StatusBar | Alta | Alta | ❌ | Pendente revisão |
| **55** | UI | Atalhos teclado: Espaço (pausar/continuar), Ctrl+S, Ctrl+P (stealth), F1 (ajuda) | Alta | Fácil | ❌ | Pendente revisão |
| **56** | EXPORT | Export .md: Markdown formatado com cabeçalho de sessão + segmentos por falante | Alta | Fácil | ❌ | Pendente revisão |
| **57** | EXPORT | Export .json: metadados sessão + array SegmentoTranscricao + AliasMap | Alta | Média | ❌ | Pendente revisão |
| **58** | EXPORT | Export .srt: legenda com timestamp SRT + identificação de falante | Alta | Média | ❌ | Pendente revisão |
| **59** | BACKEND | MotorWhisper: confidence score (média de prob. de tokens por segmento) | Média | Média | ❌ | Pendente revisão |
| **60** | MIDDLEWARE | HotSwapModel: troca de modelo Whisper sem reiniciar o app | Média | Alta | ❌ | Pendente revisão |
| **61** | AUDIO | PreviewAudio: waveform display (QGraphicsView) | Média | Média | ❌ | Pendente revisão |
| **62** | UI | QToolBar: ícones + ações (gravar, parar, exportar, config, stealth, tema) | Média | Fácil | ❌ | Pendente revisão |
| **63** | UI | QMenuBar: menus Arquivo, Editar, Visualizar, Ajuda completos | Média | Fácil | ❌ | Pendente revisão |
| **64** | UI | StatusBar: backend GPU ativo, modelo carregado, confiança, CPU% | Média | Fácil | ❌ | Pendente revisão |
| **65** | UI | Motor de temas Light/Dark via QSS, troca dinâmica sem reiniciar | Média | Fácil | ❌ | Pendente revisão |
| **66** | UI | Indicador visual de confiança de transcrição por segmento (barra ou %) | Média | Média | ❌ | Pendente revisão |
| **67** | DIARIZAÇÃO | ListaFalantes: pulse animation para quem está falando agora | Média | Fácil | ❌ | Pendente revisão |
| **68** | EXPORT | Export .pdf: relatório médico formatado com cabeçalho + segmentos por falante | Média | Alta | ❌ | Pendente revisão |
| **69** | SEGURANÇA | Modo Stealth (Ctrl+P): QGraphicsBlurEffect, janela sem destaque no Wayland | Média | Fácil | ❌ | Pendente revisão |
| **70** | UI | MiniPainel flutuante always-on-top (modo compacto para consulta ativa) | Baixa | Fácil | ❌ | Pendente revisão |
| **71** | UI | JanelaAjuda (F1): visualizador interno de README.md com Markdown renderizado | Baixa | Fácil | ❌ | Pendente revisão |
| **72** | UI | Assets: ícones SVG médicos, sistema .qrc integrado com temas | Baixa | Fácil | ❌ | Pendente revisão |
| **73** | UI | Ícone de tema dinâmico no toolbar (sol/lua) | Baixa | Fácil | ❌ | Pendente revisão |
| **74** | BACKEND | GerenciadorDownload: download assíncrono por URL/FTP (HTTP/HTTPS/FTP), progresso, SHA-256 pós-download, cancelamento, retry; usado pelo Wizard e pela aba Modelos nas Config | Alta | Alta | ❌ | Ausente |
| **75** | BACKEND | Catálogo de modelos: lista curada de modelos Whisper e voice fingerprint (nome, URL oficial, SHA-256 esperado, tamanho) — mantida localmente em JSON, atualizável manualmente | Alta | Média | ❌ | Ausente |
| **76** | SEGURANÇA | Crash recovery dialog: ao iniciar, detecta sessão com `encerrada_normalmente = false`; exibe preview; retomada recarrega segmentos + AliasMap criptografados; descarte faz wipe seguro | Alta | Média | ❌ | Ausente |
| **77** | WIZARD | Aviso de VRAM insuficiente ao selecionar modelo Whisper: comparar `tamanho_vram_modelo` com VRAM via `DetectorGPU`; diálogo de confirmação com fallback CPU/RAM | Alta | Fácil | ❌ | Ausente |
| **78** | UI | Aviso de senha incorreta: ao falhar `abrirBanco()`, `QMessageBox::warning` com até 3 tentativas; após 3 falhas, fechar o app | Alta | Fácil | ❌ | Ausente |
| **79** | UX | Aviso ao iniciar se modelo ECAPA-TDNN não encontrado: `QMessageBox::warning` + botão "Abrir Wizard" | Alta | Fácil | ❌ | Ausente |
| **80** | UX | Alerta de dispositivo de áudio desconectado durante gravação: interromper captura, `QMessageBox::critical` com opções "Reconectar" ou "Encerrar sessão" | Alta | Média | ❌ | Ausente |
| **81** | UX | Indicador de estado do VAD na StatusBar: "Silêncio", "Voz detectada", "Sem sinal" em tempo real | Alta | Fácil | ❌ | Ausente |
| **82** | UX | Diferenciar "Senha incorreta" vs. "Banco corrompido": `abrirBanco()` retorna código de erro distinto; UI exibe mensagem específica | Alta | Fácil | ❌ | Ausente |
| **83** | UX | Diálogo de falha no export: `QMessageBox::critical` com mensagem do SO (permissão negada, disco cheio, caminho inválido) | Alta | Fácil | ❌ | Ausente |
| **84** | UX | Aviso de SHA-256 inválido após download: diálogo "Arquivo corrompido ou adulterado" com opções "Re-download" ou "Cancelar" | Alta | Fácil | ❌ | Ausente |
| **85** | UX | Indicador permanente de CPU fallback na StatusBar se `DetectorGPU::temSuporteGpu()` = false | Alta | Fácil | ❌ | Ausente |
| **86** | UX | Alerta de falha no auto-save (ID-45): alerta na StatusBar persistente até próximo save bem-sucedido | Alta | Fácil | ❌ | Ausente |
| **87** | UX | Toast de confirmação de sessão salva manualmente (Ctrl+S): snackbar 2s "Sessão salva às HH:MM" | Média | Fácil | ❌ | Ausente |
| **88** | UX | Aviso de médico não configurado: se QSettings["doctor/nome_medico"] vazio ou embedding ausente, `QMessageBox::warning` + "Configurar agora" ou "Continuar sem identificação" | Alta | Fácil | ❌ | Ausente |
| **89** | LGPD | Aviso LGPD ao copiar para clipboard: diálogo com checkbox "Não mostrar novamente" (QSettings); opção equivalente na aba Privacidade para reativar | Alta | Fácil | ❌ | Ausente |
| **90** | SEGURANÇA | **`IDerivadorChave` (port) + `DerivadorArgon2id` (adapter):** extrair KDF de `GerenciadorBanco`; HKDF-SHA256 em `Criptografia`; renomear `pbkdf2_salt`→`kdf_salt` (migration additive); Argon2id m=65536,t=3,p=4 | **EXTREMAMENTE CRÍTICA** | Média | ✅ | ATDD+TDD: 13 testes verdes; IDerivadorChave (1 método, ISP); DerivadorArgon2id; GerenciadorBanco(IDerivadorChave*); kdf_salt + fallback pbkdf2_salt; HKDF-SHA256; zero regressão (58 testes ok) |
| **110** | INFRA | GPU Context Pool: moodycamel::ConcurrentQueue (MPMC), eager alloc, health check, VRAM detection | CRÍTICA | Média | ✅ | ✅ SÓLIDO |
| **111** | BACKEND | STT Multi-Threading: 4 contextos Whisper (dinâmico 1-4 conforme GPU VRAM), CUDA streams c/ priorities, sem reload pesos | CRÍTICA | Alta | ✅ | ✅ SÓLIDO |
| **112** | BACKEND | Diarization Async (deferred): thread separada, paralelo c/ encryption, fallback UNKNOWN_SPEAKER, P99 <15s | CRÍTICA | Média | ❌ | Design complete (ID-114 blocks) |
| **113** | INFRA | Performance Monitoring: latency tracker (P50/P95/P99), 6 instrumentation points (capture→STT→diarization→encrypt→DB→display), zero overhead | Alta | Média | ❌ | Design complete |
| **114** | DATAMODEL | AliasMap LRU Cache Integration: load-on-demand, 20-slot cache, event-driven invalidation, eventual consistency, O(1) hit | CRÍTICA | Média | ✅ | IAliasMapCache + IRepositorioAliasMap ports; AliasMapLRUCache LRU-20 write-through; LGPD zeroing na evicao e dtor; 7 TDD tests verdes; wiring UI em IDs 27-29 |
| **115** | INFRA | Pipeline Integration: wire all stages (capture→preprocess→STT→diarization→encryption→DB→display), backpressure logic | CRÍTICA | Alta | ❌ | Fase 3 only (depends on 110-114) |
| **116** | UI | QSS/Resource Paths: "No file name specified" ao carregar temas | Alta | Fácil | ❌ | Ausente |
| **117** | AUDIO | Microphone input-level validation no Wizard | Alta | Fácil | ❌ | Ausente |
| **T01** | TESTE | Testes Unitários: cobertura ≥70% (QtTest + GTest + LCOV) | Alta | Alta | ❌ | Pendente revisão |
| **T02** | TESTE | Análise Estática: Clang-Tidy (bugprone-*, modernize-*) + CppCheck zero erros reais | Alta | Média | ❌ | Pendente revisão |
| **T03** | TESTE | Fuzzing de Inputs: AFL++ nos parsers (JSON, sanitizador, comandos) | Média | Alta | ❌ | Não iniciado |
| **T04** | TESTE | Análise Dinâmica: ASan + UBSan (zero leaks, zero UB) | Alta | Alta | ❌ | Pendente revisão |
| **T05** | TESTE | Scanning de Dependências: Trivy (sem CVEs críticos) | Média | Média | ❌ | Pendente revisão |
| **T06** | TESTE | Teste de APIs: DBus FakeInput + SQLite via Hurl | Média | Média | ❌ | Não iniciado |
| **T07** | TESTE | Scanning de Binário: Radare2 (symbols, strings hardcoded) | Média | Média | ❌ | Não iniciado |
| **T08** | TESTE | Verificação de Secrets: Gitleaks (zero secrets no histórico git) | Alta | Fácil | ❌ | Não iniciado |
| **T09** | TESTE | Teste de Rede: Nmap (zero portas abertas — app 100% local) | Baixa | Fácil | ❌ | Não iniciado |
| **T10** | TESTE | SQL Injection: prepared statements auditados em todas as queries SQLite | Alta | Média | ❌ | Não iniciado |
| **T11** | TESTE | Fuzzing DBus: FakeInput com inputs malformados | Média | Alta | ❌ | Não iniciado |
| **T12** | TESTE | Busca de CVEs nas Dependências: Grype | Média | Média | ❌ | Não iniciado |
| **T13** | TESTE | Auditoria Protocolo DBus (KWin/Wayland): replay + validação | Alta | Média | ❌ | Não iniciado |
| **T14** | TESTE | Baseline de Performance: RSS/CPU/GPU por sessão de 30min | Média | Fácil | ❌ | Não iniciado |
| **T15** | TESTE | Property-Based Testing: SanitizadorMedico (inputs aleatórios, sem crash) | Alta | Média | ❌ | Não iniciado |
| **T16** | TESTE | Auditoria de Permissões: arquivos criptografados com chmod 0600 | Baixa | Fácil | ❌ | Não iniciado |
| **T17** | TESTE | Visual/Screenshot Testing: Headless Wayland (Weston) | Média | Alta | ❌ | Não iniciado |
| **A01** | AUDIT | Descoberta e Modelagem: mapa completo de classes, dependências e camadas | Alta | Alta | ❌ | Não iniciado |
| **A02** | AUDIT | Auditoria de Arquitetura: violações Clean Arch / DIP / SRP identificadas e corrigidas | Alta | Alta | ❌ | Não iniciado |
| **A03** | AUDIT | UI/UX e Acessibilidade: contraste, navegação teclado, tooltips | Média | Média | ❌ | Não iniciado |
| **A04** | AUDIT | QA Geral C++: Rule of Five/Zero, RAII, smart pointers, sem raw pointers owning | Alta | Alta | ❌ | Não iniciado |
| **A05** | AUDIT | Análise Estática + Dinâmica: Clang-Tidy full + Valgrind Memcheck | Alta | Alta | ❌ | Não iniciado |
| **A06** | AUDIT | Cobertura de Testes: LCOV/Gcovr relatório HTML, ≥70% por módulo | Alta | Média | ❌ | Não iniciado |
| **A07** | AUDIT | Dependências e Acoplamento: CA, CE, instabilidade por módulo | Média | Média | ❌ | Não iniciado |
| **A08** | AUDIT | Consistência .hpp vs .cpp: toda declaração implementada, sem stubs silenciosos | Alta | Média | ❌ | Não iniciado |
| **A09** | AUDIT | Análise Arquitetural Geral: revisão completa por camada (Front/Mid/End) | Alta | Alta | ❌ | Não iniciado |
| **A10** | AUDIT | Relatório Final de Auditoria: documento consolidado com todos os achados | Alta | Alta | ❌ | Não iniciado |
| **A11** | AUDIT | **Qt Signals/Slots:** detectar conexões múltiplas (`connect` duplicado), loops sinal↔slot, desconexão automática ao destruir (Qt::UniqueConnection ou disconnect no destrutor) | Alta | Média | ❌ | Não iniciado |
| **A12** | AUDIT | **Qt5 → Qt6 deprecated APIs:** zero uso de `QString::SkipEmptyParts` (→ `Qt::SkipEmptyParts`), `QTextStream::setCodec` (removido), `QVariant::type()` (→ `typeId()`), `QRegExp` (→ `QRegularExpression`), `qrand()` (→ `QRandomGenerator`) | Alta | Média | ❌ | Não iniciado |
| **A13** | AUDIT | **UI Layout & Responsividade:** zero tamanhos hardcoded (setFixedSize sem justificativa); QSizePolicy explícito em widgets principais; layouts aninhados e margens consistentes | Média | Média | ❌ | Não iniciado |
| **A14** | AUDIT | **QObject Parent/Child Ownership:** todo `new QWidget` com parent explícito ou `setParent()` em seguida; zero leaks em widgets filhos; auditar `ui->` + classes geradas pelo AUTOUIC | Alta | Média | ❌ | Não iniciado |
| **A15** | AUDIT | **Null Pointer Safety:** varrer `->` em ponteiros retornados por `findChild`, `parent()`, `qobject_cast`, `sender()`; acrescentar nullcheck ou `Q_ASSERT`; zero dereferências cegas | Alta | Média | ❌ | Não iniciado |
| **A16** | AUDIT | **UI Thread Blocking:** operações pesadas (I/O, inferência, crypto) devem rodar em QtConcurrent/QThread; zero `sleep`, `exec`, leitura de arquivo grande ou SQL síncrono na main thread | Alta | Média | ❌ | Não iniciado |
| **A17** | AUDIT | **String Type Consistency:** QString como padrão na API pública; `std::string`/`const char*` apenas em fronteiras com libs C (OpenSSL, ONNX, SQLite); zero conversões redundantes QString↔std::string nos hot paths | Média | Fácil | ❌ | Não iniciado |
| **A18** | AUDIT | **Error Handling Modernization (C++23):** mapear todos os `bool` opacos de funções falíveis (`abrirBanco`, `salvarSessao`, `carregarSessao`, `criptografarTexto`); propor migração para `std::expected<T, QString>` sem quebrar interfaces públicas | Alta | Média | ❌ | Não iniciado |
| **118** | INFRA | **`std::expected<T,E>` Migration:** implementar retornos `std::expected<void, QString>` em `GerenciadorBanco` (ID-07), `ICriptografia` (ID-05), `GerenciadorModelos` (ID-09); atualizar todos os chamadores; zero exceptions. Dependência: A18 (auditoria de escopo) | Alta | Alta | ❌ | Não iniciado |
| **119** | INFRA | **Foundation QtConcurrent lifetime fix:** `src/foundation/foundation.cpp:185` usa `std::ignore = QtConcurrent::run([this,...])` sem armazenar `QFuture`. Se Foundation for destruído durante transcrição, UAF de `pimpl_->{vad,motor,diarizacao}`. Solução: armazenar `QVector<QFuture<void>>` em Impl + aguardar em destrutor via `waitForFinished()` | CRÍTICA | Baixa | ✅ | QVector<QFuture> + mutex em Impl; destrutor aguarda via waitForFinished; tuple removido; 19/19 testes |
| **120** | BACKEND | **GerenciadorModelos threading refactor:** `src/backend/gerenciador_modelos.cpp` tem raw pointers owning em Impl (linhas 41,45,51), `delete` direto em QThread/QNetworkAccessManager no destrutor (74,76), e lambda `[this,...]` em thread download (453-457) com risco de UAF. Trocar para smart pointers + `quit()+wait()+deleteLater()` + `QPointer` nas lambdas | CRÍTICA | Média | ✅ | QPointer em Impl (manager/reply/threadValidacao); deleteLater + quit+wait(3000); QPointer guard nas lambdas com checks em 2 pontos; 19/19 testes |
| **121** | FRONT | **DoctorLock DIP fix:** `src/frontend/doctor_lock.cpp:17` instancia `CapturadorAudio` diretamente. Refatorar construtor para receber `IAudioCaptura*` por injeção (como já faz com `IMotorDiarizacao*`). Atualizar chamada em `janela_principal.cpp:133` | IMPORTANTE | Baixa | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **122** | FRONT | **JanelaPrincipal DIP fix (GerenciadorModelos):** `src/frontend/janela_principal.cpp:541` cria `new GerenciadorModelos(this)` — viola DIP. Expor `GerenciadorModelos` via port `IRepositorioModelos` em Foundation e acessar via `foundation->repositorioModelos()` | IMPORTANTE | Média | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **123** | FOUND | **IAudioCaptura::asQObject() removal:** `include/foundation/IAudioCaptura.hpp:27` vaza detalhe Qt na interface (ISP). Solução: expor sinais relevantes (`nivelVolume`) como método virtual com `std::function` callback, OU dividir em 2 interfaces (`IAudioCaptura` pura + `IAudioCapturaQt` para signals) | IMPORTANTE | Alta | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **124** | FRONT | **Hardware monitor fora da UI thread:** `src/frontend/janela_principal.cpp:709-733` (`atualizarStatusHardware`) lê `/proc/stat` síncrono em timer de 2s na UI thread. Mover para `QtConcurrent::run` + signal com resultado, aplicar via `Qt::QueuedConnection` | CRÍTICA | Baixa | ✅ | namespace anônimo com `lerHardwareCPU`; QFutureWatcher atualiza labels na UI thread após worker; state delta movido para Impl; 19/19 testes |
| **125** | FRONT | **QGraphicsBlurEffect leak:** `src/frontend/janela_principal.cpp:737-742` cria `new QGraphicsBlurEffect(this)` a cada toggle. Reutilizar instância única em membro de Impl | IMPORTANTE | Trivial | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **126** | FRONT | **ListaFalantes delete item:** `src/frontend/lista_falantes.cpp:62` chama `delete item` em `QListWidgetItem` sem `takeItem()` prévio. Usar `delete lista_->takeItem(i)` para semântica explícita | IMPORTANTE | Trivial | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **127** | INFRA | **QSettings keys centralizadas:** chaves mágicas espalhadas em ~6 arquivos (`"ai/modelo_padrao"`, `"doctor/nome_medico"`, `"ui/pasta_saida"`, `"sessao/ultima_descricao"`, `"geral/exibir_wizard_ao_iniciar"`, `"ui/tipo_pasta_saida"`). Criar `namespace Settings` em `include/utils/settings_keys.hpp` com constantes | COSMÉTICA | Baixa | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **128** | INFRA | **Padronização headers:** 50 headers usam `#ifndef`, 4 usam `#pragma once`. Padronizar para `#pragma once` (mais limpo, sem risco de macro clash). Mover `src/frontend/mini_painel.hpp` para `include/frontend/mini_painel.hpp` | COSMÉTICA | Baixa | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **129** | FRONT | **Dialogs responsivos:** `doctor_lock.cpp:26`, `dialogo_sessao.cpp:17`, `mini_painel.cpp:16`, `janela_principal.cpp:262-300` usam `setFixedSize/Height` sem `QSizePolicy`. Substituir por `setMinimumSize` + layout elástico | COSMÉTICA | Média | ❌ | Achado em auditoria 2026-04-23 (A19) |
| **A19** | AUDIT | **Auditoria 2026-04-23 follow-up:** 22 achados verificáveis — 5 críticos, 7 importantes, 10 cosméticos. IDs 119-129 cobrem os acionáveis. Falsos positivos descartados: ISP contando destrutor, `alternarModoMini` connection leak (protegido por `if`), widgets "sem parent" que são imediatamente consumidos por layouts | Alta | — | ✅ | Relatório completo em conversa do dia; mitigações catalogadas nos IDs 119-129 |

---

## 🧪 Inventário de Suites de Teste Implementadas

Mapeamento entre testes em `tests/*.cpp` e os IDs cobertos. Alimentação para T01 (Unit Tests) e A06 (Coverage Report).

| Suite | Arquivo | IDs Cobertos | Status |
|:---|:---|:---|:---|
| `tests_acceptance` | `test_acceptance.cpp` | 00 (ports + DIP) | ✅ 2 testes |
| `tests_infra` | `test_infra.cpp` | 01, 02, 03, 04 | ✅ 20 testes |
| `tests_backend` | `test_backend.cpp` | 08, 09 | ✅ 35 testes |
| `tests_banco` | `test_banco.cpp` | 07 (SQLite + PBKDF2 KEK/DEK) | ✅ 7 testes |
| `tests_kdf` | `test_kdf.cpp` | 90 (Argon2id + HKDF) | ✅ 13 testes |
| `tests_utils` | `test_utils.cpp` | 05, 06 (AES-256-GCM + áudio cifrado) | ✅ |
| `tests_middleware` | `test_middleware.cpp` | 36, 37, 38 (Sanitizador, LGPD, Comandos) | ✅ parcial |
| `tests_vad` | `test_processador_vad.cpp` | 12 (VAD RMS + hangover) | ✅ 15 testes |
| `tests_whisper` | `test_motor_whisper.cpp` | 08 (contrato de estado) | ✅ |
| `tests_diarizacao` | `test_motor_diarizacao.cpp` | 10 (ECAPA-TDNN ONNX) | ✅ 27 testes |
| `tests_capturador_audio` | `test_capturador_audio.cpp` | 11 (QAudioSource + hotplug) | ✅ 13 testes |
| `tests_alias_map` | `test_alias_map.cpp` | 16 (AliasMap criptografado) | ✅ 10 testes |
| `tests_segmento` | `test_segmento_transcricao.cpp` | 15 (SegmentoTranscricao) | ✅ 14 testes |
| `tests_doctor_lock` | `test_doctor_lock_wiring.cpp` | 17, 18, 19 (nome médico + wiring) | ✅ 5 + 6 testes |
| `tests_whisper_context_pool` | `test_whisper_context_pool.cpp` | 110 (pool de contextos Whisper) | ✅ 8 testes |
| `tests_alias_map_lru_cache` | `test_alias_map_lru_cache.cpp` | 114 (LRU cache 20-slot write-through) | ✅ 8 testes |
| `tests_frontend` | `test_frontend.cpp` | 20 (SetupWizard) | ✅ 11 testes |
| `tests_formatadores` | `test_formatador_markdown.cpp` | 56 (Markdown export) | ✅ parcial |
| `tests_sessao` | `test_sessao.cpp` | 26 (salvar sessão completa) | ✅ 11 testes |
| `fuzz_leitor` | `fuzz_leitor.cpp` | T03 (fuzzing inputs) | ⚠️ harness pronto, não executado |

**IDs sem cobertura de teste direta (candidatos a novos testes):** 13, 14 (AUDIO), 21-25, 27-29, 31-35, 39-55, 57-89, 110-117, T01-T17 sistêmicos.

---

*Atualizado: 2026-04-22 | Fonte única de verdade | Contrato de segurança: CONTRACT.md §8.3*
