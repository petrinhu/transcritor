# T13 — Auditoria de Segurança: Protocolo DBus FakeInput (KWin/Wayland)

**Componente:** `InjetorTexto` (Middleware, ID-40)
**Arquivos auditados:**
- `src/middleware/injetor_texto.cpp` (120 linhas, lido na íntegra)
- `include/middleware/injetor_texto.hpp` (50 linhas, lido na íntegra)
- `tests/test_injetor_texto.cpp` (52 linhas, contexto de cobertura)

**Auditor:** security-engineer (AppSec, foco defensivo)
**Data:** 2026-05-30 (UTC)
**Onda:** W4 / T13
**Escopo:** uso de `org.kde.KWin.FakeInput` via DBus — autenticação, sanitização/escape, privilege escalation, denial-of-service.
**Restrições da auditoria:** somente leitura; nenhuma alteração de código-fonte ou `CMakeLists.txt`.

---

## Sumário executivo

A implementação está **arquiteturalmente sólida e majoritariamente segura**. A escolha de via (clipboard + Ctrl+V sintético, em vez de keycodes evdev por caractere) é correta para Wayland/Unicode PT-BR, e os controles de LGPD (hint `x-kde-passwordManagerHint: secret` + restauro do clipboard) são adequados e aplicados de forma consistente nas duas saídas (colagem e restauro). O uso de `sessionBus()` está correto.

O único achado de severidade relevante é a **ausência total de validação de tamanho do texto** antes de entrar no clipboard (categoria D — DoS), agravada pela inexistência de validação upstream — o componente **não possui caller em código de produção** hoje (apenas testes), então não há outra camada que limite o input. Os demais achados são de baixa severidade ou observações de hardening defensivo (defense-in-depth).

**Veredicto geral: PASS COM RESSALVAS.** Nenhum achado bloqueante de Alta/Crítica. 1 achado Médio (DoS sem limite de tamanho) + 3 achados Baixos + observações. Recomenda-se tratar o achado Médio antes de wirar o componente ao pipeline de transcrição.

---

## Premissas validadas (protocolo KWin FakeInput)

A especificação do protocolo `org_kde_kwin_fake_input` ([Wayland Explorer](https://wayland.app/protocols/kde-fake-input)) determina:

1. **`authenticate(application, reason)`** recebe nome visível da aplicação e motivo. A spec o classifica como **informativo**: "The compositor might use the information to decide whether it wants to grant the request." Não há autenticação criptográfica nem token — é uma declaração de intenção que o compositor (KWin) **pode** usar como gate.
2. **"A compositor should not trust the input received from this interface"** e **"Clients should not expect that the compositor honors the requests from this interface."** — ou seja, a confiança é do lado do compositor, e o cliente deve tolerar que eventos sejam descartados.
3. A spec **não exige** `authenticate` antes de aceitar eventos no nível do protocolo; o KWin (implementação concreta) o usa como gate de conexão de fato. A ordem correta de chamada (autenticar antes de enviar teclas) está respeitada no código (ver A1).

Isso significa que `InjetorTexto` é um **cliente privilegiado** desta interface: o vetor de risco não é o protocolo conceder acesso indevido a terceiros (KWin controla isso), mas sim **o que este processo injeta** e **qual PII transita** pelo clipboard/DBus.

---

## A) AUTENTICAÇÃO

### A1 — `authenticate()` chamado antes de qualquer `keyboardKeyPress/Release` — **PASS**

**Evidência:** `injetor_texto.cpp:30-32` (authenticate no construtor) vs. `injetor_texto.cpp:64-66` (`enviarTecla` → `keyboardKeyPress/Release`).

O `authenticate` é emitido **uma vez no construtor**, sobre a conexão `sessionBus()` persistente, antes de qualquer envio de tecla. Todo `enviarTecla` ocorre dentro de `colarViaClipboard` (`injetor_texto.cpp:91-94`), que só é alcançado via `injetarTexto` após a construção. A ordenação temporal está correta e alinhada ao aprendizado registrado em CLAUDE.md (ID-40: "chamar 1× no construtor sobre `sessionBus()` persistente").

**Observação (defesa em profundidade):** `authenticate` é chamado via `m_fakeInput->call(...)` (`:30`) cujo retorno **não é verificado**. Como a spec o trata como informativo e o KWin decide o gate, um `authenticate` rejeitado faria os `keyboardKey*` subsequentes serem silenciosamente descartados pelo compositor — o texto entraria no clipboard mas o Ctrl+V não dispararia. Não é falha de segurança (fail-closed: nada é injetado indevidamente), mas é um modo de falha silenciosa. Severidade: **Informativa**.

### A2 — Motivo de autenticação claro e não-genérico — **PASS**

**Evidência:** `injetor_texto.cpp:31-32`.

```
application = "Transcritor Medico"
reason      = "Inserir texto transcrito no campo ativo"
```

Ambos descritivos e específicos ao propósito real (o `reason` pode ser exibido ao usuário pelo compositor para decisão de consentimento). Não é genérico ("test", "input", vazio). Atende à boa prática de transparência — o usuário, se o KWin expuser o prompt, entende exatamente o que o app fará.

### A3 — Conexão usa `sessionBus()` (correto) e não `systemBus()` (perigoso) — **PASS**

**Evidência:** `injetor_texto.cpp:25` — `QDBusConnection::sessionBus()`.

Correto e importante. FakeInput é um serviço **de sessão do usuário** (KWin roda na sessão do usuário logado). Usar `systemBus()` seria um erro de privilégio: o system bus é cross-usuário e roda com escopo de sistema; injetar input via system bus violaria isolamento de sessão e exigiria policy PolicyKit. O uso de `sessionBus()` confina a interface ao escopo correto (least privilege por barramento). **Sem achado.**

**Veredicto categoria A: PASS** (3/3 PASS + 1 observação informativa sobre retorno não verificado de `authenticate`).

---

## B) ESCAPE / SANITIZAÇÃO

### B1 — Texto via clipboard, não via keycodes individuais — **PASS**

**Evidência:** `injetor_texto.cpp:84-88` (clipboard) + `:91-94` (Ctrl+V sintético, apenas 4 keycodes de controle: Ctrl+V).

O texto médico **não** é convertido caractere-a-caractere em keycodes evdev — os únicos keycodes enviados são `KEY_LEFTCTRL (29)` e `KEY_V (47)` (`:12-13`), constantes fixas de controle. O conteúdo arbitrário transita exclusivamente como dado de clipboard (`QMimeData::setText`). Isso **elimina por design** a classe de injeção por keycode (dead-keys, dependência de layout, corrupção de Unicode PT-BR) e, por consequência, qualquer "injeção de sequência de teclas" derivada do conteúdo. Não há superfície de escape de keycode a sanitizar, porque o conteúdo nunca vira keycode. Excelente decisão de design.

### B2 — Zeroing/limpeza do clipboard após injeção (hint LGPD/klipper) — **PASS**

**Evidência:** hint na colagem `injetor_texto.cpp:86-87`; restauro agendado `:96-97`; hint reaplicado no restauro `:112-113`; limpeza da cópia em memória `:117`; destrutor garante restauro pendente `:46-48`.

Controle LGPD bem implementado e **consistente nas duas saídas** (este é um ponto frequentemente esquecido e aqui está correto):
- A colagem marca `x-kde-passwordManagerHint: secret` → klipper não arquiva a PII no histórico persistente.
- O restauro (`restaurarClipboard`) **reaplica o mesmo hint** ao conteúdo restaurado (`:112-113`), com comentário explicando que `setText()` cru perderia o hint e o klipper arquivaria o restaurado. Correto — fecha o vazamento de retorno.
- A cópia em memória (`m_clipboardBackup`) é limpa após o restauro (`:117`).
- O destrutor força restauro se pendente (`:46-48`) — evita PII órfã no clipboard se o objeto morrer com timer ativo.

Alinhado ao aprendizado de CLAUDE.md (ID-40) e às regras de `feedback_lgpd_pii.md`.

**Observação (defesa em profundidade — LGPD):** `m_clipboardBackup` é um `QString` comum (`injetor_texto.hpp:48`). O `.clear()` em `:117` desreferencia/encurta a string, mas **não garante zeroing do buffer subjacente** (`QString` é copy-on-write e o buffer liberado pode permanecer no heap até reuso). Para a regra interna "Zeroing antes de destruir" (`feedback_lgpd_pii.md`), o ideal seria um buffer com limpeza explícita (à la `SecureBuffer`, já usado no projeto — ver commit `5dee9c5`). Idem para o `texto` que transita por `injetarTexto`/`colarViaClipboard` e para o `QMimeData` entregue ao clipboard (cujo buffer Qt não é zeroizado). Severidade: **Baixa** (a PII já vive em texto claro no clipboard do SO por design da feature; o resíduo em heap do processo é um vazamento secundário e de menor blast radius, mas o projeto tem padrão mais estrito declarado).

### B3 — Texto truncado/validado antes de entrar no clipboard — **FAIL**

**Evidência:** `injetor_texto.cpp:51-59` (`injetarTexto`) e `:69-98` (`colarViaClipboard`). A única validação é `texto.isEmpty()` (`:52`).

Não há **nenhum** limite de tamanho, validação de tipo, ou normalização do conteúdo antes de `mime->setText(texto)` (`:85`). Um texto de tamanho arbitrário (megabytes/gigabytes) é colocado integralmente no clipboard. Embora o conteúdo não vire keycode (B1) e não haja interpolação em SQL/HTML/shell (não aplicável aqui), a **ausência de validação de borda de entrada** contraria o princípio "validar input na borda". O impacto concreto é de disponibilidade (ver D1), não de escape — por isso o detalhamento de impacto está na categoria D. Marcado **FAIL** aqui porque o quesito literal ("texto é truncado/validado antes de entrar no clipboard") não é atendido.

**Veredicto categoria B: PARTIAL** (B1 PASS, B2 PASS, B3 FAIL — sem validação/truncamento de entrada).

---

## C) PRIVILEGE ESCALATION

### C1 — Falha graciosa sem KWin/FakeInput rodando — **PASS**

**Evidência:** construtor `injetor_texto.cpp:27-37` (`isValid()` define `m_dbusDisponivel`); guarda em `injetarTexto` `:54-57`; guarda em `enviarTecla` `:62-63`.

Sem KWin (ou FakeInput não exportado), `m_fakeInput->isValid()` é `false` → `m_dbusDisponivel` permanece `false` → `injetarTexto` retorna cedo com `qWarning` (`:55`) sem tocar clipboard nem DBus. `enviarTecla` também é defendido independentemente (`:62`). **Fail-secure correto**: a indisponibilidade do backend nega a ação, não a força por caminho alternativo. Confirma o aprendizado de CLAUDE.md (ID-40: "detectar `disponivel()` e `QSKIP` quando o backend está vivo").

### C2 — Guarda de `disponivel()` antes de injetar — **PASS**

**Evidência:** `injetor_texto.cpp:54` (guarda interna `!m_dbusDisponivel`); API pública `disponivel()` em `injetor_texto.hpp:38`.

A guarda existe **internamente** em `injetarTexto` (`:54`) — o chamador não precisa lembrar de checar; a chamada é segura mesmo sem checar `disponivel()`. A API pública `disponivel()` (`:38`) também permite o chamador decidir antes. Defesa redundante correta (a guarda não depende do chamador). **Sem escalada possível por este vetor.**

**Nota de privilégio:** o componente **não** eleva privilégio — opera no escopo da sessão do usuário (session bus, C/A3) e injeta input apenas via interface que o próprio KWin governa. Não há `setuid`, `sudo`, PolicyKit, capability, nem `systemBus`. O modelo de privilégio é correto e mínimo.

**Veredicto categoria C: PASS** (2/2 PASS).

---

## D) DENIAL-OF-SERVICE

### D1 — Proteção contra textos muito longos (> 10 MB) — **FAIL**

**Evidência:** `injetor_texto.cpp:51-59` + `:84-88`. Nenhum teto de tamanho em parte alguma do caminho.

**Categoria:** CWE-770 (Allocation of Resources Without Limits or Throttling) / CWE-400 (Uncontrolled Resource Consumption).
**Severidade: Média.**

Um `texto` arbitrariamente grande é integralmente copiado para o `QMimeData` e entregue ao clipboard do SO. Impactos plausíveis em cadeia:
- **Memória do processo:** `QString` + `QMimeData` duplicam o conteúdo; o `m_clipboardBackup` adiciona mais uma cópia (do conteúdo anterior). Texto de centenas de MB pode pressionar memória ou disparar OOM.
- **Subsistema de clipboard/klipper:** clipboards grandes degradam o gerenciador de área de transferência do KDE; alguns gerenciadores travam ou consomem CPU ao processar payloads enormes.
- **Origem do texto:** o pipeline de transcrição (Whisper) pode, em sessão longa ou com áudio adversarial/ruído, produzir saídas longas. Como `InjetorTexto` **não tem caller de produção hoje** (ver "Superfície de ataque"), **não existe validação upstream** que limite isto quando o componente for wired.

**Recomendação (não implementada — auditoria é read-only):** validar comprimento na borda de `injetarTexto`, p.ex. teto configurável (sugestão: na ordem de algumas dezenas de KB de texto médico por injeção — texto, não áudio) com `qWarning` + truncamento ou rejeição (`std::expected<void, ErroInjecao>` seria coerente com o padrão do projeto, ADR-0003). Decisão de limite/comportamento (truncar vs. rejeitar) é de produto/arquitetura — encaminhar ao líder. Defense-in-depth adicional: validar também no futuro caller (camada de comando) — não confiar só na borda do middleware.

### D2 — Timer de restauração (400 ms) explorável para race condition — **PARTIAL**

**Evidência:** `injetor_texto.cpp:39-42` (timer single-shot, 400 ms); lógica de rajada `:78-81` (backup só no início da rajada) e `:96-97` (reinicia o timer a cada injeção); restauro `:100-119`; destrutor `:46-48`.

**Severidade: Baixa.**

Análise do desenho do timer:
- O timer roda na **thread do objeto** (event loop), e `InjetorTexto` é um `QObject` cujo uso correto é single-threaded (não há mutex). Não há concorrência multi-thread *dentro* do componente — portanto não há data race clássica nos campos `m_clipboardBackup`/`m_restaurePendente` **se** o componente for sempre usado da mesma thread (premissa do Qt). Isto é uma **pré-condição não documentada nem forçada** (sem `Q_ASSERT` de thread). Severidade Baixa porque o padrão Qt já implica isto, mas o projeto teve bugs de cross-thread emit antes (CLAUDE.md ID-161) — vale uma nota de thread-affinity.

- **Janela de exposição da PII (400 ms):** entre a colagem (`:88`) e o restauro (`:100`), a PII médica vive no clipboard com hint `secret`. O hint impede arquivamento pelo klipper, mas **qualquer aplicação na sessão pode ler o clipboard** durante esses 400 ms (no Wayland, leitura de clipboard por apps em foco/com seleção é permitida). Isto é inerente à técnica clipboard+paste, não um bug do timer. 400 ms é um compromisso razoável (tempo do app de destino processar o Ctrl+V assíncrono). **Não é race condition explorável** no sentido clássico, mas é uma **janela de exposição** de PII que um observador local de clipboard poderia amostrar. Mitigação já presente: hint `secret` + restauro rápido. Mitigação adicional possível (futuro): reduzir a janela se o app de destino confirmar paste, ou usar `QClipboard::Selection` vs. `Clipboard` conscientemente.

- **Rajadas (`:78`, `:96`):** o desenho é correto — o backup é capturado só na primeira injeção de uma rajada (`!m_restaurePendente`), evitando capturar a própria PII como "original", e cada nova injeção reinicia o timer (`:97`). Consequência: numa rajada contínua, o restauro só ocorre 400 ms **após a última** injeção. Se um fluxo injetar continuamente (intervalo < 400 ms) por muito tempo, a PII permanece no clipboard durante toda a rajada. Isto **estende a janela de exposição** de forma proporcional à duração da rajada — não derruba o serviço, mas prolonga o tempo em que PII fica legível no clipboard. Severidade Baixa (LGPD/exposição, não DoS). Não é "race" no sentido de corrupção de estado; é uma propriedade de tempo de vida do dado.

**Conclusão D2:** não há race condition de corrupção de estado explorável (uso single-thread Qt). Há uma **janela de exposição de PII** de ≥400 ms (estendida sob rajada) inerente à técnica, já parcialmente mitigada (hint + restauro). Marcado **PARTIAL** pela janela de exposição e pela ausência de guarda de thread-affinity explícita.

**Veredicto categoria D: PARTIAL** (D1 FAIL — sem teto de tamanho; D2 PARTIAL — janela de exposição de PII inerente, sem race de corrupção).

---

## Tabela-resumo de achados

| ID | Categoria | Quesito | Resultado | Severidade | Evidência (file:line) |
|----|-----------|---------|-----------|------------|------------------------|
| A1 | Autenticação | `authenticate` antes de keyboardKey* | **PASS** | Informativa (retorno não verificado) | `injetor_texto.cpp:30-32` vs `:64-66` |
| A2 | Autenticação | Motivo claro e não-genérico | **PASS** | — | `:31-32` |
| A3 | Autenticação | `sessionBus()` (não `systemBus()`) | **PASS** | — | `:25` |
| B1 | Sanitização | Texto via clipboard, não keycodes | **PASS** | — | `:84-94` |
| B2 | Sanitização | Zeroing/hint do clipboard pós-injeção | **PASS** | Baixa (sem zeroing de heap do `QString`) | `:86-87`, `:112-113`, `:117`, `:46-48` |
| B3 | Sanitização | Truncamento/validação antes do clipboard | **FAIL** | Média (ver D1) | `:51-59`, `:85` |
| C1 | Priv. escalation | Falha graciosa sem KWin | **PASS** | — | `:27-37`, `:54-57`, `:62-63` |
| C2 | Priv. escalation | Guarda de `disponivel()` antes de injetar | **PASS** | — | `:54`, `.hpp:38` |
| D1 | DoS | Proteção contra texto > 10 MB | **FAIL** | **Média** | `:51-59`, `:84-88` |
| D2 | DoS | Race no timer de 400 ms | **PARTIAL** | Baixa | `:39-42`, `:78-81`, `:96-119` |

**Contagem:** 6 PASS · 2 FAIL · 2 PARTIAL · 0 achado de Alta/Crítica.

---

## Superfície de ataque (contexto importante)

`InjetorTexto` **não possui nenhum caller em código de produção** — `grep` por `injetarTexto`/`InjetorTexto` em `src/` e `include/` retorna apenas `tests/test_injetor_texto.cpp`. O componente é standalone (ID-40), ainda **não wired** ao pipeline de transcrição (`janela_principal.cpp` não o instancia).

Implicações:
1. **Risco em produção hoje = baixo** (código não exercido em runtime real fora de testes).
2. **Porém:** quando for integrado (provável saída do pipeline Whisper → injeção no app de destino), **não há camada upstream** que valide tamanho/conteúdo. O achado D1/B3 deve ser tratado **antes** do wiring, não depois — alinhado ao princípio "não adicionar segurança depois" e ao padrão do projeto de borda de validação.
3. Recomenda-se que o futuro caller (camada de comando / `IProcessadorComandos`) também valide o texto (defense-in-depth: borda do middleware + borda do orquestrador).

---

## Recomendações priorizadas (NÃO implementadas — auditoria read-only)

| Prio | Achado | Ação sugerida | Camada |
|------|--------|---------------|--------|
| 1 (Média) | D1/B3 | Teto de tamanho configurável na borda de `injetarTexto` + comportamento explícito (truncar vs. rejeitar via `std::expected<void, ErroInjecao>`). Decisão de limite/comportamento = produto/arquitetura → escalar ao líder. | Middleware |
| 2 (Baixa) | B2 | Trocar `QString m_clipboardBackup` (e buffer do texto/`QMimeData`) por mecanismo com zeroing explícito (`SecureBuffer`, já no projeto — `5dee9c5`), para cumprir a regra interna "Zeroing antes de destruir". | Middleware |
| 3 (Baixa) | D2 | Documentar/forçar thread-affinity (uso single-thread Qt) com nota e, opcionalmente, `Q_ASSERT(thread() == QThread::currentThread())` na entrada de `injetarTexto`. Avaliar reduzir a janela de exposição sob rajada. | Middleware |
| 4 (Info) | A1 | Verificar o retorno de `authenticate` (`QDBusReply`) e logar/sinalizar se o gate do compositor recusar, evitando o modo de falha silenciosa (clipboard setado mas paste não dispara). | Middleware |
| 5 (Defesa) | Superfície | Garantir validação de tamanho/conteúdo também no futuro caller (camada de comando), antes do wiring ao pipeline. | Orquestrador |

---

## Defense-in-depth aplicável (visão de hardening)

- **Borda de entrada:** validar tamanho/comprimento do texto em `injetarTexto` (input na borda).
- **Tempo de vida do dado:** zeroing de buffers de PII em memória (heap do processo), reduzir janela de exposição no clipboard.
- **Fail-secure:** já presente e correto (sem backend → no-op; destrutor restaura PII pendente).
- **Least privilege:** já presente e correto (`sessionBus`, sem `systemBus`/PolicyKit/capabilities).
- **Camada redundante:** validação no orquestrador além do middleware (não confiar numa única camada).

---

## Premissas e fora-de-escopo

**Premissas:**
- Uso single-threaded do `QObject` (afinidade de thread Qt) — não verificado em runtime, mas é o contrato Qt e não há evidência de uso cross-thread no código atual.
- O hint `x-kde-passwordManagerHint: secret` é honrado pelo klipper na versão do KDE Plasma 6 do ambiente (Fedora 43) — comportamento documentado do KDE; não re-testado nesta auditoria estática.
- O gate efetivo de quem pode usar FakeInput é responsabilidade do KWin (compositor), não deste cliente.

**Fora de escopo (desta tarefa T13):**
- Auditoria do gerenciador de clipboard do SO (klipper) em si.
- Segurança do pipeline de transcrição (Whisper) que produzirá o texto-fonte.
- Análise do barramento DBus de sessão como um todo (políticas, eavesdropping de outros peers).
- Comportamento sob compositores não-KWin (GNOME/Mutter, wlroots) — a feature é KWin-específica por design (Wayland-Native, CONTRACT.md).

---

## Veredicto final

**PASS COM RESSALVAS.**

A implementação de `InjetorTexto` para uso de `org.kde.KWin.FakeInput` é **segura no modelo de autenticação (A: PASS), no escape/sanitização do mecanismo de injeção (B1/B2: PASS) e no modelo de privilégio / fail-secure (C: PASS)**. A via clipboard+Ctrl+V é a escolha defensivamente correta e os controles LGPD são consistentes e bem aplicados.

Os pontos a corrigir são:
- **1 achado Médio (D1/B3):** ausência de teto de tamanho do texto antes do clipboard — CWE-770/400, vetor de DoS de recurso. Sem validação upstream (componente sem caller de produção), deve ser tratado **antes do wiring**.
- **2 achados Baixos:** zeroing de PII em heap (B2) e janela de exposição/thread-affinity do timer (D2).
- **1 informativo (A1):** retorno de `authenticate` não verificado (falha silenciosa, fail-closed).

**Nenhum achado de severidade Alta ou Crítica. Nenhum vetor de privilege escalation. Nenhuma injeção por keycode (eliminada por design).** O componente pode permanecer; recomenda-se tratar o achado Médio antes de integrá-lo ao pipeline.

---

**Sources (validação do protocolo):**
- [KDE Fake Input Protocol — Wayland Explorer](https://wayland.app/protocols/kde-fake-input)
- [KWin FakeInput — KDE/kwayland (client)](https://github.com/KDE/kwayland/blob/master/src/client/fakeinput.cpp)
