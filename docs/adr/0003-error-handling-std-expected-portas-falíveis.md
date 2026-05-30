# ADR-0003: Tratamento de erro em portas falíveis — `std::expected<T, E>` com enum por domínio

- **Status:** Aceito
- **Data:** 2026-05-30
- **Decisores:** Petrus (líder supremo) — decisão Q1 da Onda W2
- **Contexto técnico:** ID-118, ID-187 (W2). Precedente: ID-169 (`ErroArmazenamento`).

## Contexto

As portas falíveis da Foundation retornam `bool` opaco:
`IRepositorioSessao::abrirBanco/salvarSessao/carregarSessao`,
`IRepositorioSegmentos::salvarSegmento`, `IMotorTranscricao::carregarModelo`,
`IDownloadModelos::baixarModelo`. Um `bool false` não distingue *senha errada*
de *banco corrompido* de *I/O falhou* de *entropia indisponível* — o chamador não
tem como reagir corretamente, e a lição do ID-169 (fail-secure POR TIPO: confundir
"indisponível" com "não existe" destrói o acesso ao banco) mostra que o tipo do
erro é semanticamente crítico em contexto médico.

O padrão `std::expected<T, E>` **já existe e está em uso em produção** desde W1:
`IArmazenamentoSeguro` retorna `std::expected<…, ErroArmazenamento>` com
`enum class ErroArmazenamento { Indisponivel, Bloqueado, FalhaBackend, Cancelado }`.
Esta ADR não introduz o padrão — **propaga um padrão já aceito** às demais portas
falíveis e o eleva a regra de projeto.

## Decisão

1. **Portas falíveis retornam `std::expected<T, ErroX>`**, não `bool`. Onde não há
   valor de sucesso, `std::expected<void, ErroX>`.
2. **Enum de erro POR DOMÍNIO** (decisão Q1 do líder, 2026-05-30), seguindo o
   precedente `ErroArmazenamento`:
   - `ErroDb` — persistência SQLite (ex.: `SenhaIncorreta`, `BancoCorrompido`,
     `IoFalhou`, `SenhaVazia`, `CifraFalhou`).
   - `ErroCripto` — cifragem/decifragem/KDF (ex.: `AutenticacaoFalhou`,
     `ChaveInvalida`, `KdfFalhou`, `EntropiaIndisponivel`).
   - `ErroModelo` — download/validação de modelos (ex.: `RedeFalhou`,
     `ChecksumInvalido`, `UrlInvalida`, `Cancelado`).
   Cada enum vive na Foundation, ao lado da porta que o usa.
3. **Migração faseada** (ID-118 em 3 sub-PRs, minimiza raio de explosão de call
   sites): (a) `ICriptografia`, (b) `IRepositorioSessao`+`IRepositorioSegmentos`,
   (c) `IGerenciadorModelos`/`IDownloadModelos`. Build completo + suite verde entre
   cada sub-PR. TDD: teste que espera `.has_value()`/`.error()` falha contra `bool`.
4. **ID-187 funde-se em ID-118** — após a migração, "porta falível retorna bool
   opaco" deixa de ser verdade; ID-187 vira auditoria de fechamento (nenhum
   `virtual bool` falível remanescente).

## Consequências

**Positivas:** o chamador distingue causas e reage corretamente (ex.: senha errada
→ re-pedir; banco corrompido → restaurar backup); checagem exaustiva por tipo
(o compilador força tratar cada variante); coerência com `ErroArmazenamento`;
fim do anti-padrão "bool opaco esconde causa" (ID-244 — testes de ramo de erro).

**Custo aceito:** boilerplate de 3 enums + migração de todos os call sites
(`abrirBanco`/`salvarSessao`/etc.) — feito faseado para limitar risco. Alguns call
sites de UI passam a fazer `if (auto r = …; !r) tratar(r.error())`.

## Alternativas consideradas

- **Enum unificado `ErroFoundation`** (Q1-B). Rejeitada: acopla domínios distintos
  (cripto, db, modelo) num enum comum; um consumidor de cripto veria variantes de
  download que nunca ocorrem ali.
- **`std::expected<T, QString>`** (Q1-C). Rejeitada: mensagem livre perde a checagem
  exaustiva por tipo e contraria a lição "fail-secure por tipo" do ID-169 — o ponto
  inteiro é o *tipo* do erro guiar a reação, não um texto para log.
- **Manter `bool`** (status quo). Rejeitada: é o problema (ID-187/244).

## Reversibilidade

One-way-door de assinatura: reverter exige tocar todos os call sites de novo. Por
isso a decisão sobe ao líder e a migração é faseada com verificação entre passos.
O contrato em si (qual enum) é two-way dentro de um domínio (adicionar variante é
aditivo; renomear não).
