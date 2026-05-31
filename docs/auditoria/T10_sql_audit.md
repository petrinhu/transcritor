# T10 — Auditoria de SQL Injection (Prepared Statements)

**Tarefa:** W4 T10 — verificar que todo SQL usa prepared statements (`QSqlQuery::prepare` + `addBindValue`/`bindValue`) e nunca concatena valores de usuário no SQL.
**Categoria:** OWASP A03:2021 — Injection / CWE-89 (SQL Injection).
**Data:** 2026-05-30
**Auditor:** security-engineer (Transcritor Médico)
**Método:** varredura `grep` (CWE-89 patterns) + leitura integral de cada arquivo com SQL.
**Escopo:** código-fonte do projeto (excluído `build/`). NENHUM código foi modificado.

---

## Veredicto geral: **PASS**

Nenhuma injeção de valor de usuário em SQL. 100% das queries que recebem dados
variáveis usam parameterized queries (`prepare` + placeholder `?` + `addBindValue`).
Toda construção de string SQL via `QString::arg()` foi auditada e confirmada como
**sem input de usuário** (identificador hardcoded) ou **montando o valor de um bind**,
não o texto do SQL.

---

## Inventário de arquivos com SQL

| Arquivo | Tipo | Veredicto |
|---|---|---|
| `src/backend/gerenciador_banco.cpp` | Produção (único com SQL) | **SEGURO** |
| `tests/test_banco.cpp` | Teste | **SEGURO** |
| `tests/test_sessao.cpp` | Teste (apenas `#include`) | **SEGURO** (sem query) |
| `tests/test_kdf.cpp` | Teste | **SEGURO** |
| `include/foundation/erros_db.hpp` | Header (enum `ErroDb`, sem query) | **N/A** (só tipo de erro) |

---

## 1. `src/backend/gerenciador_banco.cpp` — SEGURO

Único arquivo de **produção** que executa SQL. Auditado linha a linha. Todas as
queries com dado variável usam `prepare(... ?)` + `addBindValue(...)`.

### Operações com dados variáveis (todas parametrizadas — SEGURO)

| Função | Linha | Operação | Binds |
|---|---|---|---|
| `inserirConfig` | 141-144 | `INSERT OR IGNORE INTO config ... VALUES (?, ?)` | `chave`, `valor` |
| `lerConfig` | 149-151 | `SELECT valor FROM config WHERE chave=?` | `chave` |
| `salvarSessao` | 336-344 | `INSERT INTO sessoes (...) VALUES (?,?,?,?,?)` | data, titulo, titulo_enc, dek_enc, nome_medico_enc |
| `carregarSessao` | 360-365 | `SELECT dek_enc FROM sessoes WHERE id = ?` | `id` |
| `deletarSessao` | 410-413 | `DELETE FROM sessoes WHERE id = ?` | `id` |
| `expurgarSessoesAntigas` | 451-456 | `SELECT id FROM sessoes WHERE datetime(data) < datetime('now','localtime', ?)` | `-N days` |
| `salvarSegmento` | 506-514 | `INSERT INTO segmentos (...) VALUES (?,?,?,?,?)` | sessao_id, ts_ms, falante, texto_enc, audio_ref_enc |
| `carregarSegmentos` | 524-529 | `SELECT ... FROM segmentos WHERE sessao_id = ? ORDER BY timestamp_ms` | `sessaoId` |
| `salvarAlias` | 581-586 | `INSERT OR REPLACE INTO alias_map (...) VALUES (?,?,?)` | sessao_id, falante_id, display_name_enc |
| `atualizarAlias` | 602-607 | `INSERT OR REPLACE INTO alias_map (...) VALUES (?,?,?)` | sessao_id, falante_id, display_name_enc |
| `carregarAliasMap` | 619-622 | `SELECT ... FROM alias_map WHERE sessao_id = ?` | `sessaoId` |

`listarSessoes` (382): `SELECT id, data, titulo, titulo_enc FROM sessoes ORDER BY data DESC` — sem cláusula variável; SQL 100% estático.

### DDL / PRAGMA com string literal (sem input — OK)

| Linha | Statement | Justificativa |
|---|---|---|
| 82-84 | `CREATE TABLE IF NOT EXISTS config (...)` | DDL estático literal |
| 96-104 | `CREATE TABLE IF NOT EXISTS sessoes (...)` | DDL estático literal |
| 110 | `ALTER TABLE sessoes ADD COLUMN titulo_enc BLOB` | DDL estático literal (migração ID-216) |
| 114-123 | `CREATE TABLE IF NOT EXISTS segmentos (...)` | DDL estático literal |
| 126-134 | `CREATE TABLE IF NOT EXISTS alias_map (...)` | DDL estático literal |
| 180-186 | `PRAGMA journal_mode=WAL` / `foreign_keys=ON` / `secure_delete=ON` | PRAGMA literal |
| 419 | `VACUUM` | literal |
| 426 | `PRAGMA wal_checkpoint(TRUNCATE)` | literal |
| 554, 561 | `PRAGMA journal_mode` / `PRAGMA secure_delete` (leitura) | literal |

### Pontos com `QString::arg()` — auditados explicitamente (ambos SEGUROS)

**a) Linha 70 — `colunaExiste()`:**
```cpp
q.prepare(QString("PRAGMA table_info(%1)").arg(tabela));
```
- `tabela` é interpolado no **texto** do SQL via `.arg()`. À primeira vista parece
  CWE-89, por isso foi rastreado até a origem.
- **Origem do valor:** `colunaExiste` é função `static` (linkage interno ao .cpp),
  chamada em **um único** call site: linha 108, com **literal hardcoded** `"sessoes"`.
  Não há caminho de input de usuário até `tabela`.
- **Por que não usa bind:** SQLite **não aceita placeholder para identificador**
  (nome de tabela em `PRAGMA table_info`). Bind só liga *valores*, não nomes de
  objeto de schema. A construção por string é a única via técnica para este PRAGMA.
- **Veredicto:** SEGURO (valor constante controlado pelo dev; zero superfície de input).
- **Recomendação (defense-in-depth, não-bloqueante):** se no futuro `colunaExiste`
  passar a receber nome de tabela de origem dinâmica, validar contra uma **allowlist**
  de nomes de tabela conhecidos (`config`, `sessoes`, `segmentos`, `alias_map`) antes
  de interpolar. Hoje é desnecessário — registrado apenas como guarda preventiva.

**b) Linha 453 — `expurgarSessoesAntigas()`:**
```cpp
sel.prepare("SELECT id FROM sessoes "
            "WHERE datetime(data) < datetime('now','localtime', ?)");
sel.addBindValue(QString("-%1 days").arg(diasRetencao));
```
- O `.arg()` monta o **valor do bind** (`"-30 days"`), não o texto do SQL. O SQL
  em si tem placeholder `?` e é estático.
- `diasRetencao` é `int`, validado `> 0` em duas camadas (linha 435 retorna cedo se
  `<= 0`; e o caminho de chamada na abertura, linha 280, só chama se `> 0`).
- Mesmo se `diasRetencao` fosse hostil, ele vai por `addBindValue` — o SQLite o trata
  como string literal de dado, não como SQL. Sem superfície de injeção.
- **Veredicto:** SEGURO. Parameterized query inclusive no argumento de `datetime()`.

---

## 2. `tests/test_banco.cpp` — SEGURO

Queries de teste. As que têm dado variável usam `prepare`+`addBindValue`; as com
string literal usam **constantes de teste hardcoded** (não input de usuário).

| Linha | Statement | Veredicto |
|---|---|---|
| 66, 95, 99, 103 | `SELECT valor FROM config WHERE chave='...'` (chave literal: `kdf_algorithm`, `argon2_m_cost`...) | SEGURO (literal de teste) |
| 296-298 | `SELECT texto_enc FROM segmentos WHERE sessao_id = ?` + `addBindValue(sessaoId)` | SEGURO (bind) |
| 484-486 | `SELECT name FROM pragma_table_info('sessoes') WHERE name = ?` + `addBindValue("data")` | SEGURO (literal + bind) |
| 707-710 | `UPDATE sessoes SET data = ? WHERE id = ?` + `addBindValue(antiga)`/`addBindValue(idAntiga)` | SEGURO (bind) |
| 756-759 | `UPDATE sessoes SET data = ? WHERE id = ?` + binds | SEGURO (bind) |

Observação: nomes de conexão (`"audit_" + timestamp`, `"envelhece_" + timestamp`)
são interpolados em `QSqlDatabase::addDatabase(...)` — isso é o **nome lógico da
conexão Qt**, não SQL; não é vetor de SQLi.

---

## 3. `tests/test_sessao.cpp` — SEGURO

Apenas `#include <QtSql/QSqlQuery>` (linha 17). Nenhuma query executada no arquivo
(usa a API de alto nível do `GerenciadorBanco`). Sem superfície.

---

## 4. `tests/test_kdf.cpp` — SEGURO

| Linha | Statement | Veredicto |
|---|---|---|
| 60-63 | `SELECT valor FROM config WHERE chave=?` + `addBindValue(chave)` | SEGURO (bind) |
| 252 | `UPDATE config SET chave='pbkdf2_salt' WHERE chave='kdf_salt'` | SEGURO (literal de teste; simula banco legado ID-90) |

---

## PASSO 4 — Verificação dirigida do expurgo de retenção (ID-47)

**Requisito da tarefa:** confirmar que o `datetime()` do expurgo passa o argumento
via `bindValue` e não concatenado.

**Confirmado — SEGURO.** Em `expurgarSessoesAntigas` (`gerenciador_banco.cpp:451-453`):
- SQL é estático com placeholder: `WHERE datetime(data) < datetime('now','localtime', ?)`.
- O modificador de intervalo entra **exclusivamente** por `addBindValue(QString("-%1 days").arg(diasRetencao))`.
- `diasRetencao` é `int` validado `> 0` (guard na linha 435).
- Não há nenhum DELETE em massa concatenado; a deleção é delegada por-id a
  `deletarSessao(id)` (também parametrizado, linha 410). O comentário do código
  (linhas 443-449) documenta a decisão de usar parameterized query mesmo no
  argumento de `datetime()`.

---

## Defense-in-depth já presente (observações positivas)

Não exigido pela tarefa, mas relevante para o threat model de injeção/exfiltração:
- **Driver `QSQLITE` com prepared statements reais** — placeholders são compilados
  pelo SQLite (não emulados por escaping no driver), eliminando a classe inteira de
  bypass de escaping.
- **Conteúdo sensível cifrado antes do INSERT** (AES-256-GCM via KEK/DEK) — mesmo
  uma hipotética leitura cross-table retornaria BLOBs cifrados, não PII em claro.
- **Conexão por-instância** (`connectionName_` único) — isola conexões SQLite, sem
  superfície de query compartilhada entre threads (ver aprendizado ID-161).
- **`secure_delete=ON` + `VACUUM` + `wal_checkpoint(TRUNCATE)`** — defesa de
  expurgo, ortogonal a SQLi mas parte da postura de minimização de dados.

---

## Achados que requerem ação

**Nenhum.** Zero CWE-89. Nenhuma correção de código necessária.

Item informativo (não-bloqueante, sem prazo): a guarda de allowlist para `tabela`
em `colunaExiste` (linha 70) só fará sentido **se** o parâmetro passar a vir de
origem dinâmica no futuro. Hoje o valor é constante. Pode ser registrado no
`TODO.md` como nota preventiva de baixa prioridade, a critério do líder.

---

## Resumo executivo

- **Arquivos auditados:** 5 (1 de produção com SQL, 3 de teste, 1 header de erro).
- **Queries de produção:** 11 parameterized + DDL/PRAGMA estático; 2 usos de `.arg()`
  rastreados e confirmados seguros.
- **CWE-89 encontrados:** 0.
- **Código modificado:** nenhum.
- **Veredicto geral: PASS.**
