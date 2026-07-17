# Plano de migração — arquitetura híbrida C++/Python (ondas W-M0…W-M5)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recomendado) ou superpowers:executing-plans para implementar este plano tarefa-a-tarefa. Os passos usam checkbox (`- [ ]`) para tracking.

**Goal:** Migrar a diarização + transcrição-final do transcritor médico para uma arquitetura híbrida — C++ mantém corpo (UI/cripto/SQLite/keystore/LGPD/captura) + ASR ao vivo (whisper.cpp); Python roda no STOP como sidecar isolado (whisperX + pyannote community-1) que devolve texto final + falante + overlap.

**Architecture:** Fronteira única = o momento do STOP. O C++ fala com o sidecar por um contrato JSON versionado (`QProcess`, stdin/stdout). Modelos rodam na GPU (RTF CPU inviável); o resto em CPU. Sem daemon (YAGNI): sidecar é subprocess per-job.

**Tech Stack:** C++23/Qt6 (existente) · Python 3.11 + whisperX + pyannote.audio (community-1, CC-BY-4.0) + wav2vec2-pt align · pyannote.metrics + jiwer (harness de medição) · podman/CI `claudio` para o stack pesado.

**Data:** 2026-07-16 · **Autor:** Caetano (CTO) · **Base:** design aprovado
(`docs/superpowers/specs/2026-07-16-hibrido-cpp-python-design.md`, §12 = achados do spike),
parecer legal (`2026-07-16-parecer-legal-pyannote-whisperx.md`, GO condicional) e código real citado abaixo.
**Executor:** a thread principal faz o fan-out dos implementers e integra (build cercado
`systemd-run --scope -p MemoryMax=8G -p MemorySwapMax=0 … -j4`, commit citando o ID).
**Regra:** implementer ≠ reviewer; relatório de agent não é prova — a thread re-verifica build+claims.

---

## 0. O CONTRATO C++↔Python (a peça central)

O contrato é a fronteira que desacopla os dois mundos. Versão explícita (`versao_contrato: 1`);
qualquer mudança incompatível → bump + adaptação dos dois lados no MESMO commit.

### 0.1 Transporte

- C++ (`QProcess`) → sidecar: **JSON via stdin** (UTF-8, uma leitura até EOF).
  **NUNCA por argv** — o embedding do médico é biométrico e argv vaza em `/proc/PID/cmdline`.
  argv leva só `["-m", "transcritor_sidecar"]` (+ `--modo enroll|diarize` redundante p/ debug).
- Sidecar → C++: **JSON via stdout** (única coisa no stdout). Logs/progresso → **stderr**
  (linhas `PROGRESSO <fase> <pct>` parseáveis; resto livre). Exit code: `0` ok; `≠0` falha
  (o JSON de erro em stdout tem precedência sobre o exit code se ambos presentes).
- Áudio: **path de WAV** (16k mono s16), nunca PCM inline no JSON (tamanho + parsing).

### 0.2 Params (C++ → sidecar, stdin)

```json
{
  "versao_contrato": 1,
  "modo": "diarize",
  "wav": "/run/user/1000/transcritor/sess_ab12.wav",
  "idioma": "pt",
  "device": "auto",
  "modelos": {
    "whisper_dir":  "<modelos>/faster-whisper-large-v3",
    "align_dir":    "<modelos>/wav2vec2-xlsr-53-portuguese",
    "pyannote_dir": "<modelos>/pyannote-community-1"
  },
  "min_speakers": 2,
  "max_speakers": 4,
  "embedding_medico": null,
  "embedding_medico_dim": 0,
  "batch_size": 8,
  "timeout_interno_s": 600
}
```

- `modo`: `"diarize" | "enroll"`. Modo `enroll`: só `versao_contrato, modo, wav, device, modelos.pyannote_dir` obrigatórios.
- `device`: `"cuda" | "cpu" | "auto"` (auto = cuda se disponível).
- `min/max_speakers`: vem do UX "pessoas na consulta" (design §4; achado do spike — supersede o `num_clusters` do sherpa).
- `embedding_medico`: `[float…]` WeSpeaker decifrado só em memória, ou `null` (sem enroll).
- Dirs de modelo: paths LOCAIS (clone/tarball) — nunca IDs de HuggingFace (offline forçado).

### 0.3 Saída `diarize` (sidecar → stdout)

```json
{
  "versao_contrato": 1,
  "ok": true,
  "modo": "diarize",
  "duracao_audio_ms": 240000,
  "palavras": [
    {"inicio_ms": 120, "fim_ms": 480, "texto": "bom", "falante": "pessoa_0",
     "score": 0.87, "overlap": false}
  ],
  "segmentos": [
    {"inicio_ms": 100, "fim_ms": 5300, "texto": "bom dia, pode sentar",
     "falante": "pessoa_0", "overlap": false}
  ],
  "turnos_overlap": [
    {"inicio_ms": 61000, "fim_ms": 63500, "falantes": ["pessoa_0", "pessoa_1"]}
  ],
  "mapa_falantes": {
    "pessoa_0": {"rotulo_sugerido": "MEDICO",   "similaridade_medico": 0.91},
    "pessoa_1": {"rotulo_sugerido": "pessoa_1", "similaridade_medico": 0.34}
  },
  "metricas": {"device": "cuda", "rtf": 0.38, "num_falantes_detectados": 2,
               "versoes": {"whisperx": "…", "pyannote": "…", "sidecar": "1.0.0"}}
}
```

Semântica (incorpora os fatos do spike, design §12):
- `segmentos`/`palavras` derivam de **`output.exclusive_speaker_diarization`** (casa com o
  word-assignment do whisperX); `turnos_overlap` deriva de **`output.speaker_diarization`**
  (marca `[falando_juntos]`). Palavra/segmento com interseção num turno de overlap → `overlap: true`.
- **Rótulos já normalizados pelo sidecar**: `pessoa_0, pessoa_1, …` por **ORDEM DE PRIMEIRA
  APARIÇÃO** na diarização exclusiva (preserva a invariante de `IDiarizadorLote.hpp` — o
  `SPEAKER_XX` cru do pyannote NÃO vaza pelo contrato). Função pura, testada.
- `mapa_falantes.rotulo_sugerido = "MEDICO"` SÓ quando `embedding_medico` veio nos params E
  `similaridade_medico ≥ limiar` (inicial 0.60, **calibrar com o harness W-M0** — constante
  nomeada, não decisão final). Invariante clínica: **nunca inferir o médico pela ordem de
  fala** — só por timbre registrado. Sem embedding → todos `pessoa_N`, sem crash.
- `similaridade_medico` sempre presente quando houve embedding (a UI pode mostrar confiança).

### 0.4 Saída `enroll`

```json
{"versao_contrato": 1, "ok": true, "modo": "enroll",
 "embedding": [0.031], "dim": 256, "modelo_embedding": "wespeaker (pyannote community-1)"}
```

O C++ cifra (AES-256-GCM, padrão `nome_medico_enc`) e persiste `embedding + dim + modelo_embedding`
juntos — embeddings de modelos diferentes não são comparáveis (lição ID-288): se
`modelo_embedding` mudar, o app exige re-enroll em vez de comparar lixo.

### 0.5 Erros (contrato de falha)

```json
{"versao_contrato": 1, "ok": false, "modo": "diarize",
 "erro": {"codigo": "MODELO_AUSENTE", "mensagem": "pyannote_dir não contém config.yaml", "fase": "carga"}}
```

Códigos fechados (enum dos dois lados): `PARAMS_INVALIDOS`, `WAV_AUSENTE`, `WAV_INVALIDO`,
`MODELO_AUSENTE`, `SEM_GPU` (device=cuda pedido e indisponível), `FALHA_INFERENCIA`,
`VERSAO_CONTRATO`. No C++ vira `std::expected<ResultadoSidecar, ErroSidecar>` — **enum novo por
domínio** (ADR-0003; NÃO reusar `ErroModelo`), com os casos do sidecar + os do processo:
`SidecarAusente`, `Timeout`, `SaidaInvalida`, `Crash`.

### 0.6 Invariantes transversais

- **Offline forçado no código do sidecar** (não só no ambiente): `os.environ["HF_HUB_OFFLINE"]="1"`
  e `TRANSFORMERS_OFFLINE="1"` ANTES de qualquer import de ML (condição vinculante 3 do parecer legal).
- Tempos sempre `*_ms` inteiros, âncora = posição-no-WAV desde 0 (o C++ soma `inicioSessaoMs` se
  precisar de wall-clock).
- stdout do sidecar contém PII (texto do paciente) → o C++ trata o buffer como sensível
  (não logar; anonimizar via `AnonimizadorLGPD` se precisar diagnosticar).

---

## 1. ROADMAP de ondas

```
W-M0 (harness DER/cpWER)──┐
                          ├─→ W-M2 (integração C++) ─→ W-M3 (âncora médico) ─→ W-M4 (UX+download+CC-BY)
W-M1 (sidecar Python) ────┘                                                        │
                                              (sidecar validado em produção) ─→ W-M5 (higienização ID-400)
```

W-M0 e W-M1 são **independentes e paralelizáveis** (arquivos disjuntos: `tools/eval/` vs `sidecar/`).
W-M2 depende de W-M1 (consome a fixture de JSON real). W-M0 não bloqueia nada — mas calibra o
limiar do MEDICO (W-M3) e dá o número que justifica o pivô.

| Onda | Objetivo | Arquivos principais | Depende | Gated por |
|---|---|---|---|---|
| **W-M0** | Harness DER/cpWER/WER + 1º DER real | `tools/eval/` (novo, Python) | — | anotação quem-falou-quando do líder (gate leve: harness sai antes, o número espera a anotação) |
| **W-M1** | Sidecar whisperX (diarize+enroll, JSON do contrato, offline) | `sidecar/` (novo, Python) | — | teste `pesado` roda no CI `claudio`/container, não no laptop |
| **W-M2** | C++ chama o sidecar no STOP, substitui `diarizarLote` | `foundation.cpp`, novo port + adapter QProcess, `gerenciador_banco.cpp` | W-M1 (fixture JSON) | — |
| **W-M3** | Enrollment do médico via sidecar (WeSpeaker) + rótulo MEDICO | `doctor_lock.cpp`, adapter, settings cifrados | W-M1, W-M2 | limiar calibrado com W-M0 |
| **W-M4** | UX min/max_speakers + download pyannote redistribuído + CC-BY "Sobre" | `painel_configuracoes.cpp`, `gerenciador_modelos.cpp`, tela Sobre | W-M2 | condições 1-4 do parecer legal |
| **W-M5** | Higienização ID-400: aposentar ~2.000 LOC C++ | motores sherpa/segmentador/embeddings + suítes + CMake | sidecar EM PRODUÇÃO e validado pelo líder | decisão explícita do líder |

### W-M2 — Integração C++ (alto nível; detalho onda a onda)

- **Novo port** `include/foundation/IAnalisadorPosSessao.hpp`: contrato assíncrono (QObject
  abstrato só-sinais, padrão ADR-0001/ID-183) — `analisar(wavPath, ParamsAnalise)` no concreto;
  sinais `analiseConcluida(ResultadoSidecar)`, `analiseFalhou(ErroSidecar)`, `progresso(fase, pct)`.
  NÃO estender `IDiarizadorLote` (retorna só turnos; o sidecar retorna texto final + falante +
  overlap — contrato fundamentalmente diferente, mesma razão que criou o `IDiarizadorLote`).
- **Adapter** `src/backend/analisador_sidecar.cpp`: monta params JSON, `QProcess` com timeout de
  guarda (dimensionado por duração do áudio × RTF medido + margem), parse/validação do JSON,
  mapeamento de erro tipado. Testável com um **script fake** que cospe a fixture de W-M1
  (sem Python ML no teste C++).
- **WAV temporário**: extrair a escrita WAV de `src/backend/leitor_escritor_arquivos.cpp:17-159`
  (`WavHeader`) para util compartilhado (DRY). Gravar em `$XDG_RUNTIME_DIR/transcritor/` (tmpfs,
  0700 — PCM nunca toca disco magnético), arquivo 0600, overwrite com zeros + remove após o JSON
  (design §8; LGPD).
- **Foundation**: o bloco do STOP em `src/foundation/foundation.cpp:1406-1428` (hoje
  `QtConcurrent::run → diarizarLote`) passa a: liberar VRAM do whisper.cpp ao vivo → escrever WAV
  do `pcmSnapshot` → disparar o adapter. No `analiseConcluida`: **substituir** os segmentos ao
  vivo da sessão pelos finais (texto re-transcrito + falante já atribuído) numa transação —
  novo método no repo (`gerenciador_banco.cpp`, padrão `IRepositorioSegmentos` ISP) tipo
  `substituirSegmentosSessao(sessaoId, segmentosFinais)` — e re-render via `sessaoCarregada`
  (mesmo caminho de `foundation.cpp:899-907`).
- **Depreciação**: `atribuirFalantesPorSobreposicao` (`foundation.cpp:786`) e `diarizarLote`
  (`foundation.cpp:840`) ganham `[[deprecated]]` e ficam como fallback até W-M5 (padrão ID-149).
  Falha/timeout/sidecar ausente → sessão fica com a transcrição ao vivo + aviso de UI distinto
  (design §8, ID-375). O app NUNCA trava esperando o sidecar.
- **Testes**: reconciliação/substituição com JSON sintético; adapter com script fake (ok, erro,
  timeout, stdout lixo, crash); zero regressão nas 46 suítes.

### W-M3 — Âncora do médico (alto nível)

- `DoctorLock::finalizar()` (`src/frontend/doctor_lock.cpp:167-175`) troca
  `motorDiarizacao_->extrairEmbedding(...)` (CAM++ 192, morre em W-M5) por: gravar o buffer de
  calibração em WAV temp (mesmo util de W-M2) → sidecar modo `enroll` → embedding WeSpeaker.
  Vira **assíncrono** (sidecar leva segundos; hoje o fluxo é síncrono) — progress + estado na UI.
- Persistência: embedding + dim + `modelo_embedding` **cifrados** (AES-256-GCM, padrão de
  `kDoctorNomeMedicoEnc` em `doctor_lock.cpp:177-204`); zeroing do plaintext.
- No STOP, o C++ decifra e injeta `embedding_medico` nos params; UI mostra o rótulo sugerido
  MEDICO (editável — sugestão, não imposição).
- Sem enroll → params sem embedding → `pessoa_N` (degradação já garantida pelo contrato §0.3).

### W-M4 — UX + distribuição do modelo + atribuição (alto nível)

- **UX**: `comboAcompanhantes_` já existe (`src/frontend/painel_configuracoes.cpp:138-146`,
  ID-351, `n_falantes = 2 + acompanhantes`) → mapear para `min_speakers=2`,
  `max_speakers=2+acompanhantes` nos params (supersede o uso do `spinMaxFalantes_` para o
  clustering sherpa). Revisar tooltips (ux-writer).
- **Download**: entrada nova no catálogo do `gerenciador_modelos.cpp` (padrão de
  `urlParaModelo()`/`nomeArquivoFinal()`, `gerenciador_modelos.cpp:111-177`): tarball do clone
  do community-1 + wav2vec2-pt + whisper-CT2, sha256 via `ModelChecksum`, path confinado —
  hospedagem = decisão do líder junto com o empacotamento (DEFERIDO; até lá, dev usa clone local).
- **Legal (condições vinculantes do parecer)**: (1) atribuição CC-BY-4.0 na tela "Sobre →
  Licenças de terceiros" + `THIRD-PARTY-LICENSES` (reusar infra ID-298); citar Plaquet23 +
  Wang2023/WeSpeaker + Landini2022; (2) segregação AGPL × CC-BY no EULA (texto com Cláudio/CLO);
  (3) teste de ausência de egress (o teste offline de W-M1 é o artefato, padrão ID-299);
  (4) arquivar print datado do gate HF (verificar se o spike já guardou; senão, fazer JÁ).

### W-M5 — Higienização ID-400 (alto nível, SÓ após validação em produção)

- Remover: `motor_diarizacao_sherpa.cpp` (197), `segmentador_pyannote.cpp` (460),
  `motor_diarizacao_pyannote.cpp` (374), `motor_sherpa_whisper.cpp` (325),
  `src/middleware/gerenciador_embeddings.cpp` (736) + headers + suítes correspondentes
  (`test_diarizacao_sherpa`, `test_segmentador_pyannote`, `test_sherpa_whisper`,
  `test_embeddings_fbank`, partes de `test_motor_diarizacao`) + dep `sherpa-onnx` do CMake
  (verificar que nada mais linka).
- Atenção dominó: `foundation.cpp:1454-1470` (`fundirFalantes`/`removerFalante`) faz
  `dynamic_cast<MotorDiarizacaoPyannoteCpp*>` — redirecionar a gestão nominal para o novo mundo
  (rename de alias via `alias_map`, sem motor) ANTES de deletar o concreto.
- `IDiarizadorLote`/`atribuirFalantesPorSobreposicao`/`diarizarLote` saem juntos.
- Gate: **decisão explícita do líder** ("o sidecar está validado") — nunca por iniciativa de agent.

---

## 2. DETALHE bite-sized — W-M0 (harness de medição)

**Objetivo:** medir DER/cpWER/WER de verdade. Harness Python puro (jiwer + pyannote.metrics),
vive em `tools/eval/`, roda em CPU no laptop (métricas não precisam de GPU nem do stack ML pesado).
**Venv FORA do repo** (IDrive/cloud-sync): `/var/tmp/transcritor-eval-venv`.
**Golden existente:** `~/.local/share/transcritor-golden/voz_conversa_2falantes_2026-07-16.wav`
(3 vozes, overlap) + `.groundtruth.md` — que hoje SÓ tem nº de falantes, **sem** quem-falou-quando.

> **GATE (pedido ao líder):** anotar a gravação de 3 vozes por turno (`inicio_s fim_s falante`,
> precisão ~0,5 s basta; ~4 min de áudio ≈ 15-20 min ouvindo no Audacity).
> O harness fica pronto ANTES; o primeiro DER real sai na hora que a anotação chegar.

Passos (TDD; cada um = teste vermelho → implementação → verde → commit):

- [ ] **Passo 1 — Setup (5 min).**
  `python3 -m venv /var/tmp/transcritor-eval-venv && /var/tmp/transcritor-eval-venv/bin/pip install jiwer pyannote.metrics pytest`
  Criar `tools/eval/README.md` (2 linhas) e `tools/eval/tests/__init__.py`.
  Critério: `pytest --collect-only tools/eval/tests` roda sem erro.

- [ ] **Passo 2 — Teste: parser de anotação → RTTM (vermelho).** `tools/eval/tests/test_anotacao.py`:
  dado texto `"0.0 4.2 medico\n4.0 9.1 paciente"`, `parse_anotacao()` devolve turnos;
  `para_rttm()` serializa RTTM válido (`SPEAKER <uri> 1 <ini> <dur> <NA> <NA> <falante> <NA> <NA>`).
  Casos: overlap entre turnos (permitido), linha vazia/comentário `#`, fim < início → `ValueError`.
  `cd tools/eval && /var/tmp/transcritor-eval-venv/bin/pytest tests/test_anotacao.py` → FALHA.

- [ ] **Passo 3 — Implementar `tools/eval/anotacao.py` (verde).** Funções puras, stdlib only.
  Commit: `feat(eval): parser de anotação simples → RTTM [W-M0]`.

- [ ] **Passo 4 — Teste: DER (vermelho).** `tools/eval/tests/test_der.py`: ref==hyp → DER 0.0;
  hyp com metade do tempo trocado de falante → DER ≈ 0.5 (tolerância 1e-6);
  usa `pyannote.metrics.diarization.DiarizationErrorRate` com `pyannote.core.Annotation`
  em memória. FALHA.

- [ ] **Passo 5 — Implementar `tools/eval/der.py` (verde).** `medir_der(ref_rttm, hyp_rttm) -> dict`
  (DER + miss/false alarm/confusion; e DER com `collar=0.25`, padrão da área).
  Commit: `feat(eval): DER via pyannote.metrics [W-M0]`.

- [ ] **Passo 6 — Teste: WER e cpWER (vermelho).** `tools/eval/tests/test_wer.py`: par ref/hyp com WER exato
  calculável à mão (10 palavras, 2 erros → 0.2); normalização (caixa, pontuação) explícita e
  testada; cpWER = WER por falante concatenado com pareamento de falantes que minimiza o erro
  (permutação — 2-4 falantes, força bruta basta). FALHA.

- [ ] **Passo 7 — Implementar `tools/eval/wer.py` (verde).** jiwer + normalizador próprio documentado (a
  normalização É parte da métrica; fixá-la evita números incomparáveis entre rodadas).
  Commit: `feat(eval): WER/cpWER via jiwer [W-M0]`.

- [ ] **Passo 8 — CLI `tools/eval/medir.py` (fumaça).** `medir.py der --ref x.rttm --hyp y.rttm`,
  `medir.py wer --ref ref.txt --hyp hyp.txt` → JSON no stdout (consumível por CI).
  Teste via `subprocess` com fixtures mínimas. Commit.

- [ ] **Passo 9 — Primeiro WER real (independente do gate).** Harness sobre o ditado:
  ref = `~/.local/share/transcritor-golden/voz_ditado_psiquiatria_2026-07-16.ref.txt`,
  hyp = transcrição atual do app (whisper.cpp q5_0). Registrar no groundtruth.md do golden
  (baseline C++ ao vivo — a régua que o sidecar terá que igualar/bater).

- [ ] **Passo 10 — Primeiro DER real (quando a anotação chegar).** Anotação → `ref.rttm` (passo 3);
  `hyp.rttm` do pyannote reusando `/var/tmp/transcritor-spike/diar_only.py` no container do
  spike (com `num_speakers=3` E auto — os dois números); `medir.py der`.
  Registrar DER no groundtruth.md + memória do projeto.
  **Aceitação da onda:** DER auto e forçado documentados, harness commitado com testes verdes.

**Fora de escopo (YAGNI):** dscore, DER por classe de overlap, dashboards.

---

## 3. DETALHE bite-sized — W-M1 (o sidecar)

**Objetivo:** `sidecar/` como pacote Python testável isolado: WAV fixture → JSON do contrato.
**Layout** (módulos leves separados dos pesados — testes rápidos NÃO importam whisperX):

```
sidecar/
  pyproject.toml                      # deps: whisperx; dev: pytest; marker "pesado"
  transcritor_sidecar/
    __init__.py                       # __version__
    __main__.py                       # stdin→dispatch→stdout; offline ANTES de importar ML
    contrato.py                       # dataclasses + validação (stdlib only)
    normalizacao.py                   # pessoa_N, MEDICO, overlap-flag (stdlib only, puro)
    pipeline.py                       # whisperX/pyannote (imports pesados SÓ aqui, lazy)
  tests/
    test_contrato.py  test_normalizacao.py  test_main_erros.py     # rápidos, laptop
    test_pipeline_pesado.py           # @pytest.mark.pesado — SÓ container/CI claudio
```

Passos:

- [ ] **Passo 1 — Esqueleto (5 min).** Layout acima + `pyproject.toml` (`requires-python=">=3.11"`, marker
  `pesado` em `[tool.pytest.ini_options]`). Critério: `python -m transcritor_sidecar` sai com
  erro limpo "params ausentes" (exit ≠ 0). Commit: `feat(sidecar): esqueleto do pacote [W-M1]`.

- [ ] **Passo 2 — Teste: parsing/validação de params (vermelho).** `tests/test_contrato.py`:
  params `diarize` válidos → objeto tipado com defaults (`device="auto"`, `batch_size=8`);
  `versao_contrato != 1` → `VERSAO_CONTRATO`; modo desconhecido, campo obrigatório ausente,
  `min_speakers > max_speakers`, embedding com dim inconsistente → `PARAMS_INVALIDOS` com
  mensagem específica. `pytest tests/test_contrato.py` → FALHA.

- [ ] **Passo 3 — Implementar `contrato.py` (verde).** `@dataclass Params` + `validar(dict)`;
  `montar_erro(codigo, mensagem, fase)`; `montar_saida_diarize(...)/enroll(...)`. Stdlib only.
  Commit: `feat(sidecar): contrato v1 — params+saída [W-M1]`.

- [ ] **Passo 4 — Teste: normalização de rótulos (vermelho).** `tests/test_normalizacao.py`:
  (a) `SPEAKER_03` aparecendo primeiro no tempo → `pessoa_0` (ordem de PRIMEIRA aparição, nunca
  o índice cru); (b) determinístico em empate (desempate por rótulo cru);
  (c) `sugerir_medico(similaridades, limiar)`: acima do limiar → MEDICO só no cluster de MAIOR
  similaridade; abaixo → ninguém; sem embedding → mapa sem MEDICO;
  (d) `marcar_overlap(palavras, turnos_overlap)`: interseção → `True`, fronteira exata
  (fim==inicio) → `False`. FALHA.

- [ ] **Passo 5 — Implementar `normalizacao.py` (verde).** Funções puras.
  Commit: `feat(sidecar): normalização pessoa_N + sugestão MEDICO + overlap [W-M1]`.
  *Estes testes são a codificação executável da invariante clínica — "nunca assumir o médico
  pela ordem" deixa de ser prosa e vira assert.*

- [ ] **Passo 6 — Teste: `__main__` caminhos de erro SEM ML (vermelho).** `tests/test_main_erros.py` via
  `subprocess.run([sys.executable, "-m", "transcritor_sidecar"], input=…)`:
  stdin vazio → `PARAMS_INVALIDOS`, exit 2; params ok mas `wav` inexistente → `WAV_AUSENTE`,
  exit 3; JSON de erro é a ÚNICA coisa no stdout (parse estrito). Nenhum destes caminhos importa
  whisperX (prova: roda em < 2 s sem o stack instalado). FALHA.

- [ ] **Passo 7 — Implementar `__main__.py` (verde).** Ordem interna obrigatória:
  (1) `os.environ["HF_HUB_OFFLINE"]="1"; os.environ["TRANSFORMERS_OFFLINE"]="1"` — primeira
  linha executável, antes de QUALQUER import de ML (parecer legal, condição 3);
  (2) stdin → `contrato.validar`; (3) checagens baratas (wav/modelos existem);
  (4) só então `from .pipeline import executar` (lazy). stdout = json.dumps único; progresso em
  stderr. Commit: `feat(sidecar): __main__ com offline forçado + erros tipados [W-M1]`.

- [ ] **Passo 8 — Implementar `pipeline.py` (o teste é o `pesado`).** Portar o conhecimento de
  `/var/tmp/transcritor-spike/spike.py` + `diar_only.py`:
  `whisperx.load_model(whisper_dir, device, language="pt")` → `transcribe(batch_size)` →
  `whisperx.align(...)` (align_dir local) → `Pipeline.from_pretrained(pyannote_dir)` +
  `.to(torch.device(device))` → diarização com `min/max_speakers` →
  `exclusive_speaker_diarization` p/ atribuição + `speaker_diarization` p/ overlap →
  `whisperx.assign_word_speakers` → normalização → saída do contrato.
  Modo `enroll`: embedding WeSpeaker do WAV pelo MESMO modelo do pipeline (o spike confirmou
  embedding=WeSpeaker). `device="auto"` → cuda se `torch.cuda.is_available()`; `"cuda"`
  explícito sem CUDA → `SEM_GPU`. Commit: `feat(sidecar): pipeline whisperX→align→pyannote [W-M1]`.

- [ ] **Passo 9 — Teste pesado de contrato (container).** `tests/test_pipeline_pesado.py` (`@pytest.mark.pesado`):
  sidecar ponta a ponta sobre `voz_conversa_2falantes_2026-07-16.wav` (montado no container;
  NUNCA copiado pro repo — voz é biométrico, repo é cloud-sync). Asserts: JSON valida contra o
  contrato; `min=2/max=4` → `num_falantes_detectados ∈ [2,4]`; `turnos_overlap` não-vazio (a
  gravação TEM overlap); tempos monotônicos em `[0, duracao_audio_ms]`; rótulos `pessoa_N`
  contíguos desde 0; **teste de egress**: rodar com `--network=none` no podman → sucesso prova
  offline (artefato de conformidade, condição 3 + padrão ID-299).
  Ambiente: reusar o container do spike (`/var/tmp/transcritor-spike/`, Python 3.11, `--memory=8g`).
  Comando: `podman run --network=none -v ~/.local/share/transcritor-golden:/golden:ro -v $REPO/sidecar:/sidecar … pytest -m pesado`.
  No CI `claudio`: mesmo container, job dedicado (não roda no dev-loop do laptop).
  Commit: `test(sidecar): contrato E2E no container + prova de egress zero [W-M1]`.

- [ ] **Passo 10 — Fixture-ponte para W-M2 (2 min).** Salvar UMA saída real — **rodada sobre WAV
  sintético/não-biométrico** (10 s de tons/TTS livre com 2 "falantes" sintéticos) — em
  `tests/fixtures/sidecar_saida_exemplo.json` no repo C++. É o gabarito que os testes C++ de
  W-M2 parseiam sem Python. ⚠️ NUNCA a saída da voz do líder (texto+timing = dado pessoal;
  repo = cloud-sync). Commit.

- [ ] **Passo 11 — Aceitação da onda:** testes rápidos verdes no laptop sem stack ML (`pytest -m "not pesado"` < 10 s);
  teste pesado verde no container com `--network=none`; fixture-ponte commitada; RTF com GPU
  medido e registrado (se o CI tiver GPU; senão medir 1x na máquina do líder — informa o
  timeout de W-M2).

---

## 4. RISCOS, GATES e PERGUNTAS AO LÍDER

| # | Item | Tratamento |
|---|---|---|
| R1 | **Empacotamento app+venv** (PyInstaller/uv/container/sistema) | **DEFERIDO pelo líder** (design §11). NÃO planejado aqui. Consequência: W-M4 hospeda modelos mas a distribuição do RUNTIME Python fica aberta; até lá o sidecar roda de venv de dev documentado. |
| R2 | **LLM→SOAP** | Spec própria, opt-in nascendo DESLIGADO (design §11). Fora deste plano. |
| R3 | Teste pesado no laptop | PROIBIDO no dev-loop: roda no CI `claudio` (container fedora:42) ou container local explícito. Build C++ SEMPRE cercado (`systemd-run --scope -p MemoryMax=8G -p MemorySwapMax=0 … -j4`); agents não buildam. |
| R4 | DER real pode decepcionar em overlap denso | O harness W-M0 existe pra isso: número ANTES de W-M3/W-M4 avançarem. Ainda assim já é melhor que o sherpa (87 falantes → 2-3). |
| R5 | Cold start do sidecar (~10 s) + inferência no STOP | Aceito por design (fronteira no stop). UI mostra progresso (sinal `progresso` do port W-M2). Daemon é plano B — não construir agora (YAGNI). |
| R6 | VRAM 4 GB | Sequencialidade garantida em W-M2: liberar o ctx do whisper.cpp ANTES do spawn (design §4). |
| R7 | Texto ao vivo ≠ texto final (re-transcrição muda o que o médico viu) | Decidido no design (§3). UI de W-M2 sinaliza a substituição ("texto final processado"). |
| G1 | **GATE líder:** anotação quem-falou-quando da gravação de 3 vozes | Destrava o passo 10 de W-M0. ~15-20 min de trabalho. |
| G2 | **GATE líder:** hospedagem dos pesos redistribuídos (junto com R1) | Trava só a parte de download de W-M4; resto da onda segue. |
| G3 | **GATE líder:** W-M5 só com declaração explícita "sidecar validado em produção" | Nunca por iniciativa de agent. |
| G4 | Print datado do gate HF (condição legal 4) | Verificar se o spike arquivou; senão, fazer imediatamente (custo ~0). |
| P1 | **Pergunta (não-bloqueante):** limiar de similaridade MEDICO | Proposta: começar 0.60 e calibrar com W-M0/enroll real. Decisão final do líder com o número na mão (AskUserQuestion na W-M3). |

**TODO.md:** a thread principal registra as ondas via `/tab_pendencias` (W-M0…W-M5 como IDs novos,
sucessores do ID-401/spike; W-M5 = ID-400 já existente). Commits citam o ID (hook `todo_sync.py`).

---

## 5. DETALHE bite-sized — W-M2 (integração C++) — redigido por Caetano/CTO 2026-07-17, âncoras verificadas pela thread

**Divergências código × plano §1 (o código é a verdade, confirmadas):**
1. Fixture em `sidecar/tests/fixtures/sidecar_saida_exemplo.json` (não `tests/fixtures/`); testes C++ referenciam via `-DFIXTURE_SIDECAR_DIR=` (não copiar — anti-DRY).
2. `salvarAudio` já é `[[deprecated]]` (ID-149); o WAV temp nasce função NOVA (não reusa a API depreciada).
3. `MotorWhisper::descarregarModelo()` JÁ EXISTE (`motor_whisper.hpp:150`) → promover à porta como virtual não-puro default no-op (precedente `IMotorTranscricao.hpp:47` `definirPreferenciaDispositivo`).
4. `IRepositorioSegmentos` tem 3 métodos (`:54/:73/:99`) → +1 (`substituirSegmentosSessao`) = 4, ISP OK, mas método PURO novo quebra TODOS os fakes.

**Nota da thread (verificação):** além dos fakes que Caetano listou (`test_foundation.cpp:31`, `:1360`, `:2183`), existe **`FakeVazio : public IRepositorioSegmentos` em `test_foundation.cpp:168`** — o implementer da Lane D DEVE atualizar esse também. Varrer `tests/test_acceptance.cpp` e `tests/test_engine_registry.cpp` no diff.

**Execução — 3 blocos, 3 builds pesados (thread principal cerca `-j4`; implementers devolvem diff, NÃO commitam, NÃO buildam, NÃO tocam `CMakeLists.txt`/`tests/CMakeLists.txt` — devolvem as linhas de CMake pra thread aplicar):**
```
BLOCO 1 (Lane A ∥ B ∥ D, arquivos-fonte disjuntos) → BUILD 1
BLOCO 2 (Lane C: T7-T8 ∥ T9)                        → BUILD 2
BLOCO 3 (foundation.cpp sequencial: T10→T13; T14 ∥) → BUILD 3 + ctest completo
```

**Lane A — tipos + parser (arquivos NOVOS):**
- T1 `include/foundation/erros_sidecar.hpp` (enum ADR-0003 por domínio: 4 casos de PROCESSO + os do JSON) + `resultado_analise.hpp` (structs valor `PalavraFinal/SegmentoFinal/TurnoOverlap/InfoFalante/ResultadoSidecar` + `Q_DECLARE_METATYPE`; campos SÓ no fim dos agregados).
- T2 parser puro `std::expected<ResultadoSidecar,ErroSidecar> parsearSaidaSidecar(QByteArray)` via QJsonDocument; TDD com a fixture real + casos de erro (ok:false→erro tipado, versao≠1, lixo, campo ausente, tempos fora de faixa). Sem log de PII (erro cita CAMPO, nunca VALOR). CMake: +`parser_saida_sidecar.cpp` na SOURCES; +suíte `tests_parser_sidecar` com `-DFIXTURE_SIDECAR_DIR`.

**Lane B — WAV util (edita `leitor_escritor_arquivos.cpp`):**
- T3 extrair `struct WavHeader` (`:17-27`, ordem de campos INTACTA — comentário-sentinela) p/ `include/backend/wav_writer.hpp` + `escreverWavInt16`; `salvarAudio` delega (segue `[[deprecated]]`). BLAST: `fuzz_leitor.cpp`, `tdd_carregarAudioWAVSintetico`.
- T4 `escreverWavTemporario(SecureVec<float>) -> expected<QString,ErroSidecar>` em `$XDG_RUNTIME_DIR/transcritor/` (0700 dir, 0600 arquivo ANTES do payload, nome QUuid) + `apagarWavComZeroing` (idempotente). `src/backend/wav_writer.cpp` novo → SOURCES.

**Lane D — persistência (edita `gerenciador_banco.cpp` + data model + fakes):**
- T5 campo `bool overlap=false` POR ÚLTIMO em `segmento_transcricao.hpp` + migração additive `ALTER TABLE segmentos ADD COLUMN overlap ... DEFAULT 0` (espelhar migração ID-373); `salvarSegmento(..., bool overlap=false)` param no fim. BLAST ⚠️: param default em método virtual → atualizar assinatura em TODOS os fakes (`:31/:168/:1360/:2183` + acceptance/engine_registry) senão viram abstratos.
- T6 `substituirSegmentosSessao(sessaoId, finais)` transacional (`db.transaction()`→DELETE→INSERT loop cifrado→commit; falha→rollback), 4º método puro → mesmos fakes quebram de novo (T5+T6 = mesmo implementer, 1 diff).

**Lane C (BLOCO 2) — porta + adapter:**
- T7 `IAnalisadorPosSessao.hpp` (QObject abstrato só-sinais, padrão EXATO `IDownloadModelos`; struct `ParamsAnalise`; métodos `analisar`/`disponivel`; sinais `analiseConcluida(ResultadoSidecar)`/`analiseFalhou(ErroSidecar)`/`progressoAnalise`). ⚠️ dtor out-of-line + `src/foundation/IAnalisadorPosSessao.cpp` âncora na SOURCES (senão undefined vtable — ID-155/157). `qRegisterMetaType<ResultadoSidecar>()` em T10.
- T8 adapter `AnalisadorSidecar` (QProcess assíncrono; comando via env `TRANSCRITOR_SIDECAR_CMD`>QSettings; params JSON por STDIN; QTimer guarda `max(120s, durAudio×3)` injetável; stderr `PROGRESSO`→sinal, resto DESCARTADO (PII); 1 análise por vez). TDD com scripts fake em `tests/fixtures/sidecar_fakes/` (`ok/erro_tipado/lixo/trava/crash/le_stdin`, +x via `git update-index --chmod=+x`).
- T9 (∥) promover `descarregarModelo()` à porta (`IMotorTranscricao.hpp` non-pure default) + `override` em `motor_whisper.hpp:150` (MESMO diff — padrão override×default que já quebrou build 2×) + sinal `analisePosSessaoFalhou(QString motivoCurto)` em `IFoundation.hpp`.

**Bloco 3 — Foundation (sequencial, 1 implementer):**
- T10 composição (`ownedAnalisador_`/setter, padrão `:149-153/:397-401/:1569-1576`); ParamsAnalise (`maxFalantes` de `SK::kDiarizacaoNFalantes`, embedding vazio até W-M3).
- T11 STOP path (`:1406-1428` vira branch): se adapter disponível → busy + `QtConcurrent` escreve WAV → Queued → `descarregarModelo()` → `analisar()`; senão fallback `diarizarLote` intacto. `atribuirFalantesPorSobreposicao`/`diarizarLote` só COMENTÁRIO W-M5 (NÃO `[[deprecated]]` — ainda chamados pelo fallback + testes, -Werror).
- T12 handlers Queued: `analiseConcluida`→ts_ms=inicio_ms+inicioSessaoMs (`:1294-1299`)→`substituirSegmentosSessao`→reload aliases→`sessaoCarregada`; `analiseFalhou`→sinal não-PII + segmentos ao vivo INTACTOS. Ambos: `apagarWavComZeroing` + busy(false) em single-path (padrão `FimGuard :844-851`). Reload lazy do modelo no próximo `iniciarSessao`.
- T13 testes integração (`FakeAnalisadorPosSessao`): sucesso/falha/indisponível-cai-no-fallback/WAV-apagado/descarregarModelo-chamado. ⚠️ `foundation.hpp` muda → recompila o mundo (1 build ao fim). NÃO mexer no drain `:1339-1371` (bug "última frase some").
- T14 (∥ após T9) `janela_principal.cpp`: toast não-bloqueante "Análise final indisponível — mantida a transcrição ao vivo" (ID-375: ausente ≠ errado).

**FYI (não bloqueia, registrar no commit/TODO):** (1) reload lazy → próximo "Iniciar" pós-análise ~segundos a mais (consequência §4 do design); (2) comando do sidecar por env/QSettings é INTERINO até o empacotamento (R1 deferido). **Fora de escopo (anti-creep):** MEDICO/mapa_falantes (W-M3), UX min/max painel (W-M4), `[falando_juntos]` visual rico (W-M4), remoção do legado (W-M5/G3).

---

## 6. DETALHE bite-sized — W-M3 (âncora do médico via sidecar) — Caetano/CTO 2026-07-17, âncoras verificadas

**Achados da leitura (código pós-W-M2):** (1) a persistência canônica `salvarEmbeddingMedico` (`gerenciador_embeddings.cpp`) está ÓRFÃ (sem call site) — hoje a calibração só vai pra memória do motor; W-M3 CRIA a primeira persistência real. (2) formato legado sem header (192 e 256 indistinguíveis) → artefato novo com header versionado. (3) ⚠️ **NUNCA hardcodar 256** — a dim vem do contrato (`montar_saida_enroll`); C++ guarda o que o sidecar declarar. (4) modo enroll do sidecar JÁ está completo; `pipe._embedding` é API privada do pyannote → teste pesado E2E (P2) obrigatório. (5) perfil usa a chave-mestra do processo (`ChaveMestra::doProcesso`), NUNCA a cripto de sessão (neutralizada no STOP). (6) hook `foundation.cpp:1642-1649` (ParamsAnalise) pronto. (7) DoctorLock ctor tem defaults → `IAnalisadorPosSessao*=nullptr` no fim, blast mínimo.

### ⚠️ 2 DECISÕES DE ARQUITETURA → LÍDER (AskUserQuestion; tasks assumem as recomendadas)
- **Q-A — transporte do enroll:** A1 (RECOMENDA) estender `IAnalisadorPosSessao` com `extrairPerfilVoz(ParamsEnroll)`+sinais (reusa runner QProcess; ISP 2→3, ≤5 ok) · A2 porta separada `IEnroladorVoz` (Qt proíbe 2 QObject → duplica runner ou extrai `SidecarRunner`) · A3 rejeitada (fura DIP).
- **Q-B — persistência do perfil novo:** B1 (RECOMENDA) `RepositorioPerfilVoz` novo, arquivo `perfil_voz_medico.enc` com header versionado {magic,versao,dim,modelo} cifrado (formatos nunca se misturam; LGPD sobrevive à morte do GerenciadorEmbeddings) · B2 reusar `salvarEmbeddingMedico` (estende classe que morre no W-M5; 192/256 indistinguíveis = corrupção silenciosa) · B3 rejeitada (QSettings blob, perde retenção/revogação/0600).

### Execução — 2 builds
```
BLOCO 0: Q-A/Q-B ao líder (bloqueia T2/T3; P1/P2/T1 seguem já)
BLOCO 1 (∥): P1 (python fixture) ∥ P2 (CI container) ∥ T1 (parser) ∥ [T2+T3 pós-decisão] → BUILD 1
BLOCO 2 (∥): T4 (DoctorLock) ∥ T5 (Foundation) ∥ T6 (painel)                             → BUILD 2 + ctest
```

- **P1** (python, sem build): fixture `sidecar_saida_enroll_exemplo.json` gerada DO contrato (`montar_saida_enroll`, dim pequena=8 pra denunciar hardcode 256) + teste que regenera/compara.
- **P2** (container CI): teste pesado enroll E2E sobre WAV sintético → dim>0 constante, determinismo, `modelo_embedding` não-vazio; registra a DIM REAL medida (valida o `pipe._embedding` privado). Gate de recurso do líder.
- **T1** (parser, buildável): `struct PerfilVoz` (`include/foundation/perfil_voz.hpp` + Q_DECLARE_METATYPE) + `parsearSaidaEnroll(QByteArray)->expected<PerfilVoz,ErroSidecar>` em `parser_saida_sidecar.*` (sem CMake novo). Casos: len≠dim/ok:false/vazio/modo errado → SaidaInvalida.
- **T2** [pós Q-A=A1]: `ParamsEnroll` + `extrairPerfilVoz` na porta + sinais; atualizar `FakeAnalisadorPosSessao` (test_foundation.cpp:2425, único fake) no mesmo diff; fakes shell `ok_enroll.sh`/`le_stdin_enroll.sh`; refactor `dispararProcesso(params,modo)` comum; **cleanse do QByteArray de params após write** (agora carrega biométrico). BLAST: método puro → concreto+fake quebram.
- **T3** [pós Q-B=B1]: `RepositorioPerfilVoz` (`backend`, header versionado `TPV1`+versao+dim+modelo+floats via QDataStream Qt_6_0, cifra bloco inteiro, zeroing, 0600, `AppConfigLocation/perfil_voz_medico.enc`) + chave `SK::kPerfilVozDataCriacao` (não colidir com a do legado) + suíte nova. BLAST: legado órfão (achado 1); CMake (SOURCES+suíte).
- **T4** DoctorLock assíncrono: ctor `IAnalisadorPosSessao*=nullptr` no fim; `finalizar()` (`doctor_lock.cpp:153-214`) bifurca — com analisador → WAV temp + `extrairPerfilVoz` → `perfilVozExtraido` persiste via RepositorioPerfilVoz (chave do processo) + sinal novo `perfilVozCalibrado`; sem analisador → CAM++ legado byte-idêntico; `bufferAudio_` ganha zeroing (LGPD de carona); reentrância guardada. ⚠️ BLAST: enroll SÍNCRONO→ASSÍNCRONO; o embedding WeSpeaker-256 **NUNCA** entra em `registrarMedico` (motor legado compara em CAM++-192 = lixo, lição ID-288); connect `:766-769` fica só pro fallback.
- **T5** Foundation injeta perfil no STOP: `foundation.cpp:1642-1649` decifra perfil (chave do processo, achado 5, NUNCA `pimpl_->cripto`) → preenche `embeddingMedico/Dim` se salvo+não-expirado, senão vazio; `analiseConcluida` com `mapaFalantes[X].rotulo_sugerido=="MEDICO"` → alias default de `pessoa_X` = nome do médico, **só se o usuário não definiu alias** (nunca sobrescreve; `falante_id` não muda — sugestão é ALIAS, não identidade).
- **T6** revogação DUPLA: `painel_configuracoes.cpp:348` revoga os 2 artefatos (legado + novo), agrega erros.

**Gates/não-decisões do líder:** Q-A/Q-B (acima); limiar 0.60 (constante no sidecar, calibra com W-M0/DER + enroll real — NÃO ajustar sem medição); qualidade real do enroll (só P2 no container + gravação real); FYI: o caminho novo NÃO alimenta mais `registrarMedico` — a âncora do fallback ao vivo segue no mundo CAM++ até W-M5.
