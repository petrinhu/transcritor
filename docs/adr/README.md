# Architecture Decision Records (ADR)

Registros de decisões arquiteturais do transcritor, no formato [MADR](https://adr.github.io/madr/) conciso.

Convenção de nome: `NNNN-titulo-kebab.md` (numeração sequencial de 4 dígitos).
Status possíveis: `Proposto`, `Aceito`, `Substituído por ADR-XXXX`, `Obsoleto`.

## Índice

- [ADR-0001](0001-portas-runtime-qobject-vs-interfaces-puras.md) — Portas de runtime QObject (com sinais) vs. interfaces puras ISP.
- [ADR-0002](0002-chave-mestra-no-keystore-do-so.md) — Chave-mestra do banco no keystore do SO (Secret Service/KWallet via QtKeychain), não em QSettings.
- [ADR-0003](0003-error-handling-std-expected-portas-falíveis.md) — Portas falíveis retornam `std::expected<T, ErroX>` (enum por domínio: ErroDb/ErroCripto/ErroModelo), não `bool` opaco.
- [ADR-0004](0004-iaudioframe.md) — `IAudioFrame` (PCM em `SecureVec<float>` + sampleRate/canais) como tipo de quadro de áudio das portas STT/diarização, no lugar de `std::vector<float>` cru.
