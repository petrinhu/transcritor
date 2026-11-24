# Agentes, skills e hooks citados pelo transcritor

Vários destes nomes não existem nesta máquina (conferido em 23/11/2026); a decisão sobre eles é do líder.

```bash
/tabela_pendencias view        # Ver tabela completa
/tabela_pendencias add "..."   # Adicionar item
/tabela_pendencias update ID   # Atualizar status/deps
/tabela_pendencias report      # Análise de progresso
```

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
