# Spec — ID-293: Gestão nominal de falantes em runtime (W12)

**Data:** 2026-06-15 · **Status:** Aprovado pelo líder · **Design:** capitolino-cpo (orquestrador) · **Decisões clínicas:** petrus (Chief Medical Officer)

## Problema

A diarização só **renomeia automaticamente** os falantes detectados. Falta ao médico gerir a lista nominal durante a sessão, e o pipeline viola a invariante clínica em dois pontos: o overflow do teto **absorve a fala no falante mais próximo** (`motor_diarizacao_pyannote.cpp:228`) e **não há gate** que impeça salvar um prontuário com falante sem nome.

## Invariante clínica (decisão do líder 2026-06-05, não-negociável)

- **NUNCA** "Desconhecido" e **NUNCA** chute (absorção) num prontuário.
- Toda voz = falante distinto **rastreável**. O teto do slider (ID-292) vira **AVISO, não corte**.
- **Gate de revisão obrigatória ao salvar:** o médico nomeia/funde/remove todos os falantes antes de gravar; o prontuário **não salva com ninguém sem nome**.

## Decisões aprovadas

| # | Decisão | Escolha |
|---|---|---|
| 1 | Escopo | **Decompor** em 293a/b/c (PRs faseados) |
| 2 | Gate de revisão | **Bloqueante** + botão "descartar como ruído" |
| 3 | Critério "nomeado" | **Exige nome/rótulo real** (PACIENTE_N não passa; aceita rótulos clínicos curtos: "Paciente", "Acompanhante", "Mãe") |
| 4 | Merge | **Reversível na sessão** (redirect de alias; consolida ao salvar) |
| 5 | Teto do slider | Aviso **visual forte, não-bloqueante** (default CPO) |
| 6 | Pré-seleção de presentes | **Ad-hoc** (cadastro de recorrentes = épico LGPD futuro) |
| 7 | Merge no backend | **Funde os embeddings** (senão o falante ressuscita na fala seguinte) |

## Arquitetura relevante (já desacoplada)

`segmentosExibidos_[].falante_id` é ID **opaco** (`MEDICO`, `PACIENTE_1`…); o nome visível é resolvido por lookup em `aliasesAtuais_` (`QMap<id,nome>`) na renderização. Persistência: `AliasMap` cifrado no SQLite via `aliasCache_->escreverAlias`. **Consequência:** o merge redireciona aliases em runtime sem reescrever segmentos cifrados (consolidação só no salvar).

## Plano faseado

### ID-293a — Política de overflow clínico (backend) — esforço P, risco baixo
- `motor_diarizacao_pyannote.cpp:219-238`: remover o bloco de absorção; **sempre criar `PACIENTE_N`** rastreável; quando `size >= limiteFalantes()` emitir sinal de aviso (`tetoExcedido`) sem cortar.
- `limiteFalantes()` deixa de ser corte → vira limiar de aviso. Conferir todos os leitores.
- TDD: teste de unidade prova que estourar o teto cria falante novo (não absorve).
- Agentes: `backend-engineer` + `qa-engineer`.

### ID-293b — Gate de revisão obrigatória ao salvar/exportar (frontend) — esforço M
- `exportarTranscricao` (`janela_principal.cpp` ~1243) e `salvarSessao` (~797): antes de gravar, varrer `aliasesAtuais_`; se algum display casar com padrão genérico (`^PACIENTE_\d+$`, `^MANUAL_\d+$`, `Desconhecido`), abrir **diálogo de revisão bloqueante** listando pendentes, com nomear/fundir/remover inline + botão **"descartar como ruído"**. Só libera com zero pendências.
- Molde reutiliza o diálogo de aviso LGPD já existente no export.
- TDD: gate bloqueia com falante genérico; libera após nomear; descarte de ruído remove o falante.
- Agentes: `frontend-engineer` (+ `ux-writer` para microcopy, opcional).

### ID-293c — Gestão nominal em runtime (frontend + backend) — esforço G, risco médio
- `ListaFalantes` ganha: `adicionarFalanteManual`, `removerFalante`, `fundirFalantes(origem,destino)`, `preCarregarPresentes`; sinais correspondentes.
- Merge **reversível** via redirect de alias em runtime; consolidação (rewrite + re-encrypt com a DEK) no salvar.
- Backend recebe sinal de fusão → funde embeddings de origem em destino (não ressuscita).
- **LGPD:** todo manuseio de `falante_id`/alias em claro segue `zeroarMapPII`/`fill(QChar(0))`; UPDATE de segmentos cifrados re-encripta com a DEK da sessão (nunca plaintext).
- TDD: add/remove/merge reconciliam AliasMap + segmentos; merge não ressuscita falante.
- Agentes: `frontend-engineer` + `backend-engineer`, `qa-engineer` cobre o merge.

## Critério de aceitação transversal

Cada sub-item fecha com **build + suíte ctest verde isolada**. O CPO valida os critérios contra a invariante clínica antes de fechar cada fase. Nenhum caminho permite prontuário com falante anônimo após 293a+293b.

## Fora de escopo (itens futuros)

- Cadastro persistido de pacientes recorrentes (épico de gestão de pacientes, PII/LGPD pesada).
- Calibração PT-BR dos thresholds de match (0.85/0.70) — ID futuro.
