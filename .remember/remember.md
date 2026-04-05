# Handoff

## State
Consolidação de fonte única de verdade concluída: tabela mestra completa (126 itens, 7 colunas) agora vive exclusivamente em `TODO.md`. `CLAUDE.md` foi limpo — contém apenas regras de arquitetura, aprendizados técnicos e referências. ID-16 (AliasMap SQL persist) confirmado ✅ e corrigido no TODO.md.

## Next
1. **ID-18** — completar `DoctorLock::extrairEmbedding()` ONNX antes de emitir sinal (⚠️ parcial)
2. **ID-110** — GPU Context Pool (moodycamel MPMC) — bloqueador da cadeia 111→112→114→115
3. **ID-21/22** — Wizard: páginas de download Whisper + ECAPA-TDNN (próximos críticos de UI)

## Context
- `TODO.md` = fonte única da verdade para a tabela. Nunca editar tabela no `CLAUDE.md`.
- ID-16 estava erroneamente listado como bloqueador no TODO.md antigo — já corrigido.
- Cadeia de bloqueio crítica: 110→111→112→114→115 (pipeline paralelo, fase 3).
