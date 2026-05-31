# T06 — Auditoria de Integração: DBus FakeInput (InjetorTexto) × SQLite (GerenciadorBanco)

**Data:** 2026-05-30
**Auditor:** security-engineer (AppSec)
**Onda/Tarefa:** W4 / T06 — "DBus FakeInput + SQLite"
**Categoria OWASP/CWE de referência:** A01:2021 Broken Access Control (isolamento de PII), A09:2021 Security Logging Failures, CWE-212 (Improper Removal of Sensitive Information), CWE-532 (Insertion of Sensitive Information into Log File), CWE-359 (Exposure of Private Information).

> **Nota de escopo.** A tarefa foi listada como "DBus FakeInput + SQLite **Hurl**". **Hurl** é uma ferramenta de teste de APIs **HTTP** — inaplicável a um aplicativo desktop 100%-offline e zero-cloud (CONTRACT.md §Zero-Cloud). T06 foi reinterpretado, conforme orientação, como **auditoria de integração** entre `InjetorTexto` (DBus `org.kde.KWin.FakeInput`, ID-40) e `GerenciadorBanco` (SQLite cifrado, ID-07/26): verificar **wiring**, **isolamento de dados** (PII injetada não vaza ao SQLite em claro) e **conformidade LGPD do clipboard**.
>
> Há sobreposição parcial com [`T13_dbus_audit.md`](T13_dbus_audit.md), que auditou o **protocolo DBus FakeInput** em si (autenticação, escape de keycode, privilege escalation, DoS). T06 **não duplica** o T13: foca exclusivamente no eixo **integração/fronteira InjetorTexto↔SQLite** e no fluxo de dados PII entre os dois componentes. Os veredictos são consistentes entre os dois relatórios.

**Arquivos lidos na íntegra:**
- `src/middleware/injetor_texto.cpp` (120 linhas)
- `include/middleware/injetor_texto.hpp` (50 linhas)
- `src/backend/gerenciador_banco.cpp` (636 linhas)
- `tests/test_injetor_texto.cpp` (52 linhas)
- `src/frontend/janela_principal.cpp` (trecho do consumidor de `novaTranscricao`, linhas 550-915)
- `src/foundation/foundation.cpp` (ponto de `emit novaTranscricao`, linha 278)

---

## Sumário executivo

| Eixo auditado | Resultado |
|---|---|
| **Status de wiring** | InjetorTexto é **STANDALONE** (sem caller em produção) |
| **Isolamento de dados (PII injetada não chega ao SQLite em claro)** | **PASS** |
| **LGPD do clipboard** | **PASS COM RESSALVA** (hint+restauro corretos; resíduo de heap não-zerado — Baixo) |
| **Gap de teste crítico** | **NÃO** (gaps existem, mas nenhum bloqueante; ver §D) |
| **Veredicto geral** | **PASS COM RESSALVAS** — nenhum achado de Alta/Crítica no eixo de integração |

**Frase-chave:** Não existe caminho de código pelo qual o texto manipulado pelo `InjetorTexto` chegue ao `GerenciadorBanco`. Os dois componentes **nunca se referenciam** — o isolamento é garantido pela **ausência de wiring**, não por um controle ativo. Toda persistência de PII no SQLite ocorre por um fluxo **independente** (`Foundation::novaTranscricao` → `salvarSegmento`), sempre cifrada com DEK (AES-256-GCM). O texto que transita pelo `InjetorTexto` é **efêmero** (vive apenas no clipboard do SO, com hint `secret` e restauro temporizado).

---

## A) Status de wiring — STANDALONE

### Evidência

- `grep -rn "InjetorTexto\|injetarTexto"` em `src/foundation/` e `src/frontend/`: **0 ocorrências** (exit 1).
- `grep -rn` em **todo** o `src/` (fora do próprio `injetor_texto.cpp`): **0 ocorrências** de instanciação ou chamada.
- `src/main.cpp` (composition root): **não** instancia `InjetorTexto`.
- **Nenhuma porta** `IInjetorTexto`/`IInjetor*` em `include/foundation/` — o componente não é exposto à camada de aplicação.
- Build: `CMakeLists.txt:211` (source) + `:281` (header) — **compilado** no binário; `tests/CMakeLists.txt:58` — **testado**. Ou seja: o código existe e é exercido por testes, mas **não é alcançável em runtime de produção**.

### Conclusão

`InjetorTexto` está **compilado mas não wired** ao pipeline. Confirma o estado do **ID-40** ("InjetorTexto via FakeInput + clipboard") como componente implementado e validado isoladamente, **pendente de integração** ("falta wiring"). A função pretendida — colar a transcrição no campo de texto ativo de **outro** aplicativo (editor de prontuário externo) — não está ligada ao sinal `Foundation::novaTranscricao` nem a nenhum gatilho de UI.

> **Implicação de segurança positiva (transitória):** enquanto standalone, a superfície de ataque do `InjetorTexto` em produção é **zero** (código morto em runtime). O achado de DoS por tamanho ilimitado documentado no T13 (B3/D1) **não é explorável hoje** justamente por não haver caller. Isso **não** dispensa o fix — vira pré-requisito de segurança **antes** do wiring (ver §Recomendações).

---

## B) Isolamento de dados — PASS

**Pergunta auditada:** o texto que o `InjetorTexto` injeta via clipboard passa pelo `GerenciadorBanco`? Se sim, cifrado? Se não, é efêmero?

### Evidência

1. **Nenhum acoplamento de código.** `grep` por arquivos que mencionem `InjetorTexto` **e** (`GerenciadorBanco`|`salvarSegmento`) simultaneamente: **0 arquivos**. Os componentes nunca coexistem num mesmo translation unit.

2. **O `InjetorTexto` não tem dependência de persistência.** Includes de `injetor_texto.cpp` (linhas 1-8): `QClipboard`, `QDBusError`, `QDebug`, `QGuiApplication`, `QMimeData`, `QTimer`. **Nenhum** header de `backend/`, `IRepositorio*` ou SQLite. A única "saída" do texto é `clip->setMimeData(mime)` (`injetor_texto.cpp:88`) — o clipboard do SO.

3. **A persistência no SQLite tem origem totalmente independente.** O texto transcrito é persistido por outro fluxo:
   - `src/foundation/foundation.cpp:278` → `emit novaTranscricao(seg)`
   - `src/frontend/janela_principal.cpp:556` → conecta o sinal e faz `cursor.insertText(seg.texto + "\n")` (exibição na UI interna, linha 589) e marca `sessaoSuja_` para backup.
   - A gravação real chama `IRepositorioSegmentos::salvarSegmento` (referenciado em `janela_principal.cpp:804`), que em `gerenciador_banco.cpp:486-516` **sempre cifra** o texto com a DEK antes do `INSERT`:
     ```
     auto textoEncR = criptoDek_->criptografarTexto(texto);   // AES-256-GCM (ID-237/118)
     if (!textoEncR) { ... return std::unexpected(ErroDb::CifraFalhou); }  // fail-secure
     q.addBindValue(textoEnc);  // BLOB cifrado, nunca o texto claro
     ```

4. **O SQLite nunca recebe texto em claro de saúde** (PII médica). Colunas de conteúdo são todas `*_enc` (BLOB cifrado): `texto_enc`, `titulo_enc`, `nome_medico_enc`, `display_name_enc`, `audio_ref_enc`, `dek_enc`. As únicas colunas em claro são metadados técnicos justificados no RIPD: `data` (timestamp ISO8601, necessário para o expurgo por retenção ID-47, `gerenciador_banco.cpp:89-95`), `falante` (ID opaco tipo "MEDICO"/"PACIENTE_1", não-PII) e `titulo`/`chave` (gravados **vazios**; o conteúdo real vai em `titulo_enc`, `gerenciador_banco.cpp:339`).

### Conclusão

**O texto do `InjetorTexto` é estritamente efêmero.** Vive apenas no clipboard do SO durante a janela de colagem (≈400 ms, `kRestaurarDelayMs`), depois é substituído pelo conteúdo original (ou limpo). **Não há rota** desse texto para o `GerenciadorBanco`. A persistência de PII no SQLite é um **fluxo paralelo e independente**, **sempre cifrado** (AES-256-GCM com DEK por sessão) e **fail-secure** (falha de cifra → `unexpected(CifraFalhou)`, nunca grava BLOB vazio mascarando perda — ID-237/118).

**Isolamento de dados: PASS.**

> **Nota de defense-in-depth.** O isolamento atual é por **ausência de acoplamento**, não por um *boundary* declarado. Quando o ID-40 for wired, surgirá um ponto onde o **mesmo** `SegmentoTranscricao::texto` poderá ser (a) cifrado e persistido **e** (b) entregue ao `InjetorTexto`/clipboard. Esse será o momento de garantir que as duas saídas continuem desacopladas e que o caminho do clipboard mantenha os controles LGPD da §C. Recomenda-se que o wiring passe por uma **porta Foundation** (`IInjetorTexto`) — hoje inexistente — para manter o Frontend↔Middleware sob DIP e tornar o ponto de injeção testável/auditável.

---

## C) LGPD do clipboard — PASS COM RESSALVA

### C1 — Hint `x-kde-passwordManagerHint: secret` aplicado — PASS

**Evidência:** `injetor_texto.cpp:86-87` (na colagem) **e** `:112-113` (reaplicado no restauro).

O `QMimeData` da colagem é marcado com `x-kde-passwordManagerHint = "secret"` (`:86-87`), instruindo o **klipper** (gerenciador de clipboard do KDE) a **não arquivar** a PII médica no histórico persistente. Crucialmente, o **restauro** (`restaurarClipboard`) **reaplica o mesmo hint** ao conteúdo restaurado (`:112-113`), com comentário explicando que um `setText()` cru perderia o hint e o klipper arquivaria o conteúdo restaurado. **Correto** — fecha o vazamento tanto na ida quanto na volta. Alinhado ao aprendizado ID-40 / ID-182 do CLAUDE.md.

### C2 — Clipboard restaurado após injeção — PASS

**Evidência:** backup no início da rajada `injetor_texto.cpp:78-81`; restauro agendado `:96-97`; timer single-shot 400 ms `:39-42`; limpeza da cópia em memória `:117`; destrutor força restauro pendente `:46-48`.

- Backup do conteúdo original capturado **apenas no início de uma rajada** (`!m_restaurePendente`, `:78`), evitando capturar a própria PII como "conteúdo original" — correto.
- `QTimer` single-shot de 400 ms restaura o clipboard; **rajadas reiniciam o timer** (`:97`) preservando o backup original — correto.
- Se o backup estava vazio, `clip->clear()` (`:103`); senão repõe com o hint `secret` (`:110-114`).
- A cópia em memória `m_clipboardBackup` é limpa após o restauro (`:117`).
- **Destrutor** força o restauro se houver pendência (`:46-48`) — evita PII órfã no clipboard se o objeto morrer com o timer ativo. **Fail-safe correto.**

### C3 — Texto injetado poderia ficar em log ou banco? — PASS

**Banco:** já coberto em §B — **não há rota** ao SQLite.

**Log:** os 4 pontos de log do `InjetorTexto` (`grep qDebug/qInfo/qWarning/qCritical`) são **apenas mensagens de estado**, **nunca** incluem o texto injetado:
- `:33` `qInfo() << "InjetorTexto: FakeInput detectado e autenticado..."`
- `:35` `qWarning() << "InjetorTexto: FakeInput indisponível —" << ...lastError().message()`
- `:55` `qWarning() << "InjetorTexto: injeção indisponível (FakeInput ausente)."`
- `:72` `qWarning() << "InjetorTexto: clipboard indisponível."`

Nenhum interpola `texto`, `m_clipboardBackup` ou conteúdo do `QMimeData`. **Sem vazamento de PII por log** (CWE-532 não presente). Como reforço de defesa-em-profundidade, o projeto roteia `qXxx` pelo `Logger` com `AnonimizadorLGPD` injetado (ID-151), de modo que mesmo um log acidental de PII seria anonimizado antes de `stderr`/arquivo — mas aqui o componente já não emite o conteúdo.

### C4 — RESSALVA (Baixo): resíduo de PII em heap não-zerado

**Evidência:** `m_clipboardBackup` é um `QString` comum (`injetor_texto.hpp:48`); o `texto` trafega como `const QString&` (`:35`) e é copiado para `QMimeData::setText` (`injetor_texto.cpp:85`).

O `.clear()` em `:117` encurta a `QString`, mas **não garante zeroing** do buffer subjacente (`QString` é copy-on-write; o buffer liberado pode permanecer no heap do processo até reuso pelo allocator). O mesmo vale para o buffer interno do `QMimeData` entregue ao clipboard. Isso contraria a regra interna **"Zeroing antes de destruir"** (`feedback_lgpd_pii.md`), que o projeto já cumpre em outros pontos via `SecureBuffer` (commit `5dee9c5`) e `cleanseQString` (`gerenciador_banco.cpp:60-65`, com `OPENSSL_cleanse`).

**Severidade: Baixa.** A PII já transita em **claro pelo clipboard do SO por design da feature** (a colagem em app externo exige isso); o resíduo em heap **do próprio processo** é um vazamento secundário, de blast radius menor (exige leitura de memória do processo — atacante local com acesso já elevado). Mas, como o projeto declara padrão mais estrito, fica registrado como hardening pendente. **Idêntico ao achado B2/observação do T13** — não é novo, apenas confirmado pelo eixo de integração.

### Conclusão

**LGPD do clipboard: PASS COM RESSALVA.** Os dois controles essenciais (hint `secret` consistente em ida e volta; restauro temporizado com fail-safe no destrutor) estão **corretos e completos**. A ressalva é o resíduo de heap não-zerado (Baixo), comum a `m_clipboardBackup`, ao `texto` de entrada e ao buffer do `QMimeData`.

---

## D) Cobertura de testes — sem gap crítico

`tests/test_injetor_texto.cpp` (4 testes, todos `tdd_*`):

| Teste | Cobre | Avaliação |
|---|---|---|
| `tdd_construtorEstavel` | construção não crasha (com/sem FakeInput) | OK |
| `tdd_disponivelEhIdempotente` | `disponivel()` estável entre chamadas | OK |
| `tdd_textoVazioEhNoOp` | `injetarTexto("")` é no-op (guarda `isEmpty`, `:52`) | OK — happy path de borda |
| `tdd_injecaoSemBackendEhNoOp` | backend ausente → no-op sem efeito colateral | OK — **caso DBus indisponível coberto** |

**Caso "DBus indisponível":** **COBERTO** por `tdd_injecaoSemBackendEhNoOp` (`:41-48`), que faz `QSKIP` quando o FakeInput está vivo (para não digitar Ctrl+V real e poluir o clipboard da sessão de dev — efeito colateral de sistema, ver aprendizado ID-40) e, quando ausente, valida o retorno cedo com `qWarning` sem tocar clipboard/DBus.

**Happy path (injeção real):** **NÃO testado automaticamente** — por **decisão deliberada e correta** documentada no cabeçalho do arquivo de teste (`:1-11`): num ambiente com FakeInput vivo, a injeção digitaria Ctrl+V na janela ativa e mexeria no clipboard real, um efeito colateral inaceitável em CI. A colagem real é validada **manualmente**. Esta é a abordagem certa para um componente que aciona input de sistema; forçar o happy path em CI seria pior.

### Gaps (nenhum bloqueante)

1. **Restauro do clipboard não tem teste unitário.** `restaurarClipboard` (lógica de backup/restore + reaplicação do hint) é o coração do controle LGPD e **não é exercida** pela suite (depende de FakeInput vivo). Mitigável **sem** sistema real: a lógica de restauro (capturar backup → repor com hint / `clear`) poderia ser testada injetando um clipboard de teste ou extraindo a decisão pura (vazio→clear, não-vazio→repor-com-hint) para uma função testável. **Severidade do gap: Média** (controle LGPD central sem cobertura automatizada), porém **não crítico** (validado manualmente; componente standalone).
2. **Ausência de validação de tamanho não tem teste** — coerente, pois o controle **ainda não existe** (achado B3/D1 do T13). Quando o limite for adicionado, deve vir com teste do truncamento.
3. **Hint `secret` no `QMimeData` não é verificado** por asserção (ex.: inspecionar `clip->mimeData()->data("x-kde-passwordManagerHint")`). Verificável sem FakeInput, pois é só manipulação de `QClipboard`/`QMimeData`. **Severidade: Baixa.**

**Gap de teste crítico: NÃO.** Há gaps de qualidade (restauro/hint sem cobertura automatizada), mas nenhum bloqueante — a decisão de validar a injeção real manualmente é apropriada, e o componente é standalone.

---

## Veredicto geral

# PASS COM RESSALVAS

**Nenhum achado de Alta/Crítica no eixo de integração InjetorTexto↔SQLite.**

| # | Achado | Severidade | Categoria | Status |
|---|---|---|---|---|
| T06-1 | InjetorTexto standalone (sem wiring em produção) | Informativa | Arquitetura / estado ID-40 | esperado |
| T06-2 | Isolamento PII clipboard↔SQLite por ausência de acoplamento | PASS | A01 / CWE-359 | OK |
| T06-3 | Hint `secret` + restauro do clipboard corretos (ida e volta) | PASS | LGPD / CWE-212 | OK |
| T06-4 | Sem PII em log do injetor | PASS | A09 / CWE-532 | OK |
| T06-5 | Resíduo de PII em heap não-zerado (`m_clipboardBackup`/`texto`/`QMimeData`) | Baixa | LGPD / CWE-212 | hardening pendente |
| T06-6 | Restauro do clipboard sem teste unitário automatizado | Média (gap) | Qualidade/teste | pendente |
| T06-7 | (herdado T13) Sem limite de tamanho antes do clipboard | Média | DoS / CWE-770 | pré-req de wiring |

### Achados (formato AppSec)

#### [Baixa] T06-5 — Resíduo de PII em heap não-zerado no caminho do clipboard
- **Arquivo:** `include/middleware/injetor_texto.hpp:48` (`QString m_clipboardBackup`); `src/middleware/injetor_texto.cpp:35,85,117`.
- **Categoria:** CWE-212 (Improper Removal of Sensitive Information Before Storage or Transfer) / regra interna "Zeroing antes de destruir" (`feedback_lgpd_pii.md`).
- **Descrição:** `m_clipboardBackup`, o `texto` de entrada e o buffer do `QMimeData` são `QString`/Qt containers comuns; `.clear()` não zera o buffer subjacente (COW). PII médica pode residir no heap do processo até reuso.
- **Impacto:** Vazamento secundário (memória do próprio processo). Blast radius baixo — exige leitura de memória do processo por atacante local já privilegiado. A PII já vive em claro no clipboard do SO por design da feature.
- **Fix (quando wirar):** usar buffer com limpeza explícita (padrão `SecureBuffer` do projeto, commit `5dee9c5`) ou aplicar `cleanseQString`/`OPENSSL_cleanse` (já usado em `gerenciador_banco.cpp:60-65`) sobre `m_clipboardBackup` em `restaurarClipboard` e no destrutor.
- **Defense in depth:** manter o restauro temporizado curto (já feito); minimizar o lifetime da cópia.

#### [Média] T06-6 — Controle LGPD central (restauro do clipboard) sem teste automatizado
- **Arquivo:** `tests/test_injetor_texto.cpp` (cobertura); alvo `src/middleware/injetor_texto.cpp:100-119`.
- **Categoria:** Cobertura de teste de controle de segurança/privacidade.
- **Descrição:** `restaurarClipboard` (backup→repor-com-hint/`clear`) é o mecanismo que impede PII de persistir no clipboard, mas não tem teste unitário (exigiria FakeInput vivo).
- **Fix:** extrair a decisão pura (vazio→`clear`; não-vazio→repor com hint) e/ou testar a manipulação de `QClipboard`/`QMimeData` diretamente (não requer FakeInput); assertar que o `QMimeData` reposto carrega `x-kde-passwordManagerHint=secret` (cobre também o gap D-3). Manter a injeção real como validação manual.
- **Verificação:** novo `tdd_restauroRepoeBackupComHintSecret` + `tdd_restauroLimpaQuandoBackupVazio`.

### Pré-requisitos de segurança ANTES do wiring (ID-40)

Como o componente hoje não tem caller, estes itens **não são exploráveis agora**, mas tornam-se **bloqueantes no momento do wiring**:

1. **Validar/limitar tamanho do texto** antes de `mime->setText` (achado B3/D1 do T13, CWE-770) — sem caller upstream que limite o input, o injetor é a borda; deve impor teto + truncamento.
2. **Introduzir porta Foundation `IInjetorTexto`** (≤5 métodos, ISP) para o wiring respeitar DIP Frontend↔Middleware (hoje inexistente; alinhado ao padrão de portas QObject ADR-0001 do projeto).
3. **Garantir desacoplamento das duas saídas** do `SegmentoTranscricao::texto` (persistência cifrada vs. clipboard efêmero) no ponto de wiring, preservando os controles LGPD da §C.
4. **Aplicar zeroing de heap** (T06-5) no caminho do clipboard antes de expor o componente a PII real de produção.

---

## Premissas e fora de escopo

**Premissas:**
- O protocolo `org.kde.KWin.FakeInput` e seu modelo de autenticação foram auditados em [`T13_dbus_audit.md`](T13_dbus_audit.md); T06 assume esses veredictos (autenticação correta, `sessionBus` correto, escape de keycode N/A por design clipboard).
- A cifra AES-256-GCM do `salvarSegmento`/DEK foi auditada nos eixos de SQL/cripto ([`T10_sql_audit.md`](T10_sql_audit.md) e aprendizados ID-118/237); T06 confirma apenas que **esse** é o único caminho de persistência do texto.

**Fora de escopo de T06 (coberto alhures):**
- Robustez do protocolo DBus FakeInput em si → T13.
- Injeção SQL / parameterized queries do GerenciadorBanco → T10.
- Gestão de chave KEK/DEK, Argon2id, keystore → ID-90/169/236, auditorias 2026-05-27/28.
- DoS por tamanho de clipboard (detalhe de impacto) → T13 (D1); aqui registrado apenas como pré-req de wiring.

**Regras observadas:** nenhum código-fonte foi modificado; apenas leitura e este relatório.
