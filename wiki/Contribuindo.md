# Contribuindo

> **Tipo:** How-to · **Público:** desenvolvedores

Fluxo de desenvolvimento do Transcritor Médico: build, testes, hooks de pre-commit,
CI e convenção de commits. As regras completas de código estão em
[`docs/CONTRACT.md`](../src/branch/main/docs/CONTRACT.md) e os procedimentos de QA em
[`docs/TESTES.md`](../src/branch/main/docs/TESTES.md).

[← Voltar ao Home](Home)

---

## Antes de começar

1. Leia [`docs/CONTRACT.md`](../src/branch/main/docs/CONTRACT.md) (SOLID, clean code,
   segurança, Git) e identifique a **camada** que vai tocar - ver [Arquitetura](Arquitetura).
2. Garanta um build limpo antes de mudar (ver [Instalação](Instalacao)).
3. Trabalhe em branch (`feat/...`, `fix/...`, `refactor/...`, `docs/...`,
   `chore/...`, `test/...`).

---

## Build e teste local

```bash
# configurar (uma vez)
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

# compilar
cmake --build build -j"$(nproc)"

# rodar toda a suíte (headless: sem display nem áudio real)
QT_QPA_PLATFORM=offscreen ctest --test-dir build --output-on-failure --no-tests=error
```

### Rodar um teste específico

Os testes são registrados via `ctest` (nomes `tests_*`). Para rodar um subconjunto:

```bash
# por nome (regex)
QT_QPA_PLATFORM=offscreen ctest --test-dir build -R tests_banco --output-on-failure

# executável direto (saída detalhada do QtTest)
QT_QPA_PLATFORM=offscreen ./build/tests/tests_banco
```

> Convenção de testes do projeto: `tdd_*` = teste unitário; `atdd_*` = critério de
> aceitação. A suíte cobre Foundation, Backend, Middleware, Frontend e Utils
> (formatadores, cripto, logger), além de harnesses de fuzzing (`fuzz_*`).

---

## Pre-commit (gate local)

O projeto usa [pre-commit](https://pre-commit.com). Configuração em
[`.pre-commit-config.yaml`](../src/branch/main/.pre-commit-config.yaml).

```bash
pipx install pre-commit        # ou: pip install --user pre-commit
pre-commit install             # instala o git hook
pre-commit run --all-files     # roda tudo manualmente
```

Hooks ativos:

| Hook | O que faz |
|---|---|
| Higiene de arquivo | trailing-whitespace, end-of-file-fixer, merge-conflict, large-files (≤2 MB), case-conflict. |
| `yamllint` | Lint de YAML (config em `.yamllint`). |
| `gitleaks` | Varredura de **secrets** no conteúdo staged (binário do sistema). Bloqueia o commit se achar segredo. |
| `cppcheck` | Análise estática C++23 (`warning,performance,portability`). Falha em warning/error. |
| `sync-todo-header` | Recalcula o cabeçalho de contagem do `TODO.md` a partir da tabela real (anti-drift). |

> **clang-format-check está DESATIVADO temporariamente** (2026-06-04): 131/144
> arquivos ainda violam o `.clang-format` (o código nunca passou por um sweep
> `clang-format -i`). Reativação rastreada em **ID-283** no `TODO.md`, somente após o
> sweep completo. O `clang-format` **não** é gate do CI, então desativá-lo no
> pre-commit não afeta a qualidade enforçada no servidor.

---

## CI (GitHub Actions)

Os workflows estão em `.github/workflows/` e rodam em máquinas do GitHub.

| Workflow | Quando roda | O que faz |
|---|---|---|
| `ci.yml` | Push para `main` e PR | Hooks do pre-commit: no PR, só nos arquivos alterados; na `main`, em todos. |
| `heavy.yml` | Push para `main`, tag `v*`, PR e à mão | Build Release em `fedora:44` e `ctest` (`QT_QPA_PLATFORM=offscreen`). Não repete conteúdo que já ficou verde. |
| `secret-scan.yml` | Todo push e PR de fork | `gitleaks` no histórico completo. |
| `cve.yml` | Mudança nas dependências, push para `main`, tag `v*` e uma vez por dia | Consulta ao banco OSV sobre as dependências que o CMake baixa por git. |

> O `.gitleaksignore` suprime o placeholder didático presente em
> `docs/CONTRACT.md`.

---

## Conventional Commits (obrigatório)

Formato: `<tipo>(<escopo>): <descrição>`. Tipos aceitos:

| Tipo | Quando usar |
|---|---|
| `feat` | Nova funcionalidade. |
| `fix` | Correção de bug. |
| `refactor` | Mudança sem feature nem fix. |
| `docs` | Só documentação. |
| `test` | Adicionar/corrigir testes. |
| `chore` | Build, CI, dependências, tooling. |
| `perf` | Melhoria de performance. |
| `style` | Formatação, sem mudança de lógica. |
| `revert` | Reverter commit anterior. |

Exemplos:

```bash
git commit -m "feat(wizard): adiciona seleção de engine STT multi-motor"
git commit -m "fix(banco): trata SenhaIncorreta vs BancoCorrompido no abrirBanco"
git commit -m "docs(wiki): cria páginas de referência do repositório"
```

### O que nunca fazer no Git

- Force-push em `main`.
- Commitar segredos (`.env`, chaves, credenciais).
- `git commit --amend` em commit já publicado.
- `--no-verify` para pular hooks (salvo instrução explícita).
- Misturar mudanças não relacionadas no mesmo commit.
- Commitar artefatos gerados (`build/`, `moc_*.cpp`, `qrc_*.cpp`).

---

## Checklist antes do commit

- [ ] Build passa com zero erros e zero novos warnings.
- [ ] Testes relevantes passam (`ctest`).
- [ ] Sem segredos, tokens ou credenciais.
- [ ] Mensagem segue Conventional Commits.
- [ ] Apenas arquivos da tarefa atual no staging.
- [ ] Para mudança falível, a porta retorna `std::expected` (não `bool` opaco) - ver [Arquitetura](Arquitetura).

---

[← Voltar ao Home](Home)

---

*Revisão: 2026-06-04 · Owner: technical-writer · Deriva de `.pre-commit-config.yaml`, `.github/workflows/`, `docs/CONTRACT.md` e `tests/CMakeLists.txt`.*
