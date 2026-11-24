# CLAUDE.md - Projeto Transcritor Médico (voice-medical-transcriber)

Ambiente: Fedora 43 + KDE Plasma 6 (Wayland).

## Docs

- Leis globais: `~/.claude/GODS_LAWS.md`, com o índice no `~/.claude/CLAUDE.md`.
- Especificação: `docs/CONTRACT.md` + `docs/ARCHITECTURE.md` + `docs/TESTES.md` + `docs/ROADMAP.md`.
- [`docs/claude/aprendizados.md`](docs/claude/aprendizados.md): aprendizados técnicos (memória JIT do projeto), por ID. Salve ali as descobertas técnicas novas deste projeto; leia a entrada do ID antes de mexer no componente.
- [`docs/claude/ferramentas_citadas.md`](docs/claude/ferramentas_citadas.md): agentes, skills e hooks que o projeto cita (CRust_Agent, test-analyzer, `/testes_completos`, `/tabela_pendencias`, hookify).
- Workflow (hooks globais): todos automatizados. Veja `~/.claude/CLAUDE.md` seção 7 para lista completa de hooks e skills.

## Leis do projeto

Leia [`GODS_LAWS.md`](GODS_LAWS.md) antes de agir. `L-NN` sem prefixo é lei global.

| Lei | Gatilho: dispara quando você vai... |
|---|---|
| [TR-01](GODS_LAWS.md#tr-01) | criar classe, interface, porta ou adaptador, ou ligar camadas |
| [TR-02](GODS_LAWS.md#tr-02) | mexer na injeção de texto ou em qualquer coisa de janela e entrada |
| [TR-03](GODS_LAWS.md#tr-03) | escrever código C++, ou um retorno que pode falhar |
| [TR-04](GODS_LAWS.md#tr-04) | pensar em rede, API externa ou download de modelo |
| [TR-05](GODS_LAWS.md#tr-05) | gravar, logar ou apagar informação médica |

## Pendências

**Fonte única da verdade: `TODO.md`** — tabela completa com 133 itens (126 features/infra + A11-A17 auditoria Qt-específica). Colunas: ID, Grupo, Prioridade, Dificuldade, Status, Estado Auditado. Inclui inventário das suites `tests/*.cpp` mapeadas aos IDs cobertos.
