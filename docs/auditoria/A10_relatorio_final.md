# A10 — Relatório Final de Auditoria Consolidado

**Data:** 2026-06-02
**Auditor:** Internal Auditor (auditor interno — dono do livro)
**Onda:** W8 A10
**Modo:** Somente leitura de código + criação deste documento. Nenhum código-fonte modificado.
**Escopo:** consolidação do dossiê `docs/auditoria/`, auditoria de cobertura retroativa dos fixes 188/190/191/192 (commitados sem ciclo TDD), parecer de conformidade geral e gate de prontidão para 1.0.
**Referências canônicas:** [[AUDITORIAS]] (severidade 🔴🟠🟢), [[CONTRACT]] (TDD red→green obrigatório, §8), [[TESTES]], `TODO.md` (fonte única).

> **Decisão do líder (petrus, 2026-05-30):** os commits `8f690c0` + `dffb236` (fixes de 188/190/191/192)
> NÃO seriam revertidos. Os fixes são tecnicamente corretos, mas saíram sem o ciclo red→green exigido
> pelo CONTRACT.md. A dívida seria **quitada nesta auditoria** (A10): provar cobertura retroativa **ou**
> abrir novos IDs de teste. Este documento executa essa quitação.

---

## 0. Sumário executivo

| Eixo | Resultado |
|---|---|
| Relatórios de auditoria no dossiê | **15** (A02, A07, A09, A18 + T01, T03, T05, T06, T08, T09, T10, T11, T13, T16 + este A10) |
| Cobertura retroativa 188/190/191/192 | **1 de 4 com cobertura indireta parcial; 3 de 4 com gap** → **4 novos IDs de teste abertos (277–280)** |
| Conformidade segurança/rede | PASS no perímetro (T09 zero portas, T08 zero segredos), **com 1 achado CRÍTICO aberto** (ID-236 RAND_bytes) |
| Conformidade LGPD | Controles de runtime PASS COM RESSALVAS; **bloco documental LGPD ausente** (ID-217–223) |
| Conformidade qualidade/arquitetura | PARTIAL — violação Foundation→camadas mitigada por DIP; JanelaPrincipal God-class (Fase 2 ID-185 adiada) |
| Cobertura de testes (T01) | **53,0% global / 64,8% lib testável** — meta ≥70% **NÃO atingida** |
| **Gate para 1.0** | **NO-GO / BLOQUEADO** — ver Parte 5. Pendências CRÍTICAS de segurança e dívida documental LGPD impedem release. |

**Veredicto de honestidade do livro:** o dossiê é coeso e majoritariamente verde no que foi auditado, mas **não maquia** o que falta. Os 4 fixes "sem TDD" não estavam todos cobertos retroativamente — só 1 tinha cobertura indireta. A correção honesta é abrir IDs de teste, não declarar cobertura inexistente. Isso foi feito.

---

# PARTE 1 — Índice mestre dos relatórios de auditoria

Dossiê em `docs/auditoria/`. Cada relatório é somente leitura, com data, autor e veredito próprios. Achados que geraram itens de trabalho remetem ao `TODO.md` (fonte única).

| Relatório | Data | Autor | Domínio | Veredito | Achados-chave |
|---|---|---|---|---|---|
| **A02** `A02_clean_arch.md` | 2026-05-31 | software-architect | Clean Arch / DIP / SRP pós-W5 | **PARTIAL** | Header da Foundation 100% por portas (DIP correto); resíduos em **JanelaPrincipal** (View+Controller — Fase 2 ID-185 adiada p/ W6); 2 includes mortos; 1 Middleware concreto criado na UI. Nenhuma violação crítica nova. |
| **A07** `A07_acoplamento.md` | 2026-05-31 | software-architect | Acoplamento CA/CE/Instabilidade | Métrico | `JanelaPrincipal` concentra CE alto (~30). Recomenda extrair `SpeakerListPanel`, `LiveAudioPreview`, `ExportCoordinator` (já previstos em ARCHITECTURE.md) para distribuir o acoplamento. |
| **A09** `A09_camadas.md` | 2026-05-31 | software-architect | Direção de dependência entre camadas | **FAIL controlado** | `foundation.cpp` inclui Backend+Middleware concretos (11 includes 7–18) — violação **conhecida e mitigada por DIP em runtime** (header limpo). Middleware/Backend PASS. App = composition root (obrigação dele). |
| **A18** `A18_std_expected.md` | 2026-06-02 | security-engineer | `std::expected` vs `bool`/exceções | Cirúrgico | 158 ocorrências de `std::expected`/enums por domínio (fail-secure por tipo, ADR-0003). 2 gaps com causas-de-falha distinguíveis a migrar; **não migrar em massa**. Aponta fail-open mascarado em `inicializar`. |
| **T01** `T01_cobertura.md` | 2026-06-02 | qa-engineer | Cobertura LCOV/gcov | **NÃO atingido** | **53,0% global** (3319/6266), **64,8% lib testável** vs meta ≥70%. 38 testes CTest 100% passando. Branch coverage indisponível no toolchain. Per-file do `lcov --list` inválido (bug lcov 2.x + gcov 16) — usado `gcov -n` agregado. |
| **T03** `T03_fuzzing.md` | 2026-05-30 | qa-engineer | Fuzzing (libFuzzer/AFL++) | PASS smoke | 3 harnesses (`fuzz_json_dicionario`, `fuzz_sanitizador`, `fuzz_processador_comandos`) compilam, linkam contra `libtranscritor_core.a` e passam smoke sob ASan sem crash. AFL++ ausente na máquina (uso documentado). |
| **T05** `T05_cve_scan.md` | 2026-06-02 | security-engineer | CVE/SCA de dependências (A06:2021) | **PASS** | Scan real (não teatral) — **0 CVE no escopo do produto**. Corrige o "CVE scan teatral" do ID-245. SBOM CycloneDX gerado (`sbom_cyclonedx.json`). |
| **T06** `T06_dbus_sqlite.md` | 2026-05-30 | security-engineer | Integração DBus↔SQLite (isolamento PII) | **PASS COM RESSALVAS** | PII injetada não chega ao SQLite em claro = PASS. LGPD do clipboard PASS com ressalva (hint+restauro corretos; resíduo de heap não-zerado — Baixo). Nenhum achado Alta/Crítica. |
| **T08** `T08_gitleaks.md` | 2026-05-30 | security-engineer | Segredos no repo/histórico | **PASS** | 🔴 0 / 🟠 0. gitleaks (ferramenta canônica) + grep amplo de fallback sobre o histórico. Zero segredos. |
| **T09** `T09_nmap.md` | 2026-05-30 | security-engineer | Superfície de rede (zero-cloud) | **PASS** | O Transcritor **não abre nenhuma porta de rede**. Portas observadas no host são serviços de SO/3rd-party (sshd, cups, passim/fwupd), não da app. Satisfaz o requisito 100% local. |
| **T10** `T10_sql_audit.md` | 2026-05-30 | security-engineer | SQLi / queries parametrizadas | **PASS** | Queries parametrizadas; `datetime()` do expurgo (ID-47) usa bind. Recomendação preventiva: allowlist se nome de tabela passar a ser dinâmico (hoje não é). |
| **T11** `T11_fuzzing_dbus.md` | 2026-05-30 | security-engineer | Fuzzing do InjetorTexto/DBus | PASS (harness) | Harness criado e seguro p/ CI; smoke compilou e rodou sob ASAN+UBSAN sem crash. Guardrail fail-secure validado (`disponivel()==true` aborta — não injeta em sessão viva). |
| **T13** `T13_dbus_audit.md` | 2026-05-30 | security-engineer | InjetorTexto via FakeInput (LGPD) | **PASS COM RESSALVAS** | Via clipboard+Ctrl+V correta p/ Wayland/Unicode PT-BR; controles LGPD (`x-kde-passwordManagerHint: secret` + restauro) adequados e consistentes. 1 Médio (DoS sem teto → tratado no **ID-273 ✅**), 3 Baixos, 1 Informativo (`authenticate` sem checar retorno). |
| **T16** `T16_permissions.md` | 2026-05-30 | security-engineer | Permissões de arquivos (CWE-732) | PASS parcial → **fechado** | Banco/WAL/SHM/log = 0600 PASS. **FAIL** em `embedding_medico.enc` e `session_recovery.enc_*` (nasciam 0644) → **corrigido no ID-274 ✅** (`setPermissions(0600)`). |
| **A10** (este) | 2026-06-02 | Internal Auditor | Consolidação + cobertura retroativa + gate | ver Partes 2–5 | Quita a dívida TDD de 188/190/191/192; abre IDs 277–280; emite gate de 1.0. |

> **Lacuna estrutural do dossiê (achado do auditor):** não existe `00_indice_mestre.md` como arquivo dedicado, embora o padrão do projeto site o exija. Este A10 funciona como índice mestre de fato (Parte 1) e roadmap (Partes 4–5). Recomenda-se promover a Parte 1 a `00_indice_mestre.md` na limpeza pós-1.0. Achado **🟢 COSMÉTICO** (organização do livro, não conteúdo).

> **Auditorias da série A não materializadas em arquivo:** A01, A04, A05, A06, A08, A11–A17, A19 estão no `TODO.md` mas sem `.md` no dossiê. A04 (Rule 5/0, RAII, smart pointers) e A05 (clang-tidy + Valgrind) são especialmente relevantes para fechar o gap dinâmico dos fixes 191/192 (leak/UB) — ver Parte 2. Achado **🟠 IMPORTANTE** para o gate.

---

# PARTE 2 — Cobertura retroativa dos IDs 188 / 190 / 191 / 192

**Método.** Para cada ID: (a) ler a correção no código atual (`git show` dos commits + working tree); (b) buscar `tdd_`/`atdd_`/fuzz em `tests/` que exercite a linha corrigida; (c) classificar a cobertura como **determinística** (teste afirma o comportamento do fix), **indireta** (o caminho é executado mas o ramo do fix não é asserido), ou **ausente**; (d) declarar o gap e a ação.

**Premissa validada no código (CLAUDE.md "verificar premissa lendo o código"):** os 4 fixes existem e estão corretos no working tree — não é dívida de implementação, é dívida de *prova por teste*.

### Quadro-resumo

| ID | Bug corrigido | Arquivo:linha (atual) | Commit | Há teste que cobre? | Tipo de cobertura | Gap | Ação |
|---|---|---|---|---|---|---|---|
| **188** | `avcodec_find_decoder` → `nullptr` não checado (UB/crash) | `leitor_escritor_arquivos.cpp:62-67` | 8f690c0 | `fuzz_leitor.cpp` (joga bytes em `carregarAudio`) | **Indireta** (fuzz não-determinístico; ramo `if(!codec)` não asserido) | Sem TDD determinístico do early-return | **ID-277** (novo) |
| **190** | `pimpl_->ativa` `bool`→`std::atomic<bool>` (data race) | `foundation.cpp:116,438,536,545,560` | 8f690c0 | `test_foundation.cpp` cobre `iniciar/estaAtiva/pararSessao` (single-thread) | **Indireta** (contrato de estado OK; race não exercitada) | Sem teste de concorrência que prove serialização | **ID-278** (novo) |
| **191** | `swr_init()` retorno não checado + leak de contextos | `leitor_escritor_arquivos.cpp:92-98` | 8f690c0 | `fuzz_leitor.cpp` toca o caminho; `swr_init` ~inalcançável por fuzz de arquivo | **Ausente** (ramo de falha não atingível pela suite) | Sem teste do branch de falha; leak exige Valgrind/ASan (não rodado p/ este path) | **ID-279** (novo) |
| **192** | `MiniPainel*` raw → `std::unique_ptr` (leak no dtor) | `janela_principal.cpp` (Impl) | dffb236 | **Nenhuma** referência a `MiniPainel` em `tests/` | **Ausente** | Zero cobertura; ciclo abrir/fechar modo-mini não testado | **ID-280** (novo) |

### 2.1 — ID-188 — avcodec_find_decoder nullptr → cobertura INDIRETA

**O que foi corrigido.** Codec desconhecido faz `avcodec_find_decoder()` retornar `nullptr`; passá-lo a `avcodec_alloc_context3`/`parameters_to_context`/`open2` = UB. O fix adiciona `if (!codec) { avformat_close_input; return {}; }` (linhas 63–67) e também checa `avcodec_alloc_context3` retornando `nullptr` (linhas 68–72).

**Evidência de cobertura.** `tests/fuzz_leitor.cpp` instancia `LeitorEscritorArquivos` e chama `carregarAudio(tempPath)` com um arquivo de bytes arbitrários vindos do fuzzer. Um input que o FFmpeg reconhece como container mas com codec não suportado *pode* atingir o ramo `if(!codec)`. Porém: (1) é **não-determinístico** — depende do corpus do fuzzer encontrar tal arquivo; (2) o smoke de T03/T11 roda poucas iterações; (3) **nenhuma asserção** verifica que o retorno foi `{}` por essa razão específica (o fuzzer só busca crash). Não há `tdd_`/`atdd_` que afirme o early-return.

**Gap.** Falta um teste determinístico que dê a `carregarAudio()` um arquivo cujo codec não tenha decoder e afirme `retorno.empty()` sem crash. → **ID-277**.

### 2.2 — ID-190 — pimpl_->ativa não-atômico → cobertura INDIRETA

**O que foi corrigido.** `bool ativa` lido por `processarAudio` (worker `QtConcurrent`) e escrito por `iniciarSessao`/`pararSessao` (main thread) = data race / UB. Trocado por `std::atomic<bool> ativa{false}` (`foundation.cpp:116`); acessos por load/store implícitos (`:438` `if(!pimpl_->ativa) return;`, `:536` `= true`, `:545` `= false`, `:560` `return`).

**Evidência de cobertura.** `test_foundation.cpp::tdd_processarAudio_AbaixoDoLimiarNaoEmiteNemCrasha` (linhas 262–289) arma `iniciarSessao()` (seta `ativa`), emite `amostrasProntas`, verifica que abaixo do limiar de 3s não há emissão nem crash, e que após `pararSessao()` `estaAtiva()==false`. Isso cobre o **contrato de estado** de forma determinística e single-thread.

**Gap.** A correção do ID-190 é especificamente sobre **concorrência** (leitura no worker vs. escrita na main thread). Não há teste que dispare múltiplas threads contra `iniciar/parar` enquanto `processarAudio` lê `ativa`. O atomic remove o UB, mas a suite não prova ausência de race. Observação honesta de testabilidade já documentada em `test_foundation.cpp:244-261`: o worker depende de `SupressorRuido` (RNNoise) e `ProcessadorVAD` concretos não-injetáveis, então o caminho ponta-a-ponta do worker é flaky com áudio sintético. Um teste de race deve, portanto, mirar a **flag** diretamente (ex.: TSan sobre N threads chamando `iniciarSessao`/`pararSessao`/`estaAtiva`), não o pipeline completo. → **ID-278**.

### 2.3 — ID-191 — swr_init falha + leak → cobertura AUSENTE

**O que foi corrigido.** `swr_init()` sem checagem → `swr_convert` sobre contexto inválido (silêncio/crash) e `swr_ctx`/`codec_ctx`/`fmt_ctx` não liberados em falha (leak). Fix: `if (swr_init(swr_ctx) < 0) { swr_free; avcodec_free_context; avformat_close_input; return {}; }` (linhas 92–98).

**Evidência de cobertura.** Apenas `fuzz_leitor.cpp` exercita `carregarAudio`. O ramo de falha de `swr_init` é praticamente **inalcançável por fuzzing de arquivo** — `swr_init` só falha com parâmetros de resample inválidos, que aqui são fixos (saída 16 kHz mono FLT) ou derivados de um codec já aberto com sucesso. Logo o branch de erro nunca é executado pela suite.

**Gap.** Dois gaps: (1) **branch de falha** de `swr_init` sem cobertura — difícil de provocar por dados; candidato a refactor de testabilidade (injetar um "resampler factory" fake que force falha) ou a teste de nível mais baixo; (2) **ausência de prova de não-leak** — o vazamento de contextos exige **Valgrind/LeakSanitizer** sobre o path de erro, e a auditoria dinâmica (A05) ainda não foi materializada. → **ID-279** (cobre o branch + marca dependência de A05 para o eixo leak).

### 2.4 — ID-192 — MiniPainel leak → cobertura AUSENTE

**O que foi corrigido.** Membro `MiniPainel* miniPainel` (raw, não-owning, sem responsável pela deleção) → dtor `=default` da `JanelaPrincipal` descartava o ponteiro sem `delete` = leak. Fix: `std::unique_ptr<MiniPainel>` com `make_unique`; `connect()` passa `.get()`; acessos `->` inalterados (`dffb236`).

**Evidência de cobertura.** **Nenhuma.** `grep -niE "minipainel|alternarModoMini|modoMini"` em `tests/*.cpp` retorna **zero** resultados. `test_frontend.cpp` exercita páginas de configuração, DoctorLock, combos de engine — mas nunca instancia/alterna o `MiniPainel`. O ciclo "abrir modo-mini → fechar → reabrir → destruir janela" não é testado.

**Gap.** Zero cobertura do componente e do ciclo de vida. Marcado no `TODO.md` como `🔍 Pendente verificação`. → **ID-280** (teste de smoke do ciclo de vida do MiniPainel + ausência de leak via ASan/LSan quando A05 rodar).

### 2.5 — Conclusão da Parte 2 (quitação da dívida)

A premissa do `TODO.md` — "Auditoria deve provar cobertura retroativa **ou** abrir novos IDs de teste" — resolve-se assim:

- **Provar cobertura retroativa:** **não foi possível** para 3 dos 4 (190 indireta de contrato mas não de race; 191 e 192 ausentes; 188 só indireta por fuzz). Declarar "coberto" seria maquiar o livro (anti-padrão explícito do mandato).
- **Abrir novos IDs de teste:** **executado.** IDs **277–280** abertos no `TODO.md` (ver Parte 4 e diff aplicado), um por fix, com a forma de teste recomendada e a dependência de A05 (Valgrind) onde o eixo é leak/UB.

**Nota de severidade (sem inflar nem minimizar, [[AUDITORIAS]]):** os fixes são *corretos* — o risco residual é de **regressão futura sem rede de proteção**, não de bug ativo. Por isso os 4 IDs de teste são **🟠 IMPORTANTE** (dívida de qualidade/regressão), não 🔴 CRÍTICO. Nenhum dos 4 reabre o defeito original.

---

# PARTE 3 — Estado de conformidade geral

### 3.1 Segurança (perímetro e dados)

| Controle | Fonte | Estado |
|---|---|---|
| Superfície de rede zero (zero-cloud) | T09 | ✅ PASS — nenhuma porta aberta pela app |
| Segredos no repo/histórico | T08 | ✅ PASS — 0 |
| SQLi / queries parametrizadas | T10 | ✅ PASS |
| CVE/SCA dependências | T05 | ✅ PASS — 0 CVE no escopo; SBOM gerado |
| Permissões de arquivo 0600 | T16 → ID-274 | ✅ Fechado |
| Isolamento PII no SQLite | T06 | ✅ PASS COM RESSALVA (resíduo de heap — Baixo) |
| `RAND_bytes` em material de chave | **ID-236 (TODO)** | 🔴 **ABERTO** — DEK/salt/chave-mestra/seed sem checar retorno → entropia silenciosamente falha pode tornar chave previsível protegendo TODA a base. **Mais severo que o IV do ID-170.** |
| HKDF sem salt | **ID-170 (TODO)** | 🟡 Parcial — IV corrigido (3466b2b); HKDF sem salt ainda pendente (chave AES determinística por senha) |
| Banco novo abre com qualquer senha | **ID-172 (TODO)** | 🟠 ABERTO — `kek_check` só após 1ª escrita; senha vazia não rejeitada |

### 3.2 LGPD / privacidade

| Controle | Fonte | Estado |
|---|---|---|
| Anonimização antes de log | CLAUDE.md ID-149/151 | ✅ implementado (Logger com anonimizador injetado) |
| Expurgo seguro (`secure_delete`+`VACUUM`) | CLAUDE.md ID-152 | ✅ implementado |
| Clipboard não arquiva PII (`passwordManagerHint`) | T13 | ✅ PASS (com restauro ~400ms) |
| PCM de voz sob `SecureBuffer` (zeroing) | CLAUDE.md ID-176/233/275 | ✅ implementado |
| UI de revogação de embedding (art.18 VI) | ID-270 | ✅ Fechado (Aba Privacidade) |
| **Bloco documental LGPD** (RoPA, base legal, ToS/PP, DPIA) | **ID-217–223 (TODO)** | 🟠 **ABERTO** — controles técnicos existem, mas a **documentação de compliance regulatório está integralmente ausente** (achado da auditoria 2026-05-28). Para produto que processa dado de saúde, é bloqueante de release. |
| DoctorLock persiste embedding+nome cifrado | **ID-18 (TODO)** | 🔴 ABERTO (CRÍTICA) — fluxo central de captura biométrica não fechado |

### 3.3 Qualidade / arquitetura

| Eixo | Fonte | Estado |
|---|---|---|
| Direção de camadas | A09 | FAIL controlado (Foundation→concretos, mitigado por DIP runtime) |
| DIP no header da Foundation | A02 | ✅ PASS (100% portas) |
| God-class JanelaPrincipal | A02/A07 | 🟠 PARTIAL — Fase 2 ID-185 (View/Controller) adiada; CE alto |
| `std::expected` por domínio | A18 | ✅ majoritário; 2 gaps cirúrgicos + 1 fail-open em `inicializar` |
| Cobertura de testes | T01 | 🟠 53,0% / 64,8% — meta ≥70% NÃO atingida |
| Fuzzing | T03/T11 | ✅ harnesses verdes (smoke) |
| Análise dinâmica (Valgrind/ASan sistemática) | A05 | ⏳ **não materializada** — lacuna p/ provar não-leak de 191/192 |

---

# PARTE 4 — Itens abertos de alta prioridade

Consolidado do `TODO.md` + achados que geraram IDs. Ordenado por severidade. Nenhum 🔴 sem dono/plano.

### 🔴 CRÍTICO (bloqueiam 1.0)

| ID | Achado | Plano de remediação | Re-teste |
|---|---|---|---|
| **236** | `RAND_bytes` não checado em material de chave (DEK `:191`, salt Argon2 `:150`, chave-mestra, seed `:296`) | Checar `RAND_bytes(...) != 1` → fail-secure (abortar geração; nunca prosseguir com material previsível) | TDD com fake de RNG forçando falha → operação retorna `unexpected(...)` |
| **170** | HKDF sem salt (chave AES determinística por senha) | Introduzir salt persistido + validar `EVP_KDF_derive`; cuidado migração KEK-invariante | TDD de derivação + teste de migração de banco legado |
| **18** | DoctorLock não persiste embedding+nome cifrado (captura biométrica central) | Fechar fluxo de captura 5s → embedding → persistência cifrada | ATDD do DoctorLock ponta-a-ponta |
| **217–223** | Bloco documental LGPD ausente (RoPA, base legal, DPIA, ToS/PP) | `compliance-legal` produz os artefatos regulatórios | Revisão de compliance (Cláudio/CLO) |

### 🟠 IMPORTANTE

| ID | Achado | Plano | Origem |
|---|---|---|---|
| **172** | Banco novo abre com qualquer senha; senha vazia aceita | `kek_check` obrigatório; rejeitar senha vazia | Auditoria 2026-05-27 |
| **189** | DoctorLock calibra com capturador já em uso (singleShot sobre buffer vazio) | API de calibração que pausa o pipeline / checar `estaAtiva()` | Auditoria 2026-05-27 |
| **193** | `QFutureWatcher` de hardware dangling (`new` a cada 2s, lambda captura `this`) | unique_ptr/parent + cancelar no dtor; **mesma classe de bug de ciclo de vida dos fixes 190/192** | Auditoria 2026-05-27 |
| **202** | `gerenciador_modelos` download e2e não exercitado (resume/throttle/checksum) | ATDD de download | — |
| **277–280** | **Cobertura retroativa 188/190/191/192** (abertos por este A10) | ver Parte 2 | **A10** |
| **A04/A05** | Auditorias QA C++ (Rule5/0, RAII) e dinâmica (clang-tidy+Valgrind) não materializadas | Rodar; A05 fecha o eixo leak de 191/192/193 | dossiê |
| **T01** | Cobertura abaixo de 70% | Subir lib testável de 64,8%→70% (priorizar paths críticos) | T01 |

### 🟢 COSMÉTICO

- Promover Parte 1 deste A10 a `00_indice_mestre.md` dedicado.
- A02: remover 2 includes mortos; mover 1 Middleware concreto da UI.
- T13: verificar retorno de `authenticate()` (falha silenciosa, não de segurança).

### Novos IDs de teste abertos por este relatório

| ID | Alvo | Forma de teste recomendada |
|---|---|---|
| **277** | ID-188 — codec sem decoder | TDD determinístico: `carregarAudio()` de arquivo com codec não suportado → `retorno.empty()`, sem crash |
| **278** | ID-190 — race da flag `ativa` | TDD de concorrência (TSan): N threads em `iniciarSessao`/`pararSessao`/`estaAtiva` sem UB; mirar a flag, não o pipeline |
| **279** | ID-191 — branch de falha `swr_init` + não-leak | TDD do branch de erro (resampler factory fake) + prova de não-leak via Valgrind/LSan (dep. A05) |
| **280** | ID-192 — ciclo de vida MiniPainel | Smoke do ciclo abrir/fechar/reabrir/destruir + não-leak via ASan/LSan (dep. A05) |

---

# PARTE 5 — Decisão de prosseguir / Gate para 1.0

## Parecer: **NO-GO para 1.0 (BLOQUEADO)**

O dossiê de auditoria está **coeso, honesto e majoritariamente verde no perímetro auditado** (rede, segredos, SQLi, CVE, permissões, fuzzing). A dívida de TDD dos fixes 188/190/191/192 foi **quitada de forma honesta**: não declarei cobertura que não existe; abri os 4 IDs de teste (277–280). Isso satisfaz a condição do `TODO.md` e a decisão do líder.

**Porém, o release 1.0 NÃO está liberado**, por gates objetivos:

### Gates BLOQUEANTES (precisam fechar antes do 1.0)

1. **🔴 ID-236 — `RAND_bytes` não checado em material de chave.** Para um produto de transcrição médica com criptografia obrigatória (CLAUDE.md), entropia que pode falhar silenciosamente e tornar a DEK/salt/chave-mestra previsíveis **compromete toda a base cifrada**. É o achado mais severo aberto. **Bloqueante absoluto.**
2. **🔴 ID-170 — HKDF sem salt.** Chave AES determinística por senha enfraquece a cripto. Bloqueante (com cuidado de migração KEK-invariante).
3. **🔴 ID-18 — DoctorLock não fecha a persistência do embedding biométrico.** Fluxo central do produto incompleto.
4. **🔴 ID-217–223 — bloco documental LGPD ausente.** Produto que processa dado de saúde **não pode** ir a 1.0 sem RoPA, base legal, DPIA e ToS/PP. Bloqueante regulatório (parecer do CLO obrigatório).

### Gates de QUALIDADE (recomendado fechar; decisão do líder se algum vira waiver)

5. **🟠 Cobertura < 70% (T01)** e **A04/A05 não materializadas** — sem a auditoria dinâmica (Valgrind), o eixo de leak dos fixes 191/192/193 fica sem prova objetiva. Os IDs 277–280 dependem disso.
6. **🟠 ID-172, 189, 193, 202** — bugs de ciclo de vida/estado e gaps de e2e.

### Recomendação ao líder supremo (petrus)

Sequência sugerida para destravar o 1.0, em ordem de risco:

1. **Onda de segurança cripto:** ID-236 → ID-170 → ID-172 (todos com TDD red→green, agora obrigatório).
2. **Fechar fluxo biométrico:** ID-18, ID-189.
3. **Rede de regressão:** materializar A05 (Valgrind/clang-tidy), executar IDs 277–280, subir cobertura a ≥70%.
4. **Compliance regulatório:** ID-217–223 via `compliance-legal`, parecer do CLO.
5. **Limpeza arquitetural** (não-bloqueante): Fase 2 do ID-185 (quebrar JanelaPrincipal), `00_indice_mestre.md`.

> **Decisão final é do líder.** Este parecer é técnico. Se o líder optar por *waiver* de algum gate de qualidade (5–6) para um beta interno, é prerrogativa dele — mas os gates 1–4 (🔴) **não** comportam waiver para um 1.0 público de software médico, e o auditor interno registra isso formalmente.

---

## Anexo — Evidências e rastreabilidade

- Commits auditados: `8f690c0` (188/190/191), `dffb236` (192), `d94fdd6` (registro da dívida), `b38d212` (marcação na tabela).
- Código verificado (working tree, somente leitura):
  - `src/backend/leitor_escritor_arquivos.cpp:62-98` (188, 191)
  - `src/foundation/foundation.cpp:116,438,536,545,560` (190)
  - `src/frontend/janela_principal.cpp` Impl (192)
- Testes inspecionados: `tests/fuzz_leitor.cpp`, `tests/test_backend.cpp:697-758`, `tests/test_foundation.cpp:262-289` (+ nota de testabilidade 244-261), `tests/test_frontend.cpp` (ausência de MiniPainel confirmada por grep).
- Estado da suite no commit dos fixes: "28/28 suites passando" (msg de `8f690c0`/`dffb236`); T01 (2026-06-02) reporta 38 testes CTest 100% passando.
- Novos itens de trabalho: IDs 277–280 no `TODO.md`.
