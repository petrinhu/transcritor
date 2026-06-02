# T01 — Cobertura de Testes (LCOV/gcov) — meta ≥70%

**Data:** 2026-06-02
**Responsável:** qa-engineer
**Onda:** W7 T01
**Ferramentas:** lcov 2.x (perl), gcov (GCC) 16.1.1, CMake/Ninja, CTest
**Build:** `build_cov` efêmero, `-DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="--coverage -O0"` (removido após medição)

---

## 1. Resultado executivo

| Recorte | Cobertura de linhas | Linhas |
|---|---|---|
| **Global (todo `src/` do `transcritor_core`)** | **53.0%** | 3319 / 6266 |
| **Lib testável** (exclui shell de UI sem harness + `main.cpp`) | **64.8%** | 3319 / 5118 |
| Meta | **≥70%** | — |

**Status: NÃO atingido.** Falta ~17 p.p. no recorte global, ~5 p.p. no recorte da lib testável.

Suite executada: **38 testes CTest, 100% passando, 9,03s** (modo `QT_QPA_PLATFORM=offscreen`).
Branch coverage: `no data found` — gcov não instrumentou branches com este toolchain/flags (apenas line + function).

### Nota metodológica importante (confiabilidade do número)

Há um **bug de parsing no `lcov --list` per-file com o par lcov 2.x + gcov 16**: o relatório por
arquivo reportava valores absurdos (`200%`, `300%`, `criptografia.cpp` a 11.7%) e function-rate
`0.0%` em quase tudo. **Esses números per-file do `lcov --list` são inválidos e foram descartados.**

A fonte da verdade adotada foi **`gcov -n` direto sobre os `.gcno/.gcda` do alvo `transcritor_core`**,
agregado manualmente. Cross-check:

- `gcov` direto agregado: **53.0%** (3319/6266)
- `lcov --summary` agregado: **53.7%** (3344/6229)

Os dois agregados batem (≈0,7 p.p. de diferença por arredondamento/filtros). **O sumário agregado do
lcov é confiável; o detalhamento per-file do lcov não é** — por isso a tabela por módulo abaixo usa
exclusivamente `gcov` direto.

---

## 2. Cobertura por módulo (gcov direto — confiável)

### Bem cobertos (≥70%)

| Arquivo | Cov% | Linhas |
|---|---|---|
| `middleware/supressor_ruido.cpp` | 100.0% | 53 |
| `middleware/alias_map_lru_cache.cpp` | 100.0% | 71 |
| `middleware/anonimizador_lgpd.cpp` | 100.0% | 24 |
| `middleware/gerenciador_prompts.cpp` | 100.0% | 29 |
| `backend/model_checksum.cpp` | 100.0% | 34 |
| `backend/diarizacao_async.cpp` | 100.0% | 10 |
| `utils/formatador_txt.cpp` | 100.0% | 12 |
| `utils/formatador_json.cpp` | 100.0% | 18 |
| `utils/formatador_pdf.cpp` | 100.0% | 30 |
| `utils/formatador_markdown.cpp` | 97.8% | 45 |
| `utils/formatador_srt.cpp` | 97.0% | 33 |
| `middleware/processador_comandos.cpp` | 96.6% | 118 |
| `middleware/processador_vad.cpp` | 94.6% | 55 |
| `middleware/normalizador_audio.cpp` | 89.7% | 29 |
| `backend/motor_faster_whisper.cpp` | 88.9% | 72 |
| `backend/gerenciador_banco.cpp` | 86.7% | 420 |
| `app/app_bootstrap.cpp` | 85.5% | 62 |
| `backend/resolvedor_chave_mestra.cpp` | 85.5% | 62 |
| `middleware/detector_gpu.cpp` | 83.3% | 90 |
| `foundation/foundation.cpp` | 83.0% | 282 |
| `backend/derivador_argon2id.cpp` | 82.4% | 34 |
| `utils/criptografia.cpp` | 82.1% | 140 |
| `frontend/doctor_lock.cpp` | 80.9% | 115 |
| `middleware/gerenciador_dicionario.cpp` | 80.4% | 148 |
| `middleware/sanitizador_medico.cpp` | 79.5% | 83 |
| `backend/engine_registry.cpp` | 78.8% | 33 |
| `backend/motor_diarizacao_pyannote.cpp` | 78.6% | 98 |
| `frontend/lista_falantes.cpp` | 76.9% | 104 |
| `backend/motor_vosk.cpp` | 76.5% | 34 |
| `utils/theme_manager.cpp` | 75.7% | 37 |

### Cobertura média (40–70%) — alvos de ganho rápido

| Arquivo | Cov% | Linhas | Observação |
|---|---|---|---|
| `frontend/setup_wizard.cpp` | 52.5% | 394 | UI com lógica de wizard; grande peso (394 linhas) |
| `middleware/gerenciador_embeddings.cpp` | 49.6% | 274 | caminhos com modelo ONNX ausente ficam descobertos |
| `backend/motor_whisper.cpp` | 48.7% | 119 | inferência real exige modelo `.bin` |
| `armazenamento_seguro_keychain.cpp` | 48.3% | 58 | caminhos de keyring indisponível |
| `backend/motor_parakeet.cpp` | 47.1% | 34 | stub (motor desativado em compile) |
| `backend/motor_qwen3_asr.cpp` | 47.1% | 34 | stub (motor desativado em compile) |
| `backend/gerenciador_modelos.cpp` | 42.8% | 407 | **maior peso descoberto**: download/IO de rede |
| `backend/capturador_audio.cpp` | 40.9% | 181 | exige dispositivo de áudio real |
| `frontend/dialogo_sessao.cpp` | 65.3% | 49 | |
| `frontend/preview_audio.cpp` | 64.2% | 137 | |
| `backend/motor_diarizacao.cpp` | 67.2% | 128 | |
| `middleware/hot_swap_model.cpp` | 67.2% | 61 | |

### Baixa cobertura (<40%)

| Arquivo | Cov% | Linhas | Por quê |
|---|---|---|---|
| `frontend/janela_principal.cpp` | **0.0%** | **840** | shell de UI principal — **sem teste de UI** |
| `frontend/painel_configuracoes.cpp` | 0.0% | 149 | shell de UI — sem teste |
| `frontend/mini_painel.cpp` | 0.0% | 79 | shell de UI — sem teste |
| `frontend/janela_ajuda.cpp` | 0.0% | 30 | shell de UI — sem teste |
| `main.cpp` | 0.0% | 50 | composition root — não instrumentável por unit |
| `backend/segmentador_pyannote.cpp` | 23.6% | 233 | exige modelo pyannote ONNX |
| `backend/gerenciador_download.cpp` | 24.8% | 149 | exige rede real (HTTP) |
| `middleware/vad_silero.cpp` | 29.8% | 94 | exige modelo Silero ONNX |
| `backend/leitor_escritor_arquivos.cpp` | 35.8% | 173 | caminhos de erro de IO descobertos |
| `middleware/injetor_texto.cpp` | 39.5% | 76 | depende de FakeInput vivo (QSKIP em CI/dev) |

---

## 3. Por que 53% e não mais — análise de causa

A nota baixa é dominada por **três classes de código estruturalmente difíceis de cobrir por unit test**:

1. **Shell de UI sem harness (1098 linhas em 0%)** — `janela_principal` (840), `painel_configuracoes`
   (149), `mini_painel` (79), `janela_ajuda` (30). Sozinhos derrubam o agregado em ~17 p.p.
   Não há teste de UI Qt (`QTest::keyClick`/`QSignalSpy` em widget) para essas janelas.
   `janela_principal.cpp` é o maior arquivo do projeto e está completamente descoberto.

2. **Caminhos que exigem modelo ONNX / binário de IA ausente** — `gerenciador_embeddings`,
   `motor_whisper`, `segmentador_pyannote`, `vad_silero`. Os testes corretamente fazem `QSKIP`
   quando o modelo não está presente (padrão já documentado no CLAUDE.md, ex. ID-10/ID-40),
   mas isso deixa o ramo de inferência real descoberto.

3. **Caminhos que exigem recurso de sistema vivo** — `capturador_audio` (microfone),
   `gerenciador_download` (rede HTTP), `injetor_texto` (FakeInput/KWin), `armazenamento_seguro_keychain`
   (Secret Service/KWallet). Comportamento correto de QA: `QSKIP` honesto em vez de mock-de-tudo.

A **lógica de domínio pura está bem coberta** (cripto 82%, banco 87%, foundation 83%,
formatadores ~100%, sanitizador 80%, dicionário 80%, comandos 97%).

---

## 4. O que falta para ≥70%

Plano priorizado por **maior ganho de linhas / menor custo** (risk-based).

### Caminho A — atingir 70% no recorte "lib testável" (de 64.8%): ~+260 linhas

| Ação | Módulo | Linhas ganháveis (aprox.) | Custo | Técnica |
|---|---|---|---|---|
| A1 | `gerenciador_modelos.cpp` (42.8%→75%) | ~130 | Médio | Fake de IO/download + parametrizar paths; testar parse de manifest, validação de checksum, estados de erro |
| A2 | `gerenciador_download.cpp` (24.8%→70%) | ~67 | Médio | Injetar fake de `QNetworkAccessManager`/servidor local (`QTcpServer` ou MSW-equivalente C++) para cobrir progresso/erro/retry |
| A3 | `leitor_escritor_arquivos.cpp` (35.8%→80%) | ~76 | Baixo | Cobrir ramos de erro de IO com `QTemporaryDir` + permissões/arquivo inexistente |
| A4 | `setup_wizard.cpp` (52.5%→70%) | ~70 | Médio | `QSignalSpy` + `QTest` nas transições de página (lógica, não pixels) |

### Caminho B — atingir 70% global (de 53.0%): exige cobrir o shell de UI

Para o **número global** subir, é obrigatório atacar as 1098 linhas de UI em 0%:

| Ação | Módulo | Linhas | Custo | Técnica |
|---|---|---|---|---|
| B1 | `janela_principal.cpp` | 840 | **Alto** | Teste de componente Qt: instanciar a janela em `offscreen`, dirigir slots via `QSignalSpy`/`QTest::mouseClick`, verificar wiring (start/stop captura, troca de modelo). Cobrir ~60% já daria +500 linhas. |
| B2 | `painel_configuracoes.cpp` | 149 | Médio | `QTest` nos campos + persistência `QSettings` (já há padrão em `test_doctor_lock_wiring`) |
| B3 | `mini_painel.cpp` + `janela_ajuda.cpp` | 109 | Baixo | smoke de construção + sinais principais |

**Recomendação de QA:** adotar **política de exclusão explícita** de `main.cpp` e dos shells de UI
puros das métricas de cobertura unitária (são responsabilidade de E2E/teste de componente, não de unit),
e perseguir **≥70% no recorte da lib testável** como gate de CI. Atacar o shell de UI (B1–B3) numa
trilha separada de "component tests" com orçamento próprio, pois `janela_principal` (840 linhas)
sozinho é metade do trabalho.

### Decisão pendente do líder supremo

Qual recorte vira o **gate de CI**:
- **(rec.) Opção 1** — gate ≥70% sobre lib testável (exclui UI-shell + main); UI coberta por trilha de component test separada. Pragmático, foca valor.
- **Opção 2** — gate ≥70% global; obriga teste de componente de `janela_principal` agora (custo alto, ~840 linhas).
- **Opção 3** — gate provisório ≥55% global agora, escalar para 70% ao longo das ondas.

---

## 5. Reprodução

```bash
# configure (deps FetchContent reaproveitadas do build/ existente)
cmake -B build_cov -S . -G Ninja -DCMAKE_BUILD_TYPE=Debug \
  -DCMAKE_CXX_FLAGS="--coverage -O0" \
  -DCMAKE_EXE_LINKER_FLAGS="--coverage" \
  -DCMAKE_SHARED_LINKER_FLAGS="--coverage"

ninja -C build_cov -j8                      # core + todos os testes
QT_QPA_PLATFORM=offscreen \
  ctest --test-dir build_cov --output-on-failure -j4

# medição CONFIÁVEL (gcov direto — NÃO usar lcov --list per-file com este toolchain):
cd build_cov/CMakeFiles/transcritor_core.dir
for g in $(find . -name "*.cpp.gcno"); do gcov -n "$g"; done   # agregar Lines executed

# lcov só para o agregado global (o --list per-file está bugado em lcov2/gcov16):
lcov --capture --directory build_cov/ --output-file coverage.info \
  --ignore-errors mismatch,negative,unused,gcov,source,inconsistent,empty
lcov --remove coverage.info '/usr/*' '*/build_cov/_deps/*' '*/tests/*' \
  '*/_autogen/*' '*moc_*' '*qrc_*' \
  --output-file coverage_filtered.info --ignore-errors unused,empty,inconsistent
lcov --summary coverage_filtered.info
```

**Limpeza:** `build_cov/`, `coverage.info`, `coverage_filtered.info` são efêmeros e foram removidos
após a medição (não devem entrar no diretório principal nem no git).

---

## 6. Itens sugeridos para o TODO.md

- **[novo] Component test de `janela_principal.cpp`** (offscreen + `QSignalSpy`) — maior gap único (840 linhas, 0%).
- **[novo] Testes de erro de `gerenciador_download.cpp` e `leitor_escritor_arquivos.cpp`** com fakes de rede/IO.
- **[novo] Ampliar `gerenciador_modelos.cpp`** (parse de manifest + validação) — 407 linhas, só 42.8%.
- **[infra] Adicionar job de coverage no CI** (gate ≥70% sobre lib testável; publicar tendência).
- **[infra] Considerar `gcovr`** (ausente nesta máquina) para relatório HTML/XML estável que contorna o bug do `lcov --list` per-file.
