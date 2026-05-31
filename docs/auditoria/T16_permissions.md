# T16 — Auditoria de Permissões: arquivos cripto chmod 0600

**Onda:** W4 · **Item TODO:** T16 (TESTE) · **Data:** 2026-05-30
**Auditor:** security-engineer (AppSec) · **Escopo:** defensivo, leitura-apenas (código-fonte NÃO modificado)
**Categoria:** CWE-732 (Incorrect Permission Assignment for Critical Resource) / OWASP A01:2021 (Broken Access Control) / LGPD art. 11 (dado biométrico) + art. 46 (segurança)

---

## 1. Contexto e modelo de ameaça

O repositório do projeto vive em `~/IDrive` (diretório com sincronização para nuvem) e a aplicação roda em Fedora 43 multiusuário. O adversário modelado aqui é o **insider local / outra conta no mesmo host** (e, secundariamente, qualquer processo rodando sob outro UID). O controle auditado — permissão `0600` (`-rw-------`, somente o dono lê/escreve) — é **defense-in-depth**: os arquivos já são cifrados (AES-256-GCM), mas o conteúdo cifrado, metadados de tamanho/timing e a própria existência do dado não devem ser legíveis por outras contas locais.

**Por que importa mesmo cifrado:** vazamento do ciphertext habilita ataque offline (brute-force da KEK, análise de tamanho/padrão), e o template biométrico de voz é dado sensível sob LGPD art. 11. `0600` reduz o blast radius.

### Premissa-chave: `umask 0022` torna o default INSEGURO

O `umask` efetivo do ambiente é **`0022`**. Logo, um arquivo criado com `QFile::open(WriteOnly)` **sem** `setPermissions` explícito nasce **`0644`** (`-rw-r--r--`) — **legível por qualquer conta local**. Isto significa que a omissão de `setPermissions` não é cosmética: é uma exposição real do ciphertext a outros UIDs. O `setPermissions` explícito é, portanto, **obrigatório** em todo arquivo sensível e não pode ser delegado ao umask.

### Resolução de paths (org/app)

`main.cpp`: `setOrganizationName("Dr. Petrus Silva Costa")`, `setApplicationName("Voice Medical Transcriber")`.
- `AppConfigLocation` → `~/.config/voice-medical-transcriber/` (banco, log, embedding).
- `AppDataLocation` → `~/.local/share/voice-medical-transcriber/` (backups de recuperação).

---

## 2. Inventário de arquivos sensíveis e veredicto

| # | Arquivo | Caminho | Código que cria/grava | Modo esperado | Modo real (disco) | `setPermissions`? | Veredicto |
|---|---|---|---|---|---|---|---|
| 1 | Banco SQLite | `~/.config/voice-medical-transcriber/*.db` | `gerenciador_banco.cpp:177` | 0600 | (não existe ainda) | **Sim** (após `open()`) | **PASS / INFO** |
| 2 | WAL | `*.db-wal` | `gerenciador_banco.cpp:192-195` | 0600 | (não existe ainda) | **Sim** (após `criarTabelas()`) | **PASS / INFO** |
| 3 | Shared-memory | `*.db-shm` | `gerenciador_banco.cpp:192-195` | 0600 | (não existe ainda) | **Sim** (após `criarTabelas()`) | **PASS / INFO** |
| 4 | Log da aplicação | `~/.config/voice-medical-transcriber/transcritor.log` (ou `$TRANSCRITOR_LOG_PATH`) | `logger.cpp:81` | 0600 | **`-rw-------` (0600)** | **Sim** (a cada `open()`) | **PASS** |
| 5 | Template biométrico | `~/.config/voice-medical-transcriber/embedding_medico.enc` | `gerenciador_embeddings.cpp:110-115` | 0600 | (não existe ainda) | **NÃO** | **FAIL** |
| 6 | Backup de sessão | `~/.local/share/voice-medical-transcriber/session_recovery.enc_{0..N-1}` | `janela_principal.cpp:990-995` | 0600 | (não existe ainda) | **NÃO** | **FAIL** |

> Observação sobre "não existe ainda": para os itens 1-3, 5 e 6 não há arquivo materializado em disco no momento da auditoria. O veredicto deriva da **intenção declarada no código** (que define o comportamento em produção), não do estado transitório do disco. Item 4 (log) existe e confirma `0600` na prática.

---

## 3. Análise detalhada por arquivo

### 3.1 Banco SQLite (`.db`) — PASS

`src/backend/gerenciador_banco.cpp:177`, dentro de `abrirBanco()`, logo após `db.open()`:

```cpp
QFile::setPermissions(caminho, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
```

Correto e bem posicionado: a restrição é aplicada **antes** de qualquer escrita de PII cifrada (o `INSERT`/`PRAGMA` vêm depois). Atribui exatamente `ReadOwner|WriteOwner` = `0600`. Comentário do ID-211 documenta a intenção. **PASS.**

### 3.2 WAL (`-wal`) e shared-memory (`-shm`) — PASS

`src/backend/gerenciador_banco.cpp:189-196`, após `criarTabelas()` (quando `journal_mode=WAL` já materializou os arquivos):

```cpp
for (const QString& sufixo : {QStringLiteral("-wal"), QStringLiteral("-shm")}) {
    const QString p = caminho + sufixo;
    if (QFile::exists(p))
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
}
```

**Pergunta da tarefa — "o `-wal`/`-shm` herda do `.db` via SQLite?":** NÃO herda automaticamente. O SQLite cria `-wal`/`-shm` com as permissões default do processo (sujeitas ao umask → `0644` neste ambiente). O código **não confia nessa herança** e aplica `setPermissions` explícito a cada um. A guarda `QFile::exists(p)` é correta: se a sessão for curta e o WAL ainda não materializou, não há erro.

> **Risco residual (BAIXO, INFO — não é FAIL):** `setPermissions` roda **uma vez** durante `abrirBanco()`. O SQLite pode **recriar** `-wal`/`-shm` em checkpoints/reconexões dentro da mesma execução; os arquivos recriados nasceriam novamente `0644` até o próximo `abrirBanco()`. Para o fluxo atual (uma conexão de longa duração por sessão) o impacto é pequeno, mas a robustez plena exigiria também `PRAGMA` ou recolocação periódica. Registrado como observação, não como falha do escopo T16. **PASS** com nota.

### 3.3 Log (`transcritor.log`) — PASS

`src/utils/logger.cpp:75-85`, dentro de `Logger::log()`, a cada ciclo open/append/close:

```cpp
if (pimpl_->arquivo.open(QIODevice::WriteOnly | QIODevice::Append)) {
    pimpl_->arquivo.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    QTextStream(&pimpl_->arquivo) << linha << "\n";
    pimpl_->arquivo.close();
}
```

Reaplicar a cada `open()` é **mais robusto** que aplicar uma única vez: corrige também arquivos legados criados com `0644` por versões anteriores, e cobre o caso de o arquivo ter sido recriado/rotacionado externamente. O caminho vem de `$TRANSCRITOR_LOG_PATH` (override de teste) ou `AppConfigLocation + "/transcritor.log"` (`logger.cpp:31-37`). **Confirmado em disco:**

```
-rw-------. 1 petrus petrus 23520 mai 30 22:01 transcritor.log
```

**PASS.** (O conteúdo é anonimizado por `AnonimizadorLGPD` antes de qualquer saída — `logger.cpp:66` — mas a restrição de permissão é a segunda camada, correta.)

### 3.4 Template biométrico (`embedding_medico.enc`) — **FAIL**

`src/middleware/gerenciador_embeddings.cpp:110-122`, em `salvarEmbeddingMedico()`:

```cpp
QFile arquivo(caminho);
if (!arquivo.open(QIODevice::WriteOnly)) {
    qWarning() << "GerenciadorEmbeddings: falha ao salvar embedding médico";
} else {
    arquivo.write(*enc);
    arquivo.close();
    // ... grava QSettings de retenção ...
}
```

**Achado:** NÃO há `QFile::setPermissions()` após o `open()`. Com `umask 0022`, o arquivo nasce **`0644`** — legível por qualquer conta local.

**Gravidade — MÉDIA.** Justificativa de classificação:
- O conteúdo é o **template biométrico de voz** do médico, cifrado com AES-256-GCM (ID-146). A cifra mitiga a divulgação direta do plaintext, o que rebaixa de Alta para Média.
- Porém é **dado sensível sob LGPD art. 11** (biometria). Expor o ciphertext a outros UIDs habilita cópia offline + ataque à KEK e contraria a expectativa de confidencialidade do art. 46. A inconsistência com `.db`/log (que já são `0600`) é exatamente o tipo de gap que CWE-732 descreve.

**CVSS v3.1 estimado:** 5.0 — `AV:L/AC:L/PR:L/UI:N/S:U/C:H/I:N/A:N` (vetor local, requer outra conta no host; impacto de confidencialidade alto sobre o biométrico cifrado; sem impacto em integridade/disponibilidade).

### 3.5 Backups de recuperação (`session_recovery.enc_N`) — **FAIL**

`src/frontend/janela_principal.cpp:990-995`, em `realizarBackupEmergencia()`:

```cpp
QFile f(slot(0));
bool gravou = false;
if (f.open(QIODevice::WriteOnly)) {
    gravou = (f.write(*cifragem) == cifragem->size());
    f.close();
}
```

**Achado:** NÃO há `setPermissions()`. Confirmado por `grep -n "setPermissions" src/frontend/janela_principal.cpp` → **nenhuma ocorrência**. Com `umask 0022`, cada slot de backup nasce **`0644`**.

Contexto adicional: os backups contêm a transcrição médica completa da sessão em andamento (toda a PII clínica da consulta), cifrada com `criptoBkp_` (ID-144). São criados periodicamente pelo `timerBackup` enquanto a gravação está ativa — ou seja, existem em disco justamente durante a janela de maior sensibilidade. O wipe criptográfico no fim (ID-46/ID-76) zera o conteúdo ao encerrar, mas **enquanto vivem** ficam world-readable.

**Gravidade — MÉDIA** (mesma justificativa do 3.4: ciphertext, mas PII clínica sob LGPD; CWE-732). É indiscutivelmente o achado de **maior superfície** dos dois FAIL, porque o backup carrega a transcrição inteira da consulta (não só o template de voz) e é recriado a cada tick do timer.

**CVSS v3.1 estimado:** 5.0 — `AV:L/AC:L/PR:L/UI:N/S:U/C:H/I:N/A:N`.

---

## 4. Veredicto geral

**REPROVADO (2 FAIL).** O controle `0600` está **corretamente** implementado para os artefatos cobertos pelo ID-211 (banco `.db`, `-wal`, `-shm`, log), mas **NÃO** foi estendido aos outros dois arquivos sensíveis que a aplicação cria: o **template biométrico** (`embedding_medico.enc`) e os **backups de recuperação de sessão** (`session_recovery.enc_N`). Ambos nascem `0644` sob o `umask 0022` do ambiente, expondo ciphertext de dado médico/biométrico a qualquer conta local — violação de CWE-732 e do princípio fail-secure/least-privilege.

| Veredicto | Arquivos |
|---|---|
| **PASS** | `.db`, `.db-wal`, `.db-shm`, `transcritor.log` |
| **FAIL** | `embedding_medico.enc`, `session_recovery.enc_{0..N-1}` |
| **INFO** | (nenhum arquivo fora dos acima; os PASS 1-3 ainda não materializados em disco mas com intenção correta no código) |

O ID-211 confirma-se **correto, porém incompleto**: cobriu banco + log, deixou de fora embedding e backups.

---

## 5. Recomendações de remediação (NÃO aplicadas — fora do escopo leitura-apenas do T16)

> O T16 é auditoria; a implementação deve virar item próprio no TODO.md e ser executada por `frontend-engineer` (item 6) e `backend-engineer`/middleware (item 5). Sugestão de novo ID: **"chmod 0600 em embedding_medico.enc e session_recovery.enc_N"**, prioridade ALTA, dificuldade Fácil, dep ID-211, onda W4.

**Fix item 3.4 — `gerenciador_embeddings.cpp` (após `arquivo.close()`, dentro do ramo de sucesso):**
```cpp
QFile::setPermissions(caminho, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
```

**Fix item 3.5 — `janela_principal.cpp` (após `f.close()` no slot _0, idealmente só se `gravou`):**
```cpp
QFile::setPermissions(slot(0), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
```
> Atenção ao **rename de rotação** (`janela_principal.cpp:980-986`): `QFile::rename` preserva o modo do inode de origem, então slots rotacionados que já nasceram `0600` permanecem `0600`. Aplicar `setPermissions` na escrita do slot _0 é suficiente, desde que TODO slot tenha sido criado com `0600` desde a origem (o que passa a valer após o fix).

**Verificação sugerida (teste de aceitação a adicionar à suíte):**
- Teste que grava um embedding/backup em diretório temporário (`QStandardPaths::setTestModeEnabled(true)`) e assere `QFile::permissions(p) == (ReadOwner|WriteOwner)`, garantindo independência do umask do runner de CI.

**Defense-in-depth complementar (não bloqueante, registrar como observação):**
- Considerar `setPermissions(0700)` no diretório `~/.local/share/voice-medical-transcriber/` antes de gravar backups, fechando também a enumeração de nomes de arquivo por outras contas.
- Avaliar reposicionar o `setPermissions` de `-wal`/`-shm` (item 3.2) para tolerar recriação pelo SQLite em checkpoints longos.

---

## 6. Itens correlatos no TODO.md

- **T16** (W4, TESTE) — esta auditoria. Após esta entrega: marcar concluída e abrir item de remediação dos 2 FAIL.
- **ID-211** (✅) — origem do controle `0600` para `.db` + log; confirmado correto mas **incompleto** (não cobre embedding nem backup).
- **ID-146 / ID-175 / ID-226** (✅) — cifra, zeroing e retenção do template biométrico; a permissão de arquivo é a camada de access-control complementar a esses controles de confidencialidade-em-RAM e cifra-em-disco.
- **ID-46 / ID-76** (backup + wipe criptográfico) — contexto do `session_recovery.enc_N`; o wipe cobre o fim de vida, a permissão cobre a vida útil.

---

*Auditoria defensiva. Nenhum código-fonte foi modificado. Evidências: leitura de `gerenciador_banco.cpp`, `logger.cpp`, `gerenciador_embeddings.cpp`, `janela_principal.cpp`; `grep` de `setPermissions`; `ls -la`/`stat` dos diretórios `AppConfigLocation`/`AppDataLocation`; `umask` do ambiente.*
