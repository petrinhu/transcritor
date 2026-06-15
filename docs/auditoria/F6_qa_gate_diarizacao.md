# F6 — QA Gate do Ciclo de Diarização Real (F3–F5)

**Data:** 2026-06-15
**Autor:** qa-engineer / Caetano (CTO)
**Onda / ID:** W10 · ID-294
**Modo:** Leitura de código + build/execução de testes + criação deste documento. Nenhum código-fonte modificado.
**Escopo:** sign-off formal do ciclo de **diarização real** — fases **F3** (featurizer fbank Kaldi por gabarito), **F4** (bancada de EER / escolha de modelo) e **F5** (wiring do motor `pyannote` + CAM++ advanced como default). NÃO inclui ID-293 (gestão nominal clínica / overflow de falantes), que segue pendente por decisão do líder.
**Referências canônicas:** [[AUDITORIAS]], [[CONTRACT]], [[TESTES]], `docs/adr/0005-arquitetura-diarizacao.md`, `TODO.md` (fonte única).

> **Regra de ouro do ciclo (registrada no F3):** *"EER ruim OU featurizer sem paridade = NÃO-PRONTO, mesmo com a suíte verde."* Este gate aplica essa regra: a suíte verde é necessária mas não suficiente; a paridade numérica e o EER ratificado são critérios independentes.

---

## 0. Sumário executivo

| Eixo | Resultado |
|---|---|
| Critério 1 — Paridade featurizer fbank (`cos_sim > 0.9999`) | **PASS** |
| Critério 2 — EER ratificado (CAM++ advanced @ 0,50%) | **PASS** |
| Critério 3 — Suíte completa verde | **PASS — 40/40 (0 falhas, 0 skips, 0 blacklisted)** |
| Critério 4 — Evidência de licença (AGPL-3.0 + modelos) | **PASS** |
| **VEREDITO DO GATE** | **GO** |

**Veredicto de honestidade:** os 4 critérios passam com evidência executável/textual direta, sem stub mascarando resultado. O único ponto de atenção é uma **discrepância documental** sobre a dimensão do embedding do CAM++ advanced (ADR diz `512`, relatório F4/memória diz `192`); não é bloqueante para o gate (não afeta paridade, EER nem suíte) mas deve ser reconciliada — registrado em §6.

---

## 1. Ambiente de verificação

- **Host:** Fedora 44 (kernel 7.0.11), KDE Plasma 6 / Wayland.
- **Toolchain:** CMake 4.3.0, Ninja, build `Debug`, 16 cores.
- **Build:** `cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug` + `cmake --build build -j16` → configurado e linkado sem erro (40 alvos de teste registrados no CTest).
- **Modelos ONNX:** não presentes na máquina. **Isso NÃO compromete o gate**: o critério de paridade (C1) é um *gate de CI offline* que exercita o featurizer puro, independente do `.onnx` (ver C1). O EER (C2) foi ratificado em fase anterior (F4) e é verificado aqui por **evidência documental**, não por re-execução da bancada (que exige os modelos + VoxCeleb).

---

## 2. Critério 1 — Paridade do featurizer fbank

**PASS.**

- **Suíte:** `tests/test_embeddings_fbank.cpp` → alvo CTest `tests_embeddings_fbank` (Test #40).
- **O que prova:** o featurizer fbank Kaldi de `GerenciadorEmbeddings::computarFbankParaTeste` é comparado, via similaridade cosseno do flatten time-major, contra o gabarito `tests/fixtures/fbank_golden.f32` gerado pela lib canônica `kaldi-native-fbank 1.22.3` (script `tests/fixtures/gen_fbank_golden.py`). O assert travado é `sim > 0.9999` (linha 133–134).
- **Execução:**
  ```
  PASS   : TestEmbeddingsFbank::initTestCase()
  QINFO  : tdd_fbankParidadeComGabaritoKaldi() fbank cos_sim(C++, golden) = 1
  PASS   : TestEmbeddingsFbank::tdd_fbankParidadeComGabaritoKaldi()
  PASS   : TestEmbeddingsFbank::tdd_fbankPcmVazioRetornaVazio()
  Totals: 4 passed, 0 failed, 0 skipped, 0 blacklisted, 23ms
  ```
- **Sobre o "= 1":** o `qInfo()` imprime com a precisão default do `QDebug` (~6 dígitos significativos), que arredonda o valor real para `1`. O valor preciso medido na fase F3 é **0.99999999998** (1−cos ≈ 2,2e-11), registrado no `CLAUDE.md` (seção F3) e no ADR-0005 (§"paridade ~1e-11"). O critério do gate é o **assert `> 0.9999`, que passou** — e passa com folga de ~7 ordens de grandeza.
- **Anti-stub confirmado:** as fixtures `fbank_golden.f32` (48 008 B) e `fbank_input_pcm.f32` (96 004 B) existem; o teste lê o golden e valida `T` e tamanho antes de comparar (`QCOMPARE(tCpp, tGolden)` passou). O teste roda em "modo stub sem ONNX" porque **o featurizer é independente do modelo** (comentário de linha 121); logo a paridade é genuinamente verificável neste ambiente. Não há `QSKIP`.

---

## 3. Critério 2 — EER ratificado

**PASS.**

- **Modelo de produção:** **CAM++ advanced** (`3dspeaker_speech_campplus_sv_zh_en_16k-common_advanced.onnx`, Apache-2.0, sha256 `aa3cfc16…f00ceba2`, release `k2-fsa/sherpa-onnx`).
- **Evidência documental — `docs/adr/0005-arquitetura-diarizacao.md`:**
  - linha **71:** *"…com **EER = 0,50% ratificado** na bancada de avaliação F4."*
  - linha **152:** *"EER **0,50%** ratificado em bancada (F4) dá base quantitativa para a escolha do modelo."*
  - linha **119:** alternativa escolhida — *"Apache/MIT, C++ puro, EER 0,50%. Adequado ao caso clínico 2–3 falantes."*
- **Procedência:** a bancada F4 (`tools/f4_eval_embeddings.cpp` + `tools/f4_score_eer.py` + `tools/f4_run_eval.sh`) computou o EER em VoxCeleb1 (28 680 trials) **pelo caminho real de produção** (featurizer F3 + ONNX), conforme registrado na memória do projeto. CAM++ advanced e WeSpeaker ECAPA empataram em 0,50%; o líder ratificou CAM++ advanced (Apache) por desempate jurídico (2026-06-06). **Decisão do líder: EER 0,50% RATIFICADO = PASSA no gate.**
- **Ressalva de honestidade (não-bloqueante):** o número 0,50% **não foi re-medido neste gate** — exigiria os modelos `.onnx` + o dataset VoxCeleb, ausentes nesta máquina. A verificação aqui é de **rastreabilidade documental** da ratificação, não de reprodução numérica. O EER é proxy de timbre em inglês; a **calibração PT-BR** dos thresholds (0.85/0.70) permanece como ID futuro (não escopo do gate F3–F5).

---

## 4. Critério 3 — Suíte completa verde

**PASS — 40/40.**

- **Comando:** `ctest --test-dir build --output-on-failure -j8`.
- **Resultado real (não assumido):**
  ```
  100% tests passed, 0 tests failed out of 40
  Total Test time (real) = 7.90 sec
  ```
- **Detalhe:** 40 alvos registrados, 40 passaram, **0 falhas, 0 skips, 0 blacklisted**. Inclui os alvos diretamente ligados ao ciclo de diarização: `tests_embeddings_fbank` (#40), `tests_segmentador_pyannote` (#39), `tests_motor_diarizacao`, `tests_lista_falantes`. Mais lentos: `tests_banco` (7,90 s), `tests_frontend` (6,56 s), `tests_whisper` (5,62 s) — dentro do esperado para suítes de integração.
- A tabela do projeto citava "40/40" como referência; **o número real atual confirma 40/40**.

---

## 5. Critério 4 — Evidência de licença

**PASS.**

- **Presença:** `NOTICE` (16 308 B) e `THIRD_PARTY_LICENSES.md` (19 976 B) presentes na raiz; ambos atualizados pós-migração (ID-297).
- **AGPL-3.0 refletida:** `NOTICE` linhas 8–16 declaram o produto sob **AGPL-3.0-or-later** (copyleft forte + cláusula de rede §13); `THIRD_PARTY_LICENSES.md` linhas 4–5 idem.
- **Modelos de diarização atribuídos** (`THIRD_PARTY_LICENSES.md` §tabela de modelos, linhas 171–173):
  - **CAM++ advanced** — Apache-2.0, NOTICE 3D-Speaker, arquivo + sha256 citados (linha 171).
  - **pyannote/segmentation-3.0** — MIT, citação acadêmica + nota de gate HF (linha 172).
  - **Silero VAD** — MIT (linha 173).
  - **whisper.cpp (+ggml)** — MIT (linha 148); **OpenSSL** — Apache-2.0 (linha 150).
- **Coerência básica:** o bloco de compliance reconcilia a migração AGPL-3.0 com as cadeias copyleft GPL históricas (FFTW removida via pocketfft BSD / A1; FFmpeg LGPL mitigado / F1) e registra que AGPL-3.0 é GPL-compatível pela FSF.
- **Escopo desta verificação:** presença e coerência básica, conforme instrução. **Não** constitui parecer jurídico — a auditoria legal definitiva é responsabilidade do CLO (ver pendência da memória `project_licenca_gpl_blocker`: revisão de NOTICE/ADR-0006 pós-AGPL).

---

## 6. Pendências e atenção (não-bloqueantes para o gate F3–F5)

1. **Discrepância documental da dimensão do embedding CAM++ advanced.** O ADR-0005 (linha 71) afirma `embeddingDim = 512`; o relatório F4 / memória do projeto (`project_diarizacao_real`) e a tabela do THIRD_PARTY citam `dim 192` para o CAM++ advanced. Não afeta paridade, EER nem suíte (a dimensão é autodetectada do ONNX em runtime), mas **uma das fontes está errada** e deve ser reconciliada. Recomendação: abrir item no `TODO.md` para o `software-architect`/`ml-engineer` confirmar a dimensão real do `.onnx` de produção e corrigir o ADR. **Severidade: baixa (documental).**
2. **EER não re-medido neste ambiente.** A ratificação 0,50% é herdada da F4 por rastreabilidade documental; sem os modelos `.onnx` + VoxCeleb não há reprodução numérica aqui. Aceitável por decisão do líder, mas convém preservar os artefatos de eval (dumps de embeddings + scores) para auditabilidade futura.
3. **Calibração PT-BR pendente (fora de escopo F3–F5).** Thresholds 0.85/0.70 são herdados do ECAPA legado; a calibração para CAM++ advanced em português é ID futuro.
4. **Revisão jurídica final do CLO pendente** (NOTICE/ADR-0006 pós-AGPL) — registrada na memória do projeto; não é responsabilidade do QA gate.
5. **ID-293 (gestão nominal clínica / nunca "Desconhecido" / overflow de falantes)** segue pendente por decisão do líder — não pertence a este gate.

---

## 7. Veredito

# GO

O ciclo de diarização real (F3–F5) está **fechado** sob os 4 critérios deste gate: paridade numérica do featurizer comprovada por gabarito (`cos_sim` passa `> 0.9999` com folga de ~7 ordens), EER 0,50% ratificado e rastreável, suíte completa verde (40/40, zero skip) e evidência de licença AGPL-3.0 presente e coerente com os modelos CAM++/pyannote/whisper.

As pendências de §6 são **não-bloqueantes** para o sign-off de F3–F5: são dívida documental (dimensão do embedding), trabalho futuro de produto (calibração PT-BR, ID-293) e governança jurídica (revisão CLO) — nenhuma invalida a prontidão técnica do ciclo de diarização.

---

*Relatório gerado no QA gate F6 (ID-294). Build e testes executados pelo qa-engineer; integração e commit a cargo da thread orquestradora principal.*
