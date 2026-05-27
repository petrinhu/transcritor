# Architecture Decision Records (ADR)

Registros de decisões arquiteturais do transcritor, no formato [MADR](https://adr.github.io/madr/) conciso.

Convenção de nome: `NNNN-titulo-kebab.md` (numeração sequencial de 4 dígitos).
Status possíveis: `Proposto`, `Aceito`, `Substituído por ADR-XXXX`, `Obsoleto`.

## Índice

- [ADR-0001](0001-portas-runtime-qobject-vs-interfaces-puras.md) — Portas de runtime QObject (com sinais) vs. interfaces puras ISP.
- [ADR-0002](0002-chave-mestra-no-keystore-do-so.md) — Chave-mestra do banco no keystore do SO (Secret Service/KWallet via QtKeychain), não em QSettings.
