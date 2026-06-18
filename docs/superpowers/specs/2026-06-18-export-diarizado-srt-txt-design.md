# Export Diarizado (SRT + TXT) + Diarização de Consulta Longa — Design

**Goal:** Entregar a saída que diferencia o app do Speech Note — **transcrição diarizada com timestamps**, exportada em dois arquivos (`.srt` padrão + `.txt` com carimbo data-hora), e garantir que a diarização funcione em consultas de 1h+ sem travar o app. Esses arquivos alimentam (manualmente) uma LLM externa que monta o prontuário SOAP psiquiátrico.

**Architecture:** Reaproveita a infra de export já existente (`ControladorExport` + 5 formatadores + botão + QFileDialog + gate de revisão de falantes + máscara PII) e a diarização em lote já assíncrona (`diarizacaoLoteFuture_`). São dois consertos cirúrgicos, não features novas.

**Tech Stack:** C++23/Qt6, sherpa-onnx v1.13.3 (diarização cascateada pyannote-segmentation-3.0 + CAM++). **100% zero-Python (decisão vinculante do líder, 2026-06-18).**

---

## Decisões vinculantes (do líder)

1. **Stack 100% zero-Python sempre** — prioridade é distribuição rpm/deb/aur limpa. Sem NeMo/Sortformer/PyTorch.
2. **Acurácia da transcrição já é suficiente** (nível Speech Note) — não otimizar mais (YAGNI). Medido: janela 10/18/28s têm acurácia ~igual; erros são nomes próprios estrangeiros (inerentes).
3. **Diarização de consulta longa = lote assíncrono em background** (arquitetura A). Medido: CPU 8-threads ~6,5min/1h (2x mais rápido que GPU). RAM trivial (230MB/h vs 31GB).
4. **Export = 2 arquivos**: `.srt` PADRÃO (timecode relativo) + `.txt` formato `dd/mm/yyyy - HH:mm:ss.xxx` (24h).
5. **SP2 (LLM→prontuário) é externo/manual** — fora deste escopo. Futuro cloud-LLM in-app seria C++ HTTP, pós-release.

---

## Escopo

**Dentro (este design):**
- SP1a — Conserto do timecode do SRT (relativo) + formato data-hora do TXT + export dos 2 arquivos.
- SP1b — Diarização de consulta longa: CPU `num_threads=8` + verificação da UX de progresso no stop.

**Fora (pós-release, specs separadas):**
- SP2 — Pipeline LLM → prontuário SOAP psiquiátrico (externo/manual por ora; futuro C++ cloud HTTP).
- SP3 — Migrar diarização para Sortformer quando/se o sherpa-onnx integrar (acompanhar releases).
- ID-344 (`[falando_juntos]`) e ID-349 (AGC) seguem no backlog, não neste design.

---

## Component Design

### SP1a — Export diarizado com timestamps

**Problema medido:** `FormatadorSRT::formatar` usa `seg.ts_ms` direto no timecode. `ts_ms` é tempo Unix absoluto (`QDateTime::currentMSecsSinceEpoch()`, ~1.7e12 ms) → o SRT sai com timecode tipo `473829:12:05` em vez de `00:00:10` relativo. O TXT usa `seg.toDisplayString()` que produz um formato diferente do pedido.

**Mudança 1 (SIMPLIFICAÇÃO no planejamento) — `FormatadorSRT` auto-ancorado no 1º segmento (`src/utils/formatador_srt.cpp`):**
Decisão de planejamento: em vez de mudar a interface `IFormatador` e fazer o `ControladorExport` repassar `inicioSessaoMs` (acoplamento e ripple em 5 formatadores + getter na Foundation + persistência pós-stop), o SRT **deriva o âncora dos próprios segmentos**: o 1º segmento (mais cedo, pois vêm ordenados por ts_ms) é o tempo 0. Self-contained, zero mudança de interface.
```cpp
const int64_t ancora = segs.isEmpty() ? 0 : segs.front().ts_ms; // 1º (mais cedo) = 00:00:00
// ...por segmento:
int64_t t_inicio = std::max<int64_t>(0, seg.ts_ms - ancora);
int64_t t_fim = (i + 1 < segs.size())
                    ? std::max<int64_t>(0, segs[i + 1].ts_ms - ancora)
                    : t_inicio + 2000;
```
Mantém `formatarTempoSRT` (já produz `HH:MM:SS,mmm`), agora alimentado com o valor relativo. Resultado: SRT padrão válido (`00:00:00,000 --> 00:00:02,500 ...`), com falante (`pessoa_x: texto` ou alias). **`IFormatador` e `ControladorExport` NÃO mudam** (Mudanças 1 e 4 originais ELIMINADAS).

**Mudança 3 — `FormatadorTXT` usa o formato do líder (`src/utils/formatador_txt.cpp`):**
Substituir `seg.toDisplayString(nome)` por uma linha no formato exato:
```cpp
const QString carimbo =
    QDateTime::fromMSecsSinceEpoch(seg.ts_ms, QTimeZone::systemTimeZone())
        .toString("dd/MM/yyyy - HH:mm:ss.zzz");   // 24h, ms com 3 casas
ts << carimbo << " | [" << nome << "]: " << seg.texto << "\n";
```
Saída por linha: `18/06/2026 - 00:30:12.345 | [Médico]: texto` (falante entre colchetes, separador `|`). `dd/MM/yyyy - HH:mm:ss.zzz` = exatamente `dd/mm/yyyy - HH:mm:ss.xxx` (24h). Absoluto (com data) — correto para o TXT (a LLM sabe o dia/hora de cada fala). NÃO altera `SegmentoTranscricao::toDisplayString` (evita efeito colateral em outros usos).

**Mudança 4 — `ControladorExport` repassa `inicioSessaoMs` (`include/app/controlador_export.hpp` + `.cpp`):**
Adicionar `int64_t inicioSessaoMs = 0` ao `exportar(...)` e repassar ao `->formatar(...)`. A `JanelaPrincipal` obtém o início da sessão da Foundation (já existe `inicioSessaoMs_`; expor um getter `int64_t inicioSessaoMs() const` se ainda não houver) e passa ao chamar `exportar`.

**Mudança 5 — Exportar os 2 arquivos juntos (`src/frontend/janela_principal.cpp`):**
Nova ação "Exportar diarizado (SRT + TXT)" (ou estender a ação atual): com um `pathDestino` base escolhido no QFileDialog, chama `controladorExport_->exportar(..., idFormato=1 /*SRT*/, ..., base+".srt", inicioSessaoMs)` e `exportar(..., idFormato=2 /*TXT*/, ..., base+".txt", inicioSessaoMs)`. O gate de revisão de falantes e a máscara PII (já no fluxo) rodam uma vez antes dos dois.

### SP1b — Diarização de consulta longa

**Problema medido:** a diarização cascateada roda a ~4,5x tempo-real → 1h ≈ 11-13min em GPU. A diarização **já é assíncrona** no stop (`diarizacaoLoteFuture_ = QtConcurrent::run(...)` em `foundation.cpp:1386`), `diarizacaoEmProgresso(bool)` já sinaliza, e `sessaoCarregada` já re-renderiza ao concluir → **o stop NÃO trava**. Falta acelerar e confirmar a UX.

**Mudança 6 — CPU multi-thread no `MotorDiarizacaoSherpa` (`src/backend/motor_diarizacao_sherpa.cpp`):**
A medição mostrou CPU-8threads (6,5min/1h) ~2x mais rápido que GPU (11min) E libera a VRAM para o whisper (sem contenção). Trocar `num_threads = 1` por:
```cpp
const int32_t nThreads = std::clamp<int32_t>(
    static_cast<int32_t>(std::thread::hardware_concurrency()), 1, 8);
config.segmentation.num_threads = nThreads;
config.embedding.num_threads = nThreads;
```
e forçar provider CPU para a diarização em lote (`provider = "cpu"`), independente do `forcarCpu_` do toggle de UI — a diarização em lote roda em CPU por decisão de performance (medida), enquanto o whisper segue na GPU. Documentar no comentário o porquê (medição: CPU 8-threads bate a GPU para estes modelos pequenos).

**Mudança 7 — UX de progresso no stop (`src/frontend/janela_principal.cpp`):**
Verificar/garantir que ao parar, enquanto `diarizacaoEmProgresso(true)`, a UI mostra um indicador não-bloqueante ("Identificando falantes…") e o texto JÁ aparece com falantes provisórios; ao `sessaoCarregada` (fim da diarização), os rótulos `pessoa_x` aparecem e o status volta a "Pronto". Sem barra modal/travamento. (Provável que já exista via `diarizacaoEmProgresso` — confirmar e ajustar o texto/estado se preciso.)

---

## Data Flow

```
Gravação → finais transcritos (~10s) persistidos com falante_pendente
  ↓ Parar
pararSessao: flush + drena workers + dispara diarizarLote ASSÍNCRONO (retorna na hora)
  ↓ (UI mostra texto + "Identificando falantes…")
diarizarLote (worker CPU 8-threads, ~6,5min/1h): diariza pcmSessao → atribui pessoa_x por sobreposição → UPDATE no banco → emit sessaoCarregada
  ↓
onSessaoCarregada: re-render com falantes + status "Pronto"
  ↓ Exportar diarizado (SRT+TXT)
gate revisão falantes (renomear pessoa_x → Médico/Paciente) → máscara PII →
  FormatadorSRT (timecode relativo) → base.srt
  FormatadorTXT (dd/MM/yyyy - HH:mm:ss.zzz) → base.txt
```

## Error Handling

- `inicioSessaoMs == 0` (não setado): SRT cai em timecode absoluto (degradação visível, não crash) — improvável pois `inicioSessaoMs_` é setado em `iniciarSessao`.
- `ts_ms < inicioSessaoMs` (clock skew): `std::max(0, …)` garante timecode não-negativo.
- Diarização falha/modelos ausentes: comportamento atual preservado (segmentos ficam com falante pendente; export ainda gera SRT/TXT sem rótulo de pessoa).
- `hardware_concurrency()` retorna 0 (indeterminado): `std::clamp(…, 1, 8)` garante ≥1 thread.

## Testing

- `tests_formatador_srt` (existe): atualizar/estender para verificar **timecode relativo** — passar `inicioSessaoMs` e asserir `00:00:0X,XXX`, não o epoch absoluto. Caso de borda: `ts_ms < inicioSessaoMs` → `00:00:00,000`.
- Novo caso em teste de formatador TXT: asserir o formato `dd/MM/yyyy - HH:mm:ss.zzz <falante>: <texto>` (regex no carimbo).
- `ControladorExport`: caso que verifica os 2 arquivos gerados (`.srt` + `.txt`) com o `inicioSessaoMs` repassado.
- SP1b: a diarização async já tem cobertura (`tests_diarizacao_sherpa`); adicionar verificação de que `num_threads` é derivado de `hardware_concurrency` (clamp 1..8) — teste do layout/constante.
- Build completo + ctest verde no fluxo principal antes de cada commit.

---

## Waves / Priorização (anti-retrabalho)

| Onda | Itens | Pré-req | Paralelizável | Por quê nesta ordem |
|------|-------|---------|---------------|---------------------|
| **W1** | SP1a (mudanças 1-5): SRT relativo + TXT formato + export 2 arquivos | — | M2/M3 em paralelo (formatadores independentes) | É o **deliverable** que iguala+supera o Speech Note; independe da diarização; menor e mais valioso (WSJF alto). |
| **W2** | SP1b (mudanças 6-7): diarização CPU-8threads + UX progresso | — | independe de W1 | Destrava a consulta de 1h; pequeno; pode rodar em paralelo a W1, mas separado para isolar risco. |
| **W3** | Testes de fechamento (T2-T15 aplicáveis) + auditoria do que mudou | W1, W2 | — | Downstream de código (regra inviolável: teste/auditoria depois do que cobre). |

W1 primeiro por valor (é o objetivo do líder). W1 e W2 são independentes — podem ser feitos em paralelo por agentes distintos (backend para formatadores/motor, frontend para a ação de export e UX), mas mantidos como ondas separadas para isolar o raio de risco.

**Pós-release (fora deste plano):** SP2 (LLM externo→C++ cloud), SP3 (Sortformer), ID-344, ID-349.
