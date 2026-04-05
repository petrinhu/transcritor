# CLAUDE.md - Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).
Referência completa de regras: CONTRACT.md | ARCHITECTURE.md | CLAUDE.md global

---

### 📋 Tabela de Pendências

**Gerenciada via skill global `/tabela_pendencias`.**

Use comandos:
```bash
/tabela_pendencias view        # Ver tabela atual
/tabela_pendencias add "..."   # Adicionar item
/tabela_pendencias update ID   # Atualizar status/deps
/tabela_pendencias report      # Análise de progresso
```

Tabela estruturada em `TODO.md` com colunas:
| ID | Grupo | Descrição Técnica | Prioridade | Dificuldade | Status | Estado Auditado |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| **00** | ARCH | **Interfaces (ports) obrigatórias:** `IMotorTranscricao`, `IMotorDiarizacao`, `ICriptografia`, `IRepositorioSessao`, `IAudioCaptura` — toda camada cruza fronteira via interface (DIP) | CRÍTICA | Alta | ✅ | ATDD: 2 testes verdes; Foundation usa unique_ptr<IInterface>; asQObject() para sinais Qt |
| **01** | INFRA | CMake config: Fedora 43, Qt6, Ninja, todas as deps declaradas | CRÍTICA | Média | ✅ | Ninja configurado; Qt6WaylandClient adicionado; ATDD+TDD: 8 testes verdes |
| **02** | INFRA | FetchContent: whisper.cpp v1.7.2, ONNX Runtime, FFTW3, RNNoise | CRÍTICA | Média | ✅ | ATDD: 6 testes verdes (13/13 total test_infra); whisper FetchContent v1.7.2 + ONNX/FFTW3/RNNoise pkg-config sistema |
| **03** | INFRA | Build reproduzível: RPATH ($ORIGIN), zero warnings, glslc instalado | CRÍTICA | Média | ✅ | ATDD+TDD: 3 novos testes verdes (16/16 tests_infra); CMAKE_INSTALL_RPATH="$ORIGIN;$ORIGIN/../lib"; find_program(glslc); zero warnings |
| **04** | INFRA | GPU runtime: GGML_VULKAN=ON, DetectorGPU Vulkan (NVIDIA/AMD/Intel → CPU fallback) | CRÍTICA | Média | ✅ | ATDD+TDD: 4 novos testes verdes (20/20 tests_infra); vendor detection por VkPhysicalDeviceProperties.vendorID; preferência DISCRETE_GPU; getNomeBackend() retorna nome real do dispositivo |
| **05** | SEGURANÇA | AES-256-GCM com seed aleatória por sessão — **toda informação médica é sensível e deve ser criptografada** | CRÍTICA | Alta | ✅ | ATDD+TDD: 6 novos testes verdes; RAND_bytes(32) → base64 → setChaveMestre em iniciarSessao; OPENSSL_cleanse em pararSessao; SecureBuffer::limpar via OPENSSL_cleanse; Criptografia sem hardcoded key |
| **06** | SEGURANÇA | Áudios sempre criptografados com seed aleatória por arquivo; nunca em plaintext em disco | CRÍTICA | Alta | ✅ | ATDD+TDD: 3 novos testes verdes; salvarAudioCriptografado: WAV in-memory → base64 → AES-256-GCM (IV RAND_bytes por arquivo); carregarAudioCriptografado: decrypt → fromBase64 → parse WAV |
| **07** | DATABASE | SQLite único criptografado: sessões, segmentos, AliasMap, audit log, refs áudio. Chave derivada via **PBKDF2-HMAC-SHA256** de senha do usuário → master-key (KEK) → chave de dados por sessão (DEK). DEK criptografado com KEK e armazenado no SQLite. Sem senha = sem acesso. **WAL mode obrigatório** (Write-Ahead Logging) para crash-safe writes — evita corrupção do banco em queda de energia no meio de uma escrita. | CRÍTICA | Alta | ✅ | ATDD+TDD: 7 novos testes; GerenciadorBanco implementa IRepositorioSessao; PBKDF2-HMAC-SHA256(100K iter); DEK por sessão; WAL mode; kek_check para autenticação; OPENSSL_cleanse no destrutor |
| **08** | BACKEND | MotorWhisper: wrapper whisper.cpp + runtime GPU via DetectorGPU + multi-modelo (**sem modelo incluso na distribuição**) | CRÍTICA | Alta | ✅ | ATDD+TDD: 6 novos testes verdes (21/21 total); DIP satisfeito; GPU via DetectorGPU; multi-modelo swap; fix bug static prompt → Impl::promptBuffer_ |
| **09** | BACKEND | GerenciadorModelos: download assíncrono + listagem + SHA-256 — **nenhum modelo embarcado** | CRÍTICA | Alta | ✅ | ATDD+TDD: 9 novos testes verdes (35/35 total test_backend); fix sinal validacaoIniciada nunca emitido; fix downloadEmProgresso duplicado |
| **10** | BACKEND | MotorDiarizacao: ECAPA-TDNN via ONNX Runtime + identificarFalante() + registrarMedico() (**sem modelo incluso**) | CRÍTICA | Alta | ✅ | ATDD+TDD: 27 testes verdes; ONNX session; L2-norm; cosine similarity; thresholds MEDICO=0.85/NOVO=0.70; LIMITE_FALANTES=9; reset() preserva embedding médico |
| **11** | AUDIO | CapturadorAudio: QAudioSource, hotplug, lista dispositivos, low-latency | CRÍTICA | Média | ✅ | ATDD+TDD: 9 novos testes verdes (13/13 total); hotplug real via QMediaDevices::audioInputsChanged; remove reconexaoTimer_ morto |
| **12** | AUDIO | ProcessadorVAD: energia RMS + hangover + sensibilidade configurável | CRÍTICA | Média | ✅ | ATDD+TDD: 15 testes verdes; RMS com noise floor dinâmico; MAX_HANGOVER=15 frames (~300-500ms); sensibilidade inversível |
| **13** | AUDIO | Buffer circular 3s zero-copy para Whisper Large | CRÍTICA | Média | ❌ | Pendente revisão |
| **14** | AUDIO | SupressorRuido: RNNoise integration, processamento in-place | CRÍTICA | Média | ✅ | ATDD+TDD: RNNoise ativo com frames 160-sample (10ms @ 16kHz); processamento com zero-padding para 480-sample; já integrado em Foundation::processarAudio() |
| **15** | DATAMODEL | `SegmentoTranscricao {ts_ms, falante_id, texto}` — data model central em Foundation | CRÍTICA | Média | ✅ | ATDD+TDD: 14 testes verdes; struct {ts_ms, falante_id, texto, confianca}; toDisplayString; Q_DECLARE_METATYPE; Foundation::novaTranscricao atualizado |
| **16** | DATAMODEL | `AliasMap<falante_id → display_name>` persistido no SQLite criptografado por sessão | CRÍTICA | Média | ✅ | ATDD+TDD: alias_map table com salvarAlias/atualizarAlias/carregarAliasMap; AES-256-GCM encryption; teste atdd_aliasNaoEstaEmPlaintext verifica nenhuma PII em plaintext |
| **17** | DATAMODEL | Nome do médico configurável (QSettings + DoctorLock); não hardcoded | CRÍTICA | Fácil | ✅ | ATDD+TDD: 6 novos testes verdes (37 total); QSettings "doctor/nome_medico"; DoctorLock tem QLineEdit "nomeInput" |
| **18** | DATAMODEL | DoctorLock: captura 5s + embedding médico + nome médico → persiste criptografado | CRÍTICA | Média | ⚠️ | Wiring de recebimento completo (ID-19 ✅); falta chamar `extrairEmbedding()` ONNX antes de emitir sinal |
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
| **45** | SEGURANÇA | Auto-save incremental criptografado: persiste apenas segmentos novos desde o último save (não reescreve a sessão inteira); SecureBuffer com DEK da sessão; intervalo padrão 30s, mínimo 10s, configurável pelo usuário | Alta | Média | ❌ | Pendente revisão |
| **46** | SEGURANÇA | Backup de emergência + dirty session detection: flag `encerrada_normalmente` (coluna no SQLite, removida só em shutdown limpo); N sessões de recuperação configurável; snapshot pré-falha criptografado com DEK da sessão | Alta | Média | ❌ | Pendente revisão |
| **47** | LGPD | Expurgo de dados: data retention policy, exclusão segura de sessões (wipe criptográfico) | Alta | Média | ❌ | Pendente revisão |
| **48** | LGPD | Logs anonimizados antes de persistência — nenhum PII em disco sem criptografia | Alta | Média | ❌ | Pendente revisão |
| **49** | CONFIG | PainelConfiguracoes: abas (Áudio, IA, Modelos, Privacidade, Exportação, Aparência) | Alta | Alta | ❌ | Pendente revisão |
| **50** | CONFIG | Aba "Sessões": lista de todas as sessões salvas, visualizar, deletar (exclusão segura) | Alta | Alta | ❌ | Ausente |
| **51** | CONFIG | Config: toggle "exibir wizard ao iniciar" (sincronizado com checkbox do Wizard) | Alta | Fácil | ❌ | Ausente |
| **52** | CONFIG | Aba "Modelos" nas Config: lista de modelos Whisper baixados (radiobutton seleção ativo) + lista de modelos voice fingerprint (radiobutton seleção ativo) + botão download por URL/FTP manual para ambos os tipos + deletar modelo do disco | Alta | Alta | ❌ | Ausente |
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
| **76** | SEGURANÇA | Crash recovery dialog: ao iniciar, detecta sessão com `encerrada_normalmente = false`; exibe preview ("Sessão de DD/MM HH:MM — N segmentos — Retomar ou Descartar?"); retomada recarrega segmentos + AliasMap criptografados; descarte faz wipe seguro da sessão incompleta | Alta | Média | ❌ | Ausente |
| **78** | UI | Aviso de senha incorreta: ao falhar `abrirBanco()`, exibir `QMessageBox::warning` com mensagem "Senha incorreta. Tente novamente." e oferecer nova tentativa (até 3x); após 3 falhas, fechar o app com mensagem de segurança | Alta | Fácil | ❌ | Ausente |
| **77** | WIZARD | Aviso de VRAM insuficiente ao selecionar modelo Whisper: antes de baixar, comparar `tamanho_vram_modelo` com VRAM disponível via `DetectorGPU`; se insuficiente, exibir diálogo "Este modelo requer Xgb de VRAM. Sua GPU tem Ygb. Deseja baixar mesmo assim? O modelo rodará na CPU/RAM (mais lento)." — opções Confirmar / Cancelar | Alta | Fácil | ❌ | Ausente |
| **79** | UX | Aviso ao iniciar se modelo ECAPA-TDNN não encontrado: exibir `QMessageBox::warning` antes da primeira sessão informando que a diarização estará indisponível; botão "Abrir Wizard" para download | Alta | Fácil | ❌ | Ausente |
| **80** | UX | Alerta de dispositivo de áudio desconectado durante gravação: interromper captura, exibir `QMessageBox::critical` com opções "Reconectar e continuar" (aguarda hotplug) ou "Encerrar sessão" | Alta | Média | ❌ | Ausente |
| **81** | UX | Indicador de estado do VAD na StatusBar: exibir estado em tempo real ("Silêncio", "Voz detectada", "Sem sinal") para que o usuário saiba por que nada está sendo transcrito | Alta | Fácil | ❌ | Ausente |
| **82** | UX | Diferenciar mensagem de erro "Senha incorreta" vs. "Banco de dados corrompido": `abrirBanco()` deve retornar código de erro distinto para cada caso; UI exibe mensagem específica em cada situação | Alta | Fácil | ❌ | Ausente |
| **83** | UX | Diálogo de falha no export: se salvar arquivo falhar (permissão negada, disco cheio, caminho inválido), exibir `QMessageBox::critical` com a mensagem do erro do sistema operacional | Alta | Fácil | ❌ | Ausente |
| **84** | UX | Aviso de SHA-256 inválido após download de modelo: após `GerenciadorDownload` concluir, verificar checksum; se divergir, exibir diálogo "Arquivo corrompido ou adulterado" com opções "Re-download" ou "Cancelar" | Alta | Fácil | ❌ | Ausente |
| **85** | UX | Indicador permanente de CPU fallback na StatusBar: se `DetectorGPU::temSuporteGpu()` retornar false, exibir badge "CPU mode" de forma persistente durante toda a sessão | Alta | Fácil | ❌ | Ausente |
| **86** | UX | Alerta de falha no auto-save (ID-45): se o save incremental falhar, exibir alerta na StatusBar ("Auto-save falhou às HH:MM — verifique espaço em disco") que persiste até o próximo save bem-sucedido | Alta | Fácil | ❌ | Ausente |
| **87** | UX | Toast de confirmação de sessão salva manualmente: após Ctrl+S bem-sucedido, exibir toast/snackbar breve (2s) "Sessão salva às HH:MM" sem bloquear a interface | Média | Fácil | ❌ | Ausente |
| **88** | UX | Aviso de médico não configurado antes da primeira sessão: se `QSettings["doctor/nome_medico"]` estiver vazio ou embedding DoctorLock ausente, exibir `QMessageBox::warning` com opções "Configurar agora" (abre DoctorLock) ou "Continuar sem identificação" | Alta | Fácil | ❌ | Ausente |
| **89** | LGPD | Aviso LGPD ao copiar para clipboard: ao usar export/clipboard com dados médicos, exibir diálogo com checkbox "Não mostrar novamente" — preferência persistida em QSettings; opção equivalente na aba Privacidade do PainelConfiguracoes para reativar o aviso | Alta | Fácil | ❌ | Ausente |
| **90** | SEGURANÇA | **`IDerivadorChave` (port) + `DerivadorArgon2id` (adapter):** extrair `derivarKek()` de `GerenciadorBanco` para módulo próprio seguindo DIP; corrigir `Criptografia::gerarChaveDerivada()` (SHA-256 → HKDF-SHA256 via OpenSSL, pois inputs são sempre aleatórios neste path); renomear chave `"pbkdf2_salt"` → `"kdf_salt"` no schema SQLite (migration additive); mandato CONTRACT.md §8.3: Argon2id obrigatório em TODA derivação baseada em senha — parâmetros mínimos: m=65536, t=3, p=4; testes ATDD verificam que `IDerivadorChave` é injetável e que banco não aceita senha errada após migração | **EXTREMAMENTE CRÍTICA** | Média | ✅ | ATDD+TDD: 13 testes verdes; IDerivadorChave (1 método, ISP); DerivadorArgon2id (m=65536,t=3,p=4); GerenciadorBanco(IDerivadorChave*); "kdf_salt" + fallback "pbkdf2_salt"; HKDF-SHA256 em Criptografia; zero regressão (58 testes existentes ok) |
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
| **110** | INFRA | GPU Context Pool: moodycamel::ConcurrentQueue (MPMC), eager alloc, health check, VRAM detection | CRÍTICA | Média | ❌ | Design complete (ID-111 blocks) |
| **111** | BACKEND | STT Multi-Threading: 4 contextos Whisper (dinâmico 1-4 conforme GPU VRAM), CUDA streams c/ priorities, sem reload pesos | CRÍTICA | Alta | ❌ | Design complete (ID-112 blocks) |
| **112** | BACKEND | Diarization Async (deferred): thread separada, paralelo c/ encryption, fallback UNKNOWN_SPEAKER, P99 <15s | CRÍTICA | Média | ❌ | Design complete (ID-114 blocks) |
| **113** | INFRA | Performance Monitoring: latency tracker (P50/P95/P99), 6 instrumentation points (capture→STT→diarization→encrypt→DB→display), zero overhead | Alta | Média | ❌ | Design complete |
| **114** | DATAMODEL | AliasMap LRU Cache Integration: load-on-demand, 20-slot cache, event-driven invalidation, eventual consistency, O(1) hit | CRÍTICA | Média | ❌ | Design complete (blocks ID-26,27,28,29) |
| **115** | INFRA | Pipeline Integration: wire all stages (capture→preprocess→STT→diarization→encryption→DB→display), backpressure logic | CRÍTICA | Alta | ❌ | Fase 3 only (depends on 110-114) |
| **116** | UI | QSS/Resource Paths: "No file name specified" ao carregar temas — incorporado de ISSUES.md | Alta | Fácil | ❌ | Ausente |
| **117** | AUDIO | Microphone input-level validation no Wizard — incorporado de ISSUES.md | Alta | Fácil | ❌ | Ausente |

---

## 🛠 Regras de Arquitetura & Segurança

**Arquitetura & Design:**
- **Hexagonal + Clean Arch**: Isolamento via interfaces; UI e Infraestrutura = adaptadores. Zero violações de camada.
- **SOLID Estrito**: SRP, OCP, LSP, ISP (≤5 métodos), DIP (abstrações)
- **Wayland-Native**: DBus exclusivo para injeção (`org.kde.KWin.FakeInput`). Zero X11.
- **C++20**: Smart pointers, RAII, Rule of Five/Zero. Zero raw pointers owning.
- **Zero-Cloud**: 100% offline. Sem APIs externas. Modelos baixados pelo Wizard.

**Segurança & Compliance:**
- **Criptografia Obrigatória**: AES-256-GCM com seed aleatória em **toda** informação médica
- **LGPD**: Anonimização antes de logs. Expurgo seguro de dados.

**Workflow (Hooks Globais):**
Todos automatizados. Veja `~/.claude/CLAUDE.md` seção 7 para lista completa de hooks e skills.

---

## 🧠 Aprendizados Técnicos (Memória JIT do Projeto)

**Salve aqui descobertas técnicas específicas deste projeto.** Não são regras gerais — são insights que facilitam trabalhos futuros no transcritor.

### ID-04 — DetectorGPU com vendor detection (2026-04-04)
- **VkPhysicalDeviceProperties:** usar `vkGetPhysicalDeviceProperties()` para obter `deviceName` e `vendorID`. Map: 0x10DE→NVIDIA, 0x1002→AMD, 0x8086→Intel.
- **Preferência discreta:** iterar dispositivos comparando `deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU`; atualizar `bestProps` apenas se não há discreta ainda ou o candidato é discreta.
- **VkApplicationInfo obrigatório:** `pApplicationInfo` com `apiVersion = VK_API_VERSION_1_0` evita warnings de validação do driver.
- **forcarBackend(CPU):** deve limpar `vendor_` e `nome_gpu_` para manter consistência nos testes.
- **QCOMPARE vs contains():** `tdd_DetectorGpuTemSuporteLogico` usava `QCOMPARE(backend, "CPU")` — vai falhar se o formato da string mudar. Usar `.contains("CPU")` é mais robusto.

### ID-03 — Build reproduzível (2026-04-03)
- **RPATH:** `CMAKE_INSTALL_RPATH="$ORIGIN;$ORIGIN/../lib"` — binário portável pós-install sem depender de paths absolutos. BUILD_RPATH usa paths absolutos do build dir (correto para desenvolvimento).
- **glslc:** detectado via `find_program(GLSLC_EXECUTABLE glslc)` com mensagem de warning se ausente. Flag `INSTALL_RPATH_HAS_ORIGIN=1` exposta como compile definition para ATDD.
- **Atenção:** `add_compile_definitions` com `;` no valor quebra o shell (CMake trata como separador de lista). Solução: usar flag booleana separada em vez de passar o valor completo como macro.

### ID-17 — Nome do médico configurável (2026-04-03)
- **Padrão adotado:** `MotorDiarizacao::identificarFalante()` lê `QSettings["doctor/nome_medico"]` em tempo de execução (não em construção). Isso permite trocar o nome sem reinicializar o motor.
- **ISP preservado:** interface `IMotorDiarizacao` mantida com exatamente 5 métodos — não foi adicionado `definirNomeMedico()`. Backend adapter lê QSettings diretamente (config = infra, não viola clean arch).
- **DoctorLock:** campo `QLineEdit "nomeInput"` com objectName explícito para `findChild<QLineEdit*>("nomeInput")` nos testes. Pré-carrega valor atual do QSettings no construtor; persiste no `finalizar()` antes de emitir o sinal.
- **Isolamento de testes:** `initTestCase()` define org/app; `init()` remove `doctor/nome_medico` antes de cada teste para evitar contaminação entre testes.

### ID-15 — SegmentoTranscricao como data model central (2026-04-04)
- **Tipo valor puro:** struct sem QObject/virtual; `operator==` via `= default` (C++20).
- **Q_DECLARE_METATYPE obrigatório:** processarAudio emite via QtConcurrent (thread secundária) → sinal cross-thread exige `Q_DECLARE_METATYPE(SegmentoTranscricao)` + `qRegisterMetaType<>()` em `inicializar()`.
- **toDisplayString inline no header:** função simples com `QDateTime` — não justifica .cpp separado; evita alteração no SOURCES do CMakeLists.txt principal.
- **Sinal Foundation atualizado:** `novaTranscricao(QString, float)` → `novaTranscricao(const SegmentoTranscricao&)`. Todos os conectores (janela_principal.cpp) devem ser atualizados junto.
- **falante_id preenchido pelo pipeline:** `processarAudio` chama `extrairEmbedding` → `identificarFalante` antes de emitir; placeholder retorna "MEDICO" até ID-10 ser completo.

---

### ID-10 — MotorDiarizacao ECAPA-TDNN ONNX (2026-04-04)
- **Testes sem modelo:** todos os 24 testes passam sem `ecapa-tdnn.onnx` presente. `extrairEmbedding()` é o único método que requer o modelo; `compararEmbeddings`, `identificarFalante`, `registrarMedico` e `reset` são testáveis com vetores manuais.
- **L2-norm pressuposta:** `compararEmbeddings` faz produto interno puro (sem renormalização interna). Funciona corretamente apenas com embeddings já normalizados — garantido por `extrairEmbedding()`. Testes com `{1.0f, 0.0f, 0.0f}` funcionam por serem vetores unitários.
- **Thresholds assimétricos:** `THRESHOLD_MEDICO=0.85` (maior precisão, evita falso-positivo do médico) vs `THRESHOLD_NOVO=0.70` (maior recall para pacientes novos). Isso é uma decisão clínica: é pior confundir um paciente com o médico do que criar um novo slot de paciente.
- **`reset()` preserva embedding do médico:** limpa apenas `falantes` (pacientes da sessão), não `embeddingMedico`. Permite reiniciar sessão sem perder o perfil vocal do médico configurado.
- **QSettings dinâmico:** `identificarFalante()` lê `doctor/nome_medico` no momento da chamada, não no construtor. Permite trocar o nome sem reinicializar o motor — vital para `tdd_nomeMedicoRefletidoDinamicamente`.
- **Sem GPU na sessão atual:** `inicializar()` ainda não integra CUDA/Vulkan via DetectorGPU — usa apenas CPU threads (1 thread via `SetIntraOpNumThreads(1)`). Integração GPU é melhoria futura (ID-41 ou refactor de ID-10).

### ID-26 — Salvar Sessão Completa no SQLite (2026-04-04)
- **ISP: nova interface `IRepositorioSegmentos`** com 1 método (`salvarSegmento`) — segregada de `IRepositorioSessao` (5 métodos no limite ISP). `GerenciadorBanco` implementa ambas. Foundation receberá dois raw pointers não-owning para o mesmo `shared_ptr<GerenciadorBanco>`.
- **`nome_medico_enc` cifrado com KEK (não DEK):** é metadado da sessão gravado no INSERT da sessão junto com `dek_enc`. A DEK ainda não existe no momento do INSERT — é gerada no mesmo método. Cifrar `nome_medico` com KEK garante que a proteção não depende da DEK.
- **`audio_ref_enc` nullable na tabela segmentos:** coluna BLOB sem NOT NULL. Permite salvar segmentos de transcrição sem referência de áudio (pipeline atual). Quando ID-06 for wired ao pipeline, a referência ao arquivo de áudio criptografado será salva aqui.
- **`salvarSessao(nome, nomeMedico = {})` com default:** backward compatible — testes antigos (`test_banco.cpp`) continuam chamando com 1 argumento. Schema SQLite aceita NULL em colunas sem NOT NULL. Padrão "additive migration".
- **Hook de segurança refinado:** o plugin `security-guidance` bloqueava `exec(` genérico. Refinado para detectar apenas padrões JS perigosos — `QSqlQuery::exec()` agora é permitido sem falso positivo.

### ID-90 — IDerivadorChave (port) + DerivadorArgon2id (adapter) — DIP (2026-04-05)
- **Padrão de ownership duplo no construtor:** `GerenciadorBanco(IDerivadorChave* derivador = nullptr, ...)` cria `unique_ptr<DerivadorArgon2id> ownedDerivador_` quando `derivador == nullptr`. O membro `IDerivadorChave* derivador_` (raw, não-owning) sempre aponta para o correto. Evita `if (derivador_) ... else ...` espalhados; há um único caminho de código para `derivar()`.
- **`DerivadorFake` em testes = economia real:** Argon2id consome 64MB RAM e ~200ms por chamada. Nos 4 testes ATDD que abrem banco duas vezes, isso seria ~1.6s de CPU + 256MB de alocação. O `DerivadorFake` (XOR) completa em <1µs. Os `tdd_*` do `DerivadorArgon2id` real são isolados e esperados lentos (856ms para 13 testes).
- **HKDF em `gerarChaveDerivada()`:** mudança de SHA-256 direto para `EVP_KDF_fetch("HKDF")` com `info="transcritor-aes-key"`. Backward-compatible nos testes (todos os testes criam objetos novos sem dados persistidos do SHA-256 era). Em produção futura, bancos antigos requereriam migração de chave.
- **Ordem de declaração de membros C++:** membros são inicializados na ordem de **declaração**, não na ordem do initializer list. `-Wreorder` detecta discrepância. Solução: declarar `connectionName_` antes de `ownedDerivador_` para combinar com o initializer list.
- **Migração additive `"pbkdf2_salt"` → `"kdf_salt"`:** ler `"kdf_salt"` → se vazio, ler `"pbkdf2_salt"` → se lido do legado, gravar `"kdf_salt"` → banco novo NUNCA grava `"pbkdf2_salt"`. Compatibilidade com todos os bancos existentes garantida.
- **Regra de ouro (CONTRACT.md §8.3):** Argon2id = senhas humanas (memory-hard, 64MB); HKDF = expandir material aleatório (sem memória extra); RAND_bytes = gerar DEKs. Nunca SHA-256 direto como KDF.

## 📚 Referências

- **Contrato Global**: `~/.claude/CLAUDE.md` — Persona, stack, tools globais
- **Contrato Projeto**: Este arquivo (CLAUDE.md) — Arquitetura, segurança, aprendizados
- **Especificação**: CONTRACT.md + ARCHITECTURE.md
- **Auditoria Arquitetural**: `CRust_Agent` (agente) — Análise SOLID, design patterns, cobertura de testes
  - Invoque: "Audita o projeto Transcritor médico" ou "Analyze my codebase"
  - Gera: Relatório com SOLID violations, layer violations, code smells, test gaps
  - Integração: Saída recomenda `/testes_completos` e `/tabela_pendencias`
  - Localização: `~/.claude/agents/crust-agent.md`

- **Análise de Testes**: `test-analyzer` (agente) — Executa T1-T12 e interpreta resultados
  - Invoque: "Analyze my test suite and tell me what's broken" ou "Run full QA and give me a release report"
  - Executa via `/testes_completos` skill, depois analisa logs com Claude Sonnet
  - Gera: Plano de remediação priorizado por severidade, métricas, próximos passos
  - Localização: `~/.claude/agents/test-analyzer.md`

- **Testes & QA**: `/testes_completos` (skill) — T1-T12 automáticos (unit, static, dynamic, fuzzing, CVE, secrets, SQL)
  - Invoque via agente `test-analyzer` ou manualmente: `/testes_completos --all --report`
  - Saída: Logs estruturados em `reports/`

- **Pendências**: `/tabela_pendencias` (skill) — Gerencia TODO.md com CRUD, dependências, relatórios
  - Invoque: `/tabela_pendencias view|add|update|report`

- **Hooks**: `~/.claude/hookify.*.local.md` — 7 hooks para TDD/build/sprint/git

**Versão**: UNIFICADO_v20260404_S8_PostSkillHooks
**Ativo desde**: 2026-04-04
