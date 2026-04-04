# CHANGELOG - Transcritor Médico (voice-medical-transcriber)

Todas as alterações notáveis neste projeto serão documentadas neste arquivo.

O formato é baseado em [Keep a Changelog](https://keepachangelog.com/en/1.0.0/),
e este projeto adere ao [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [0.2.2] - 2026-04-04

### Adicionado (ID-09 — GerenciadorModelos: download assíncrono + SHA-256)
- **ATDD+TDD:** 9 novos testes para ID-09 — `atdd_nenhumModeloEmbarcadoNoBinario`, `atdd_listaSeisModelosDisponiveis`, `atdd_listaContemEcapaTdnn`, `atdd_baixarModeloInvalidoEmiteDownloadErro`, `atdd_cancelarSemDownloadAtivoIdempotente`, `atdd_sinalValidacaoIniciadaEhValido`, `tdd_bandwidthNegativoNormalizaParaZero`, `tdd_removerModeloInexistenteRetornaTrue`, `tdd_caminhoEcapaTdnnContemOnnx`; total **35/35 verdes**.

### Corrigido
- **`validacaoIniciada` nunca emitido:** sinal declarado no header mas ausente na implementação — agora emitido antes de `threadValidacao->start()` em `validarEmThread()`.
- **`downloadEmProgresso = false` duplicado** em `abortarDownload()` — linha redundante removida.

---

## [0.2.1] - 2026-04-04

### Adicionado (ID-11 — CapturadorAudio: QAudioSource + hotplug + lista dispositivos)
- **Hotplug real:** `QMediaDevices::audioInputsChanged` conectado no construtor — emite `dispositivoDesconectado()` quando o microfone ativo é removido fisicamente. Antes, só `QAudio::FatalError` era detectado.
- **ATDD+TDD:** 9 novos testes (`test_capturador_audio.cpp`); total **13/13 verdes** (12/12 suites).

### Corrigido
- **`reconexaoTimer_`** declarado mas nunca usado removido do header.

---

## [0.2.0] - 2026-04-04

### Adicionado (ID-08 — MotorWhisper: wrapper whisper.cpp + GPU + multi-modelo)
- **ATDD+TDD:** 6 novos testes — `atdd_implementaIMotorTranscricao` (DIP satisfeito), `atdd_backendViaDetectorGPU` (GPU não hardcoded), `atdd_multiModeloSwapNaoCrasha` (swap de modelo gracioso), `atdd_transcreverSemModeloRetornaNullopt` (contrato formal), `tdd_promptPorInstanciaSemInterferencia`, `tdd_promptVazioResetaSemCrash`; total **21/21 verdes** (11/11 suites).

### Corrigido
- **Bug `definirPromptInicial`:** variável `static std::string prompt_buffer` era compartilhada entre instâncias — segundo objeto sobrescrevia o ponteiro do primeiro. Migrado para `Impl::promptBuffer_` (lifetime por instância, zero risco de dangling pointer).

---

## [0.1.9] - 2026-04-03

### Adicionado (ID-07 — SQLite Criptografado com PBKDF2 KEK/DEK e WAL Mode)
- **GerenciadorBanco** implementa `IRepositorioSessao` — DIP satisfeito; Foundation pode injetar via interface.
- **PBKDF2-HMAC-SHA256:** 100K iterações, salt de 16 bytes aleatórios gerado na primeira abertura e persistido em `config.pbkdf2_salt`. Sem senha correta = sem acesso.
- **KEK/DEK:** cada sessão recebe um DEK de 32 bytes via `RAND_bytes`, cifrado com a KEK e armazenado em `sessoes.dek_enc`. Segmentos cifrados com o DEK da sessão (`segmentos.texto_enc BLOB`).
- **WAL mode:** `PRAGMA journal_mode=WAL` + `PRAGMA foreign_keys=ON` em toda abertura.
- **Autenticação de senha:** `kek_check` no `config` table — na segunda abertura, decifra o check; se falhar, `OPENSSL_cleanse(kek_)` + retorna false.
- **Conexão nomeada por instância:** evita conflito de `QSqlDatabase` entre múltiplos objetos em testes.
- **Testes (ATDD+TDD):** `tests/test_banco.cpp` com 7 novos testes; total **100% verde** (11/11 suites).

---

## [0.1.8] - 2026-04-03

### Adicionado (ID-06 — Áudios criptografados com seed aleatória por arquivo)
- **salvarAudioCriptografado():** serializa PCM→WAV 100% in-memory (sem plaintext em disco), base64-encode, `criptografarTexto()` com IV aleatório de 96 bits via `RAND_bytes` — cada arquivo tem seed criptográfico único independente da chave de sessão.
- **carregarAudioCriptografado():** lê bytes cifrados → `descriptografarTexto()` → `fromBase64()` → parser WAV → `std::vector<float>`. Retorna vazio se a chave for errada (GCM tag inválida).
- **Testes (ATDD+TDD):** 3 novos testes — `atdd_audioSalvoNuncaEhPlaintext` (cabeçalho RIFF ausente no arquivo), `tdd_audioRoundTripCriptografado`, `tdd_audioChaveErradaNaoDecripta`; total **100% verde** (10/10 suites).

---

## [0.1.7] - 2026-04-03

### Adicionado (ID-05 — AES-256-GCM com seed aleatória por sessão)
- **RAND_bytes(32):** `Foundation::iniciarSessao()` gera 256 bits via OpenSSL CSPRNG → base64 → `setChaveMestre()`; rawKey apagado com `OPENSSL_cleanse` imediatamente após uso.
- **Rotação de chave:** `Foundation::pararSessao()` chama `setChaveMestre(QString{})` (SHA256("") — chave neutra), eliminando a chave de sessão da RAM ao encerrar.
- **SecureBuffer:** `bufferAcumulado` migrado de `std::vector<float>` para `SecureBuffer<float>`; `pararSessao()` chama `bufferAcumulado.limpar()` para zerar áudio residual.
- **OPENSSL_cleanse:** `SecureBuffer::limpar()` substitui `std::fill` por `OPENSSL_cleanse` — impede dead-store elimination pelo compilador.
- **DI constructor estendido:** `Foundation(motor, diar, cap, cripto = nullptr)` — parâmetro `cripto` com default preserva compatibilidade retroativa com todos os testes existentes.
- **Chave hardcoded removida:** `Criptografia` não usa mais `"vmt-default-secret-2026"` — construtor padrão usa `setChaveMestre(QString{})` (SHA256("")).
- **Testes (ATDD+TDD):** 6 novos testes — `testFoundationGeraSementeDiferentePorSessao` (MockCriptografia spy), `testeCriptografiaConstrutorPadraoUsaChaveVazia`, `testeCriptografiaChaveBase64AleatoriaSessao`, `testeSecureBufferLimparZeraConteudo`, `testeSecureBufferMoveSemantic`; total **100% verde** (10/10 suites).

### Corrigido
- **test_motor_whisper.cpp:** `testeBackendAtivoValido` usava match exato contra `{"CPU","CUDA","Vulkan"}` — falha porque `backendAtivo()` retorna nome completo do dispositivo (ex: `"NVIDIA GeForce RTX 3050 Laptop GPU (Vulkan)"`). Corrigido para `contains()`.

---

## [0.1.6] - 2026-04-04

### Adicionado (ID-04 — GPU runtime com vendor detection)
- **DetectorGPU:** enumera dispositivos Vulkan via `vkGetPhysicalDeviceProperties`; identifica vendor por `vendorID` (NVIDIA 0x10DE, AMD 0x1002, Intel 0x8086); prefere `VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU` sobre integrada.
- **getNomeBackend():** retorna nome real do dispositivo, ex: `"NVIDIA GeForce RTX 3050 Laptop GPU (Vulkan)"`.
- **Testes (ATDD+TDD):** 4 novos testes em `test_infra.cpp`; total 20 testes verdes.

---

## [0.1.5] - 2026-04-03

### Adicionado (ID-03 — Build reproduzível)
- **RPATH portável:** `CMAKE_INSTALL_RPATH="$ORIGIN;$ORIGIN/../lib"` — binário instalado localiza libs sem paths absolutos hardcoded.
- **glslc detectado:** `find_program(glslc)` no CMake; warning se ausente; necessário para SPIR-V/GGML_VULKAN.
- **Testes (ATDD+TDD):** 3 novos testes em `test_infra.cpp` — `atdd_GlslcDisponivelNoSistema`, `atdd_BinarioTemRpathConfigurado`, `tdd_InstallRpathContemOrigin`; total 16 testes verdes.

### Corrigido
- **test_backend.cpp:85:** warning `-Wtype-limits` (comparação `size() >= 0` sempre verdadeira) corrigido.

---

## [0.1.4] - 2026-04-03

### Adicionado (ID-17 — Nome do médico configurável)
- **DoctorLock:** campo `QLineEdit "nomeInput"` para o usuário informar o nome do médico antes da calibração; pré-carrega valor salvo em QSettings; ao finalizar a calibração persiste em `QSettings["doctor/nome_medico"]`.
- **MotorDiarizacao:** `identificarFalante()` lê `QSettings["doctor/nome_medico"]` em tempo de execução (padrão `"MÉDICO"`); nome refletido dinamicamente sem reiniciar o motor.
- **Testes (ATDD+TDD):** 6 novos testes (3 ATDD + 3 TDD) — total 37 testes verdes.

### Corrigido
- **Sprint checklist global:** removida referência a `GEMINI.md` do passo de Memória JIT; adicionado passo de `session.md` com log completo de Q&A por sprint.

---

## [0.1.3] - 2026-04-03

### Qualidade (T2 — Análise Estática Completa)
- **Zero avisos bugprone/clang-diagnostic** em todos os 38 arquivos .cpp: 24 narrowing conversions corrigidas com `static_cast` explícito, 2 implicit-widening corrigidos.
- **Dangling pointer eliminado:** `MotorWhisper::Impl` armazena `std::string idiomaCstr` para garantir lifetime do `params.language`.
- **API deprecated migrada:** `whisper_init_from_file` → `whisper_init_from_file_with_params`.
- **Nodiscard atendido:** `std::ignore = QtConcurrent::run(...)` em `Foundation`.
- **Deadcode removido:** `ciphertext_len` em `criptografia.cpp`.
- **UTF-8 fix:** `ruídoFundo` → `ruido_fundo` (CppCheck `unhandledChar` corrigido).
- **Scripts temporários removidos:** `fix_*.py` deletados.

## [0.1.2] - 2026-04-03

### Testes (T1 — Refatoração Completa)
- **Suite de testes reescrita:** 4 arquivos skeleton (QVERIFY(true)) substituídos por testes reais; test_backend.cpp que era um `main()` placeholder completamente reescrito.
- **9 executáveis de teste** (era 5): adicionados tests_vad, tests_diarizacao, tests_whisper, tests_formatadores.
- **~100 testes reais** cobrindo: ProcessadorVAD (RMS/hangover/sensibilidade), MotorDiarizacao (compararEmbeddings/identificarFalante sem modelo), MotorWhisper (contrato de estado), Formatadores (Markdown/SRT/JSON), GerenciadorModelos, ModelChecksum (SHA-256), Criptografia (AES-256-GCM round-trip, IV não-determinístico), Middleware (30 testes: pontuação, seções médicas, sinais Qt, LGPD).
- **CMakeLists.txt dos testes** refatorado com helper `add_test_exec()`.

### Bugfix
- **model_checksum.cpp:** Buffer de 64MB na stack causava SIGSEGV. Migrado para `std::vector<char>` de 8KB no heap. (`calcularSHA256` era inoperante em produção.)

## [0.1.1] - 2026-04-03

### Adicionado
- **Auditoria Detalhada:** Expansão da tabela de controle de pendências para 70+ itens individuais (IDs 01-67 e T1-T5) 100% auditados.
- **Documentação Unificada:** Sincronização de Roadmap entre `GEMINI.md`, `CLAUDE.md` e `TODO.md`.

### Alterado
- **Sprint 6:** Conclusão formal das tarefas de polimento, UX e estabilidade assíncrona.

## [0.1.0] - 2026-04-02

### Adicionado
- **Motor de Transcrição:** Integração com `whisper.cpp` para transcrição offline de alta fidelidade.
- **Confiança Real (ID 60):** Implementado cálculo estatístico de confiança baseado na média de probabilidade dos tokens do Whisper.
- **Diarização de Voz:** Motor ONNX (ECAPA-TDNN) para identificação de múltiplos falantes.
- **Supressão de Ruído:** Implementação de RNNoise para limpeza de áudio em tempo real.
- **Injeção Wayland:** Módulo DBus utilizando `org.kde.KWin.FakeInput` para escrita direta no sistema.
- **Comandos de Voz (ID 65):** Processador de comandos estruturais, ações de edição e novo comando para abrir ajuda/manual via voz ("abrir ajuda", "mostrar manual").
- **Sanitização Médica:** Sistema de dicionário dinâmico (JSON) para expansão de siglas e correção de termos.
- **Privacidade (Modo Stealth):** Funcionalidade de desfoque (Blur) da interface via `Ctrl+P` para proteção de dados sensíveis.
- **Segurança:** Criptografia AES-256-GCM para buffers de áudio e persistência de dados.
- **Testes Unitários (T1):** Cobertura completa das camadas de Utils, Middleware e lógica de Backend via QtTest.
- **Análise Estática (T2):** Integração de CppCheck e Clang-Tidy ao ciclo de auditoria.
- **Fuzzing (T3):** Infraestrutura de testes de estresse para carregamento de áudio malformado.
- **Interface (Qt6):**
    - Janela principal com monitoramento de hardware (CPU/GPU).
    - Mini-UI flutuante ("Always-on-top").
    - Visualizador de espectrograma (FFT) em tempo real via FFTW3.
    - Animação "Falando agora" (ID 66) na lista de falantes para feedback visual de diarização.
    - Painel de configurações completo com abas.
    - Suporte a temas Light/Dark dinâmicos.
- **Assistente de Configuração (ID 64):** Implementado `SetupWizard` para guiar o usuário na primeira execução (microfone, download de modelos e LGPD).
- **Documentação:** Sistema de ajuda integrado (F1) que renderiza o `README.md` internamente.

### Alterado
- **Arquitetura de Build:** Refatoração do `CMakeLists.txt` para utilizar uma biblioteca estática (`transcritor_core`), facilitando a linkagem de testes e a modularização.
- **Captura de Áudio:** Melhoria na estabilidade com normalização e VAD (Voice Activity Detection) integrados.

### Corrigido
- **Linkagem Dinâmica (ID T4):** Corrigido erro de carregamento de `libwhisper.so` e `libggml.so` através da configuração correta de RPATH ($ORIGIN).
- **Renderização UI:** Corrigida exibição de tags HTML na tela de boas-vindas do assistente.
- **Janela Principal:** Reparada estrutura de código quebrada, corrigidos slots de captura e sincronização de botões.
- **Atalho de Espaço:** Implementada lógica correta de Pausar/Retomar apenas durante a gravação ativa.
- **Compatibilidade Wayland:** Ajustes finos para execução nativa no KDE Plasma 6.

---
*Baseado na auditoria técnica e ciclo de estabilização realizados em 02 de abril de 2026.*
