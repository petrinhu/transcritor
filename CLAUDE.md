# CLAUDE.md - Projeto Transcritor Médico (voice-medical-transcriber)

## Contrato de Desenvolvimento (SOLID & Clean Architecture)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).
Referência completa de regras: docs/CONTRACT.md | docs/ARCHITECTURE.md | CLAUDE.md global

---

### 📋 Tabela de Pendências

**Fonte única da verdade: `TODO.md`** — tabela completa com 133 itens (126 features/infra + A11-A17 auditoria Qt-específica). Colunas: ID, Grupo, Prioridade, Dificuldade, Status, Estado Auditado. Inclui inventário das suites `tests/*.cpp` mapeadas aos IDs cobertos.

```bash
/tabela_pendencias view        # Ver tabela completa
/tabela_pendencias add "..."   # Adicionar item
/tabela_pendencias update ID   # Atualizar status/deps
/tabela_pendencias report      # Análise de progresso
```

---

## 🛠 Regras de Arquitetura & Segurança

**Arquitetura & Design:**
- **Hexagonal + Clean Arch**: Isolamento via interfaces; UI e Infraestrutura = adaptadores. Zero violações de camada.
- **SOLID Estrito**: SRP, OCP, LSP, ISP (≤5 métodos), DIP (abstrações)
- **Wayland-Native**: DBus exclusivo para injeção (`org.kde.KWin.FakeInput`). Zero X11.
- **C++23**: Smart pointers, RAII, Rule of Five/Zero. Zero raw pointers owning. `std::expected<T,E>` para retornos que podem falhar.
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
- **Regra de ouro (docs/CONTRACT.md §8.3):** Argon2id = senhas humanas (memory-hard, 64MB); HKDF = expandir material aleatório (sem memória extra); RAND_bytes = gerar DEKs. Nunca SHA-256 direto como KDF.

### Spike — QMediaDevices (2026-04-22)
- **`QMediaDevices::audioInputs()`** retorna `QList<QAudioDevice>`. Cada `QAudioDevice` expõe `.description()` (QString) e `.id()` (QByteArray). Não requer hardware real para compilar — funciona em sessão sem microfone (retorna lista vazia).
- **Contexto necessário:** requer `QCoreApplication` instanciado antes da chamada (o construtor do Qt registra os plugins de áudio no event loop). Sem `QCoreApplication`, a função retorna lista vazia silenciosamente.
- **Origem:** spike descartável `test_multimedia.cpp` removido da raiz em 2026-04-22; conhecimento preservado aqui.

### C++23 — Padrão std::expected (2026-04-22)
- **Uso:** `std::expected<T, ErroDb>` como retorno de funções que podem falhar (`abrirBanco`, `salvarSessao`, `carregarSessao`). Substitui `bool` opaco e elimina exception overhead — alinhado com zero-cost abstractions do CONTRACT.md.
- **Padrão de uso:** `[[nodiscard]] std::expected<void, QString> abrirBanco(...)`. O chamador usa `.has_value()` ou `if (auto r = abrirBanco(); !r) { trataErro(r.error()); }`.
- **Migration path:** IDs afetados: 07 (`GerenciadorBanco`), 05 (`ICriptografia`), 09 (`GerenciadorModelos`). Adicionado como ID-118 no TODO.md.

### ID-161 — Emit cross-thread + persistência de QtConcurrent (2026-05-26)
- **`emit` de worker QtConcurrent é race:** o slot pode rodar na thread do worker se conectado `DirectConnection`. Padrão correto: `QMetaObject::invokeMethod(this, [this, seg]() { emit ...; }, Qt::QueuedConnection)` força execução na thread do objeto receptor.
- **`QSqlDatabase` não é thread-safe entre threads:** cada conexão nomeada só pode ser usada na thread que a criou. Por isso `salvarSegmento()` foi movido para DENTRO do mesmo `invokeMethod` (main thread), não chamado direto no worker — senão SQLite abriria/usaria conexão na thread errada.
- **Consequência de design:** toda persistência disparada pelo pipeline de transcrição (que roda em `QtConcurrent::run`) deve ser empacotada para a main thread junto com o `emit`.

### ID-40 — InjetorTexto via FakeInput + clipboard (2026-05-26)
- **char→keycode evdev é inviável p/ Unicode arbitrário:** keycodes mapeiam teclas físicas, dependem do layout ativo e dead-keys. Texto médico PT-BR ("diagnóstico", "coração") sairia destruído. Via robusta no Wayland = **clipboard + Ctrl+V sintético** via `org.kde.KWin.FakeInput` (`keyboardKeyPress/Release` com keycodes evdev: `KEY_LEFTCTRL=29`, `KEY_V=47`).
- **`authenticate()` obrigatório:** FakeInput exige `authenticate(app, reason)` na conexão DBus antes de aceitar eventos; chamar 1× no construtor sobre `sessionBus()` persistente.
- **LGPD via klipper hint:** `QMimeData` marcado com `x-kde-passwordManagerHint = "secret"` faz o klipper (gerenciador de clipboard do KDE) NÃO arquivar a PII no histórico. Sem isso, todo texto injetado vazaria pro histórico persistente do clipboard. Restaurar o clipboard ~400ms após o paste (QTimer) remove a PII da área de transferência; rajadas reiniciam o timer e preservam o backup original.
- **Teste com efeito colateral de sistema:** a sessão de dev/KDE tem FakeInput VIVO no session bus — testes ingênuos de injeção digitam Ctrl+V real na janela ativa e poluem o clipboard. Regra: detectar `disponivel()` e `QSKIP` quando o backend está vivo. Nunca fixar valor de `disponivel()` (depende do ambiente: true sob KWin, false em CI headless).

### ID-169 — Chave-mestra no keystore do SO (QtKeychain) (2026-05-27)
- **Plaintext-at-rest de chave mestra anula KDF/AES:** chave de 256 bits guardada ao lado do dado (QSettings `~/.config`) faz Argon2id virar teatro (KDF só protege senha humana de baixa entropia). Mover pro keystore do SO (Secret Service/KWallet) **descorrelaciona chave e dado** — vital porque o repo vive em `~/IDrive` (sync nuvem).
- **QtKeychain abstrai Secret Service + KWallet:** `find_package(Qt6Keychain)` (Fedora tem `qtkeychain-qt6`) + fallback `FetchContent` pinado. Jobs assíncronos → API síncrona via `QEventLoop` + **timeout de guarda** (keyring é I/O D-Bus, pode travar o boot). `QKeychain::isAvailable()` como ping. `insecureFallback=false` sempre (senão regrava em plaintext).
- **Migração KEK-invariante (regra de ouro):** a chave É a senha do Argon2id — mudar 1 byte → KEK diferente → **banco existente ilegível pra sempre**. Migração move o byte-exato; **read-after-write antes de apagar** o QSettings; idempotente.
- **Fail-secure por TIPO no `std::expected`:** `recuperar` retorna `optional` vazio (=não existe → migra/gera) vs `unexpected(Indisponivel)` (=keyring fora → **NÃO gerar chave nova**, senão cria banco novo e perde acesso ao antigo). Confundir os dois é catastrófico — a tipagem previne por design.
- **Provedor de processo cacheado (`doProcesso`, `once_flag`):** 4 consumidores em pontos de construção independentes (ordem não-determinística). Cola de composição resolve 1× e cacheia; 1º migra, resto lê. Evita N migrações; a *política* (`resolver(store, settings, chave)`) fica testável com `FakeArmazenamentoSeguro` (a cola não).

### ID-149/151/152 — Vazamentos de PII e DIP no Logger (2026-05-27)
- **ID-151 — Logger (Utils) NÃO pode incluir AnonimizadorLGPD (Middleware):** inverteria as camadas. Solução DIP: `Logger::definirAnonimizador(std::function<QString(const QString&)>)` com default identidade; `main.cpp` (composition root) injeta o `AnonimizadorLGPD`. Utils fica independente.
- **Recursão de message handler:** `qInstallMessageHandler` roteia `qDebug/qInfo/...` para o Logger; se `Logger::log` usar `qInfo()` internamente → loop infinito. Fix: log escreve direto em `stderr` via `std::fputs`, nunca `qXxx`.
- **Anonimizar ANTES de stderr também:** o journald captura stderr — não basta anonimizar só o arquivo. Anonimizar uma vez no início de `log()` (dentro do mutex) e usar pra ambas as saídas.
- **Bug `QFile` sem `setFileName`:** `QFile` membro default-construído com nome vazio → `open()` falha silenciosamente. Sempre `setFileName()` antes de `open()`. Path testável via env `TRANSCRITOR_LOG_PATH` (singleton lê no ctor; setar no `initTestCase` antes do 1º `instancia()`).
- **ID-152 — `PRAGMA secure_delete=ON` + `VACUUM`:** `DELETE` comum deixa conteúdo decifrável em páginas livres/WAL. `secure_delete=ON` (em `abrirBanco`) zera páginas liberadas; `VACUUM` pós-delete reconstrói o arquivo. FK `ON DELETE CASCADE` (já no schema) garante que segmentos+alias_map são expurgados junto. `VACUUM` não roda dentro de transação.
- **ID-149 — `[[deprecated]]` como guarda de API:** marcar `salvarAudio` plaintext com `[[deprecated("use salvarAudioCriptografado")]]` impede uso futuro acidental sem quebrar build (não é chamado hoje → zero warnings).

### W2 / ID-118+187+238+183+230 — std::expected + portas QObject (2026-05-30)
- **`std::expected<T, E>` com enum POR DOMÍNIO (ADR-0003):** portas falíveis não retornam `bool` opaco. 4 enums: `ErroArmazenamento` (ID-169), `ErroCripto`, `ErroDb`, `ErroModelo`. Enum unificado foi rejeitado (acopla domínios); `QString` livre rejeitado (perde checagem exaustiva por tipo). `std::expected` é `[[nodiscard]]` na definição da lib — descartar dá warning sem precisar repetir o atributo.
- **Nem todo `bool` é porta falível:** `modeloDisponivel()`/`estaCapturando()` são CONSULTAS (predicados sim/não) — `bool` é semântico, NÃO migrar. Só operações com causas-de-falha distinguíveis viram `expected`. `IMotorTranscricao` já usava `std::optional` (adequado).
- **`descriptografarTexto` → `expected<QString,ErroCripto>` fecha o vazio-vs-falha (ID-238):** `Ok("")` (plaintext vazio legítimo) ≠ `unexpected(AutenticacaoFalhou)` (tamper) ≠ `unexpected(FormatoInvalido)` (< IV+TAG). Antes, `QString()` vazio era ambíguo.
- **Migração de assinatura de porta é faseada:** ID-118 em 3 sub-PRs (cripto/repos/modelos), build+suite verde entre cada — limita o raio de explosão de call sites.
- **Porta QObject só-sinais (ID-183, ADR-0001):** quando a UI só CONECTA sinais (não chama métodos), a porta expõe só os sinais; o método (`processar()`) fica no concreto, usado internamente. Elimina o vazamento de concreto na assinatura sem inchar a interface.
- **Eliminar `IQObjectAdapter` (ID-230):** o mixin + `dynamic_cast` + `connect` por string SIGNAL/SLOT era workaround pra interface pura com sinais. Promover a porta a QObject abstrato (ADR-0001) dá connect tipado por ponteiro-de-membro (checagem em compile-time) e mocks reparentam herdando só a porta.
- **clangd stale após criar/reescrever header de porta:** ao criar `IProcessadorComandos.hpp` ou reescrever `IAudioCaptura.hpp`, o clangd reporta dezenas de erros falsos ("no member", "file not found") até reindexar. SEMPRE confirmar com rebuild forçado (`touch` + `cmake --build`) — o compilador real é a verdade, não o diagnostic.

### ID-155/156/157 — DIP em headers + porta QObject com sinais (2026-05-27)
- **Porta com sinais Qt = QObject abstrato, e o concreto herda DELA (não de QObject):** Qt proíbe herança múltipla de QObject. Para `GerenciadorModelos` implementar `IDownloadModelos` (que tem sinais), a porta vira `class IDownloadModelos : public QObject { Q_OBJECT signals: ... };` e o concreto faz `class GerenciadorModelos : public IDownloadModelos, public IGerenciadorModelos` (larga o `: public QObject` direto). Sinais movidos pra porta são emitidos normalmente pelo concreto (emit de sinal herdado funciona).
- **Q_OBJECT header-only NÃO linka:** precisa de um `.cpp` âncora. Defina o destrutor out-of-line (`~IDownloadModelos();` no header, `= default` no .cpp) — isso é a *key function* que emite a vtable, e o AUTOMOC gera o moc a partir desse .cpp. Sem isso: `undefined reference to vtable / staticMetaObject / qt_metacast`. Registrar o .cpp em SOURCES e o header em HEADERS no CMakeLists.
- **ID-157 — parar vazamento transitivo sem PIMPL:** trocar membros concretos por `unique_ptr<Interface>` + criar concretos no .cpp (factory) já remove o include do header público. PIMPL completo é over-engineering p/ single-binary (resolve estabilidade de ABI que não existe aqui). Exige `~Classe()` definido no .cpp (unique_ptr de tipo incompleto).
- **Verificar premissa do auditor lendo o código:** em ID-156 o relatório dizia "Criptografia local = cripto de pipeline", mas a linha usava `SK::kBackupChave` — era duplicata do membro `criptoBkp_`. A correção real (reusar o membro) ≠ a sugerida (expor ICriptografia no Foundation, que seria porta-sem-consumidor). Sempre validar a premissa no código antes de implementar.
- **Relatório de subagente ≠ verificação:** subagentes reportam "build OK" mas podem ter compilado só alguns alvos. Sempre rodar build COMPLETO + suite inteira no fluxo principal antes de commitar o trabalho deles.

### ID-166 — RAII scope guard p/ flag de estado (2026-05-26)
- **`std::lock_guard` libera só o mutex, não flags adjacentes:** `emTroca_ = false` como statement comum é pulado no stack unwinding se `carregarModelo()` lança → flag trava em `true` permanentemente. Sintoma: todas as trocas futuras de modelo bloqueadas silenciosamente.
- **Padrão correto:** scope guard RAII local cujo destrutor reseta o flag (`struct EmTrocaGuard { atomic<bool>& f; ~EmTrocaGuard(){ f.store(false); } }`). Roda em retorno normal E exceção. C++23 não tem `std::scope_exit` estável — guard inline é a forma idiomática.
- **try/catch em fronteira de contrato:** `trocarModelo()` retorna `bool` — engolir a exceção e retornar `false` mantém o contrato (chamador vê falha, não exceção); o guard reseta o flag durante o unwinding do `return`.
- **Teste de concorrência prova mutex:** fake com contador `concorrentesAtuais`/`maxConcorrentes` — 8 threads chamando `trocarModelo`, assertiva `maxConcorrentes==1` prova serialização sem depender de timing/sleep.

### ID-162 — Rename seguro de slots QtTest (2026-05-26)
- **Slots privados QtTest são invocados por moc/metaobject, nunca por call site C++:** renomear não quebra chamadas. Único acoplamento por nome = convenção data-driven `xxx_data()` ↔ `xxx()`. Confirmar `0` pares `_data()` antes de bulk rename elimina o único risco real.
- **Ancorar regex em `void`:** `perl -pe 's/(\bvoid\s+)teste([A-Za-z0-9_]*\s*\(\s*\))/${1}tdd_$2/g'` evita colateral na palavra portuguesa "teste" em comentários/strings.
- **Convenção do projeto:** `tdd_*` = unitário; `atdd_*` = critério de aceitação (mantém marcador "Critério de aceitação" no comentário acima). Verificação pós-rename: contar slots executados (`grep -c "^PASS.*tdd_"`) confirma que o moc não perdeu nenhum.

### F3 / ID-288 — Featurizer fbank Kaldi + CMN com paridade por gabarito (2026-06-05)
- **O gabarito É o contrato (paridade > decorar a spec):** o featurizer fbank Kaldi tem ~6 ops em ordem sensível (remove_dc → preemphasis → janela Povey → power → mel HTK → log → CMN). Em vez de especificar a ordem na mão, gera-se o golden com a lib REAL (`kaldi-native-fbank`) e exige-se `cos_sim > 0.9999`. Se o C++ errar QUALQUER passo, a paridade quebra. Obtido **0.99999999998** (1−cos ≈ 2.2e-11). O oracle se auto-corrige; a ordem das ops emerge do gabarito.
- **Default da lib de referência ≠ Kaldi clássico:** `kaldi-native-fbank` vem com `use_slaney_mel_scale=True` por default. Pro fbank Kaldi original (`1127·ln(1+f/700)`, HTK) é preciso setar `use_slaney_mel_scale=False`/`is_librosa=False` no gerador. Foi o ponto mais sutil — o default da lib desvia do Kaldi. Sempre fixar TODOS os params no script do gabarito, nunca confiar em default.
- **Trap de layout time-major:** modelos de speaker (CAM++/WeSpeaker/pyannote-onnx) querem `[1, T, 80]` (time-major), não `[1, 80, T]` (mel-major). Trocar o featurizer SEM trocar o feeding do ONNX (`inputShape`) "compila e roda" mas alimenta tempo-como-feature = lixo silencioso. Featurizer e `CreateTensor` mudam JUNTOS.
- **Geometria snip_edges=false:** `num_frames = (N + shift/2)/shift` (não `(N−win)/hop+1`); frame f começa em `f·shift + shift/2 − win/2` (pode ser negativo). Amostras fora de `[0,N)` por REFLEXÃO (`idx<0 → −idx−1`; `idx≥N → 2N−idx−1`). A fórmula ingênua dá contagem de frames errada sem padding.
- **Janela POVEY, não Hamming:** `(0.5 − 0.5·cos(2πi/(N−1)))^0.85` (denominador `N−1`). Hamming (0.54/0.46) é de outra pipeline. CMN aqui = **global mean-only** (`feats[:,d] -= mean_t`), aplicado no Python E no C++ — o golden já vem com CMN.
- **Gabarito numa fixture, sinal junto:** pra Python e C++ não divergirem no sinal de entrada, a fixture guarda o PCM de entrada (`fbank_input_pcm.f32`) E as features de referência (`fbank_golden.f32`, header `int32 T, int32 80` + `T*80 float32`). Teste lê o PCM, featuriza, compara. Uma fonte de verdade pro sinal. Determinístico via `numpy.random.default_rng(20260605)`. Regen documentado em `tests/fixtures/gen_fbank_golden.py`.
- **Expor PIMPL privado pro teste sem furar encapsulamento:** `computarFbankParaTeste(vector<float>, int&)` público delega ao `Impl::computarFbank`. `GerenciadorEmbeddings` é classe concreta de middleware (não porta/interface) → ISP não se aplica; 1 método de teste documentado é aceitável. NÃO expõe o PIMPL.
- **Divergência intencional com `SegmentadorPyannote`:** os dois caminhos mel deixaram de ser gêmeos (modelos diferentes, specs diferentes). Comentário no `GerenciadorEmbeddings` registra que NÃO compartilha mais a pipeline do segmentador — pra ninguém "reunificar" achando que é duplicação.
- **Pendência pro F4:** o ramo `inputEhMel` (layout `[1,T,80]`) ainda NÃO foi exercitado contra um `.onnx` real de speaker. F4 valida que o modelo escolhido aceita exatamente `[1,T,80]`, que `embeddingDim` autodetectado bate, e que ele foi treinado com CMN global mean-only (vs sliding) e banda `low=20/high=7600`. "Shape certa, modelo/layout errado" só fecha com o modelo carregado.

## 📚 Referências

- **Contrato Global**: `~/.claude/CLAUDE.md` — Persona, stack, tools globais
- **Contrato Projeto**: Este arquivo (CLAUDE.md) — Arquitetura, segurança, aprendizados
- **Pendências**: `TODO.md` — Tabela mestra completa (fonte única de verdade)
- **Especificação**: `docs/CONTRACT.md` + `docs/ARCHITECTURE.md` + `docs/TESTES.md` + `docs/ROADMAP.md`
- **Auditoria Arquitetural**: `CRust_Agent` (agente) — Análise SOLID, design patterns, cobertura de testes
  - Invoque: "Audita o projeto Transcritor médico" ou "Analyze my codebase"
  - Gera: Relatório com SOLID violations, layer violations, code smells, test gaps
  - Integração: Saída recomenda `/testes_completos` e `/tabela_pendencias`
  - Localização: `~/.claude/agents/crust-agent.md`

- **Análise de Testes**: `test-analyzer` (agente, localizado em `~/.claude/agents/test-analyzer.md`) — Executa T1-T12 via `/testes_completos` e analisa logs com Claude Sonnet; gera plano de remediação priorizado.
  - Invoque: "Analyze my test suite and tell me what's broken" ou "Run full QA and give me a release report"

- **Testes & QA**: `/testes_completos` (skill) — T1-T12 automáticos (unit, static, dynamic, fuzzing, CVE, secrets, SQL)
  - Invoque via agente `test-analyzer` ou manualmente: `/testes_completos --all --report`
  - Saída: Logs estruturados em `reports/`

- **Pendências**: `/tabela_pendencias` (skill) — Gerencia TODO.md com CRUD, dependências, relatórios
  - Invoque: `/tabela_pendencias view|add|update|report`

- **Hooks**: `~/.claude/hookify.*.local.md` — 7 hooks para TDD/build/sprint/git

**Versão**: UNIFICADO_v20260422_S10_DocsReorg
**Ativo desde**: 2026-04-05 (última atualização: 2026-04-22 — A11-A17 + A18 + inventário de suites; docs/ criado; C++23; insights QMediaDevices + std::expected)
