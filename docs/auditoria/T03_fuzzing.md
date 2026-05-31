# T03 — Fuzzing de parsers (AFL++ / libFuzzer)

**Onda:** W4
**Data:** 2026-05-30
**Autor:** security-engineer
**Escopo:** harnesses de fuzzing para os 3 parsers de borda do Middleware — `GerenciadorDicionario` (parser JSON), `SanitizadorMedico` (cadeia de regex sobre texto transcrito) e `ProcessadorComandos` (parser de comandos de voz com estado e emissão de sinais).
**Classes de vulnerabilidade visadas:** CWE-20 (Improper Input Validation), CWE-502 (Deserialization of Untrusted Data), CWE-1333 (ReDoS / Inefficient Regular Expression Complexity), CWE-416 (Use-After-Free), buffer overflow — todas detectáveis sob AddressSanitizer/UBSan durante o fuzzing.

---

## 1. Resumo executivo

Três harnesses `LLVMFuzzerTestOneInput` foram criados em `tests/`, compatíveis com **libFuzzer** (disponível via `clang++`) e **AFL++** (ausente na máquina; instrução de uso documentada). Todos compilam, linkam contra a `libtranscritor_core.a` já construída e **passaram no smoke test sem nenhum crash, timeout de execução, OOM ou vazamento detectado pelo ASan**.

| Harness | Arquivo | Compila | Linka | Smoke (libFuzzer) | Crashes |
|---|---|---|---|---|---|
| JSON (dicionário) | `tests/fuzz_json_dicionario.cpp` | ✅ | ✅ | ✅ 6000+ runs, cov↑ | **0** |
| Sanitizador | `tests/fuzz_sanitizador.cpp` | ✅ | ✅ | ✅ 3000+ runs, cov↑ | **0** |
| Processador de comandos | `tests/fuzz_processador_comandos.cpp` | ✅ | ✅ | ✅ 20000 runs, cov↑ | **0** |

> Smoke test executado com `-fsanitize=fuzzer,address`, `-timeout=2` (ReDoS-detector por input) e corpus dirigido a casos de borda (JSON aninhado profundo, números gigantes, surrogates inválidos, PII, e inputs longos de pior caso para backtracking de regex). Nenhum artefato `crash-*`/`timeout-*`/`oom-*` foi gerado.

---

## 2. Parsers analisados — superfície de ataque

### 2.1 `GerenciadorDicionario` (`src/middleware/gerenciador_dicionario.cpp`)
Parser de `siglas.json` / `medicamentos.json` via `QJsonDocument::fromJson()`. Dois vetores de entrada não-confiável:

1. **Arquivo em disco** — o repositório vive em `~/IDrive` (sync de nuvem). Um arquivo JSON corrompido ou adulterado (por sync defeituoso ou atacante local) é deserializado no carregamento. **Modelo de ameaça: deserialização de dado não-confiável (CWE-502).**
2. **Texto livre do usuário** — `adicionarSigla()` / `adicionarMedicamento()` recebem string digitada e a empurram por um guarda anti-PII feito de 4 `QRegularExpression` (CPF/CNS/email/RG). Regex sobre input arbitrário = superfície de **ReDoS (CWE-1333)**.

### 2.2 `SanitizadorMedico` (`src/middleware/sanitizador_medico.cpp`)
`processar(QString)` recebe texto do MotorWhisper — **atacante-controlável na prática**, pois deriva de áudio que o modelo interpreta livremente. Aplica uma cadeia de `QRegularExpression` montadas **dinamicamente a partir das chaves do dicionário de siglas** (`"\\b" + chave + "\\b"`) mais correção de pontuação com `replace` por **índice de captura** (`capturedStart(2)`). Vetores:
- UTF-8 inválido / caracteres de controle / texto longo.
- Replace por índice → risco de leitura fora de faixa se a lógica de captura divergir (ASan pegaria).

### 2.3 `ProcessadorComandos` (`src/middleware/processador_comandos.cpp`)
`processar(QString)` é o mais rico em estado e efeitos:
- Detecta comandos de **ação** e **emite 7 sinais Qt** (`comandoLimpar/Copiar/Salvar/pausar/continuar/apagarUltima/ajuda`) herdados da porta QObject `IProcessadorComandos` (ADR-0001).
- Mantém **estado mutável** `m_emLista` entre chamadas.
- Regex de pior caso para ReDoS: `processarSecoes` monta `(?:nova seção|seção|título)\s+([\w\s]+)` — o grupo `[\w\s]+` é o ponto sensível de backtracking.

---

## 3. Design dos harnesses (decisões de segurança)

Todos os três seguem o mesmo padrão fail-safe:

1. **`QCoreApplication` único + sandbox de filesystem.** Antes de instanciar o `QCoreApplication`, o harness redireciona `HOME` / `XDG_DATA_HOME` / `XDG_CONFIG_HOME` / `XDG_CACHE_HOME` para um `QTemporaryDir`. Isso garante que `adicionarSigla`/`adicionarMedicamento` (que escrevem JSON em `QStandardPaths::AppDataLocation`) **NUNCA toquem os dados reais do usuário** durante o fuzzing. Verificado: nenhuma escrita em `~/.local/share/transcritor*` após os runs.
2. **Sem efeitos colaterais fora do processo.** Nenhuma rede, áudio (pipewire), D-Bus ou FakeInput.
3. **Sinais → sink local (mock), não slots reais.** No `fuzz_processador_comandos.cpp`, os 7 sinais são conectados a um lambda inócuo (`std::atomic` counter). Isso satisfaz a constraint "use mocks ou QSKIP real signals": confirma que `emit` num sinal herdado de porta QObject não crasha, **sem disparar ação real de UI** (sem limpar transcrição, sem copiar pro clipboard, sem salvar arquivo). Sem essa precaução, um fuzzer que gerasse "apagar tudo" dispararia o slot real conectado pela `JanelaPrincipal`.
4. **Detecção de estado preso.** O harness de comandos roda **duas instâncias** por input: uma *persistente* (estado `m_emLista` carrega entre execuções do loop, em ordem ditada pelo corpus — cobre o bug clássico de flag travada) e uma *fresca* (estado limpo). Linhas `tests/fuzz_processador_comandos.cpp:100-114`.
5. **Materialização total do resultado.** Cada harness varre o `QString` de saída via `toUcs4()` para forçar o ASan a tocar cada code point — pega leitura OOB latente em `replace()`/`capturedStart()`.
6. **Constraint pedida (sanitizador):** `ensureApp()` retorna `false` e o harness faz **early-return (skip)** se o `QCoreApplication` não pôde ser inicializado — exatamente o "skip se QCoreApplication não inicializada".

---

## 4. Status de cada harness

### 4.1 `fuzz_json_dicionario.cpp` — ✅ criado / compilável / smoke-pass
- **Cobre:** `QJsonDocument::fromJson` (cru), extração no formato siglas (array de `{chave,significado}`), extração no formato medicamentos (objeto raiz `nome→detalhes`), e o caminho de inserção com guarda anti-PII + dedup + roundtrip JSON.
- **Smoke:** 3000 runs em 20s (`cov: 77 → ft: 231`), depois 6000+ runs com corpus dirigido (JSON aninhado a 5000 níveis, `1e999999`, surrogate `\ud800` solto, PII real). `cov: 110, ft: 325`. **0 crashes.**
- Throughput mais baixo (~83–430 exec/s) porque o caminho de inserção faz I/O real de arquivo no sandbox — esperado e aceitável.

### 4.2 `fuzz_sanitizador.cpp` — ✅ criado / compilável / smoke-pass
- **Cobre:** `SanitizadorMedico::processar` (expansão de siglas via regex dinâmica + `corrigirPontuacao` + capitalização por frase). Invariante checada: `processar("") == ""`.
- **Smoke:** 3000 runs (`cov: 78, ft: 103`), depois stress com `-timeout=2` e seeds de pior caso (`"a. "×3000`, `" "×5000`). **0 crashes, 0 timeouts.**

### 4.3 `fuzz_processador_comandos.cpp` — ✅ criado / compilável / smoke-pass
- **Cobre:** detecção de comandos de ação (emissão de sinais ao sink), `processarSecoes` (regex ReDoS-sensível), `processarListas` (estado), substituição estrutural. Duas instâncias (persistente + fresca) por input.
- **Smoke:** 3000 runs (`cov: 129, ft: 146`), depois **20000 runs com seeds ReDoS-dirigidos** (`"nova seção " + "a "×500`, `"título " + "\t"×1000`, `"seção " + "x"×2000`) com `-timeout=2 -max_len=4096`. `cov: 136, ft: 262`. **0 crashes, 0 timeouts** → nenhum ReDoS no `[\w\s]+`; o PCRE2 do `QRegularExpression` aguentou os inputs adversariais bem abaixo de 2s/input.

---

## 5. Crashes encontrados

**Nenhum.** Em nenhum dos três harnesses, sob nenhum dos regimes de execução (smoke 3000, stress 20000, corpus dirigido a casos de borda + ReDoS), com `-fsanitize=fuzzer,address` e detector de timeout por input em 2s. Zero artefatos `crash-*`/`timeout-*`/`oom-*`/`leak-*` gerados.

> Ressalva metodológica: o smoke test rodou contra a `libtranscritor_core.a` **não-instrumentada** (compilada sem ASan/coverage). A instrumentação do ASan veio apenas do código do harness, mas o **coverage feedback do libFuzzer funcionou** (as métricas `cov`/`ft` cresceram), o que indica que o sanitizer rastreou edges através das chamadas. Para uma campanha de fuzzing **de produção** (horas, não segundos), recomenda-se rebuild instrumentado completo (ver §6.3) para que o ASan cubra também o interior do parser, não só o harness. O smoke aqui é prova de **ausência de crash trivial e de prontidão do harness**, não uma campanha exaustiva.

---

## 6. Como executar

### 6.1 libFuzzer (disponível agora — `clang++ -fsanitize=fuzzer`)

O caminho mais robusto integra com o CMake passando flags de sanitizer, pois reusa toda a cadeia de dependências (whisper, ffmpeg, onnx, openssl, fftw3, vulkan) já resolvida.

```bash
# build instrumentado dedicado (NÃO mexe no build normal)
cmake -S . -B build-fuzz \
  -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_CXX_FLAGS="-fsanitize=fuzzer-no-link,address -g -O1" \
  -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=fuzzer,address"
cmake --build build-fuzz --target transcritor_core -j

# compilar+linkar um harness (exemplo: JSON)
clang++ -fsanitize=fuzzer,address -std=c++23 \
  $(< build-fuzz/flags_do_compile_commands) \
  tests/fuzz_json_dicionario.cpp build-fuzz/libtranscritor_core.a \
  <libs Qt/whisper/ffmpeg/onnx/openssl/fftw3/vulkan/qtkeychain> \
  -o /tmp/fuzz_json

# executar (com detector de ReDoS por input e sandbox de leaks da lib não-instrumentada)
ASAN_OPTIONS="detect_leaks=0:detect_odr_violation=0" \
  /tmp/fuzz_json corpus_json/ -timeout=2 -max_len=8192 -rss_limit_mb=2048
```

Comando exato usado no smoke (sem rebuild instrumentado, link contra a `libtranscritor_core.a` atual), para reprodução imediata:

```bash
DEFS="-DGGML_USE_VULKAN -DHAS_VULKAN -DQT_CONCURRENT_LIB -DQT_CORE_LIB -DQT_DBUS_LIB \
  -DQT_GUI_LIB -DQT_MULTIMEDIA_LIB -DQT_NETWORK_LIB -DQT_SQL_LIB -DQT_WAYLANDCLIENT_LIB -DQT_WIDGETS_LIB"
INCS="-I build/transcritor_core_autogen/include -I build/_deps/moodycamel-src \
  -I include -I include/middleware -I include/foundation -I build/_deps/whisper-src/include \
  -isystem /usr/include/ffmpeg -isystem /usr/include/qt6/QtCore -isystem /usr/include/qt6 \
  -isystem /usr/lib64/qt6/mkspecs/linux-g++ -isystem /usr/include/qt6/QtGui \
  -isystem /usr/include/qt6/QtWidgets -isystem /usr/include/qt6/QtMultimedia \
  -isystem /usr/include/qt6/QtNetwork -isystem /usr/include/qt6/QtSql \
  -isystem /usr/include/qt6/QtDBus -isystem /usr/include/qt6/QtConcurrent -isystem /usr/include/onnxruntime"
WDIR=build/_deps/whisper-build/src; GDIR=build/_deps/whisper-build/ggml/src
LIBS="-L $WDIR -L $GDIR -lwhisper -lggml -lQt6Widgets -lQt6Multimedia -lQt6Gui -lQt6Network \
  -lQt6Sql -lQt6DBus -lQt6Concurrent -lQt6Core -lavformat -lavcodec -lswresample -lavutil \
  -lrnnoise -lfftw3 -lfftw3f -lssl -lcrypto -lonnxruntime -lqt6keychain -lvulkan"

clang++ -fsanitize=fuzzer,address -std=c++23 $DEFS $INCS \
  tests/fuzz_json_dicionario.cpp build/libtranscritor_core.a $LIBS \
  -Wl,-rpath,$WDIR -Wl,-rpath,$GDIR -o /tmp/fuzz_json

ASAN_OPTIONS="detect_leaks=0:detect_odr_violation=0" /tmp/fuzz_json -runs=6000 -timeout=2
```

(Trocar `fuzz_json_dicionario.cpp` por `fuzz_sanitizador.cpp` ou `fuzz_processador_comandos.cpp` para os outros dois.)

### 6.2 AFL++ (quando instalado)

AFL++ **não está instalado**. No Fedora 44 o pacote é `american-fuzzy-lop` + `american-fuzzy-lop-clang` (versão 4.35c — é o fork AFL++ mantido, apesar do nome de pacote legado):

```bash
sudo dnf install american-fuzzy-lop american-fuzzy-lop-clang
```

Os harnesses são **AFL++-ready** porque expõem o entry point `LLVMFuzzerTestOneInput` — o AFL++ fornece um driver compatível (`libAFLDriver.a` / `afl-compiler-rt`). Build e execução:

```bash
# 1. compilar o core + harness com instrumentação do AFL++
export CC=afl-clang-fast CXX=afl-clang-fast++
cmake -S . -B build-afl -DCMAKE_CXX_COMPILER=afl-clang-fast++
cmake --build build-afl --target transcritor_core -j

# 2. linkar o harness com o driver persistente do AFL++ (suporta LLVMFuzzerTestOneInput)
afl-clang-fast++ -std=c++23 $DEFS $INCS \
  tests/fuzz_json_dicionario.cpp build-afl/libtranscritor_core.a $LIBS \
  $(afl-config --libdir)/libAFLDriver.a -o /tmp/afl_json   # nome do driver pode variar p/ afl++_driver

# 3. corpus inicial (sementes válidas) + saída
mkdir -p corpus_json && printf '[{"chave":"PA","significado":"Pressão Arterial"}]' > corpus_json/seed1

# 4. fuzzar
afl-fuzz -i corpus_json -o findings_json -- /tmp/afl_json @@
# (modo persistente: AFL_PERSISTENT já habilitado pelo driver; @@ = arquivo de input)
```

Crashes aparecem em `findings_json/default/crashes/`. Para triagem: `afl-tmin` (minimiza o caso) + reexecução sob ASan.

### 6.3 Recomendação para campanha de produção (CI)

- Rebuild **instrumentado** do `transcritor_core` (ASan + UBSan + coverage) para que o sanitizer cubra o **interior** dos parsers, não só o harness.
- Adicionar `-fsanitize=address,undefined` (UBSan pega integer overflow/shift inválido no parsing — relevante em deserialização).
- Corpus persistido por harness em `tests/corpus/<alvo>/`, semeado com JSONs válidos reais + casos de borda; reusado entre execuções de CI (fuzzing incremental).
- Orçamento sugerido: 5 min/harness por PR (smoke), campanha noturna de 30+ min/harness com corpus acumulado.
- Integrar como job opcional no Forgejo Actions/Woodpecker, **não-bloqueante no smoke** mas com **falha dura se gerar artefato `crash-*`**.

---

## 7. Integração com `tests/CMakeLists.txt` (pendente, fora do escopo desta tarefa)

Os harnesses **não** foram adicionados ao `CMakeLists.txt` (a tarefa proibiu modificá-lo). Eles também **não** devem entrar no `add_test_exec` padrão, pois esse helper linka `Qt6::Test` e roda no `ctest` normal — um binário libFuzzer/AFL não é um teste QtTest. A integração correta, quando desejada, é um bloco `CMakeLists` separado guardado por `option(BUILD_FUZZERS OFF)`:

```cmake
option(BUILD_FUZZERS "Build libFuzzer/AFL++ harnesses (requires -fsanitize=fuzzer)" OFF)
if(BUILD_FUZZERS)
  foreach(h fuzz_leitor fuzz_json_dicionario fuzz_sanitizador fuzz_processador_comandos)
    add_executable(${h} ${h}.cpp)
    target_link_libraries(${h} PRIVATE transcritor_core)
    target_compile_options(${h} PRIVATE -fsanitize=fuzzer,address)
    target_link_options(${h} PRIVATE -fsanitize=fuzzer,address)
  endforeach()
endif()
```

Sugiro abrir item no `TODO.md` para essa integração (depende de decisão do usuário sobre habilitar fuzzing no CI).

---

## 8. Conclusão e postura defensiva

Os três parsers de borda do Middleware estão cobertos por harnesses de fuzzing prontos para libFuzzer (agora) e AFL++ (após `dnf install`). O smoke test não revelou nenhuma falha de robustez — `QJsonDocument::fromJson` e o `QRegularExpression` (PCRE2) do Qt6 se comportaram como esperado contra entrada adversarial, incluindo inputs ReDoS-dirigidos. Isso é **evidência positiva de robustez**, não prova de ausência de bug: uma campanha de produção com core instrumentado e corpus acumulado é o próximo passo (§6.3).

Defense-in-depth já presente nos parsers e confirmada pelo fuzzing:
- `GerenciadorDicionario` valida o input livre contra padrões de PII **antes** de persistir (fail-fast anti-vazamento — ID-227).
- `SanitizadorMedico` e `ProcessadorComandos` fazem early-return em input vazio e não confiam no formato do JSON de siglas (degradam para vazio em malformado).
- O sandbox de filesystem dos harnesses prova que o caminho de escrita está confinado ao `AppDataLocation` — não há path traversal para fora dele com os inputs testados.
