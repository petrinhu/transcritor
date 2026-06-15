# ADR-0005: Arquitetura de diarização real (segmentação pyannote + embedding CAM++ + classificação greedy com âncora)

- **Status:** Aceito
- **Data:** 2026-06-06
- **Decisores:** Petrus (líder supremo) + Caetano (CTO) — projeto "diarização real"
  (ID-288 expandido, fases F0–F6), 5 decisões do líder em 2026-06-05.
- **Contexto técnico:** ID-10, ID-138, ID-139, ID-140 (descartado), ID-141, ID-142,
  ID-251, ID-288, ID-292, ID-293. Precedentes: ADR-0004 (`IAudioFrame`),
  ADR-0006 (cadeias copyleft / licenças dos modelos).

## Contexto

A diarização responde "quem falou quando" durante a consulta — pré-requisito para
rotular cada `SegmentoTranscricao` com `falante_id` (MÉDICO vs PACIENTE_N) antes de
persistir. O caso de uso é **clínico**: consultório com **2–3 falantes** (médico +
paciente, às vezes acompanhante), 100% offline, zero-Cloud, zero-Python no runtime.

O estado inicial era inconsistente:

1. **O modelo de embedding nunca existiu como artefato.** O `MotorDiarizacao` legado
   (ID-10) integrava ECAPA-TDNN via ONNX, mas a URL de download apontava para
   `speechbrain/spkrec-ecapa-voxceleb/.../embedding_model.onnx`, que **não existe** — o
   repositório só distribui o checkpoint `.ckpt` PyTorch, não um `.onnx`. Resultado: 10
   retries → 404, o modelo de voz **nunca baixou na história do projeto**, e a
   diarização provavelmente nunca foi exercida end-to-end com modelo real (causa-raiz do
   ID-288).
2. **Faltava segmentação de turnos.** ID-10 fazia identificação de falante por
   embedding, mas não havia detecção de fronteiras de turno nem tratamento de overlap.
3. **A featurização de áudio estava espalhada e não validada** contra nenhuma
   referência — risco de "compila e roda, mas alimenta lixo" silencioso ao ONNX.
4. **Controles de UI eram teatro:** o "máximo de falantes" não persistia e os motores
   tinham `LIMITE_FALANTES=9` hardcoded, ignorando a preferência (ID-292).

Era preciso decidir, de uma vez, a arquitetura de diarização **de produção** —
segmentação, embedding, featurizer, classificação de identidade, seleção de motor e os
mandatos não-funcionais (zero-Python, licenças permissivas) — fechando o ID-288.

## Decisão

### 1. Segmentação de turnos: `SegmentadorPyannote` (port C++ de `pyannote/segmentation-3.0`)

`SegmentadorPyannote` é o backend de **segmentação/turnos padrão**: port C++ puro de
`pyannote/segmentation-3.0` exportado para ONNX. Sliding window de 5 s, rede LSTM via
ONNX Runtime, **Powerset decoder** em C++ combinando as 7 classes em decisão de turno +
tratamento de overlap (ID-138/139/141). Sem Python; fallback gracioso quando o modelo
não está presente (testes rodam sem o `.onnx`).

### 2. Featurizer fbank Kaldi único em `GerenciadorEmbeddings`, validado por paridade

O front-end acústico do embedding é um **único** featurizer fbank Kaldi em
`GerenciadorEmbeddings`, com ~6 operações em ordem sensível:

> `remove_dc` → `preemphasis` → janela **Povey** → `power` → mel **HTK** → `log` →
> **CMN global mean-only**

Saída em layout **time-major `[1, T, 80]`** (o que os modelos de speaker modernos —
CAM++/WeSpeaker/pyannote-onnx — esperam; mel-major `[1, 80, T]` alimentaria lixo
silencioso). A corretude é garantida por **paridade contra gabarito** gerado com a lib
real `kaldi-native-fbank`: exige-se `cos_sim > 0.9999`; obtido **0.99999999998**
(1−cos ≈ 2.2e-11). O gabarito (PCM de entrada + features de referência) vive em
`tests/fixtures/`, regenerável por `tests/fixtures/gen_fbank_golden.py`.

A pipeline mel do `GerenciadorEmbeddings` **diverge intencionalmente** da pipeline mel
do `SegmentadorPyannote`: são modelos e specs distintos. Registra-se que os dois
caminhos **não compartilham mais** a pipeline — não devem ser "reunificados" achando que
é duplicação.

### 3. Modelo de embedding de produção: CAM++ advanced

O modelo de embedding de speaker de produção é o **CAM++ advanced** (Apache-2.0,
distribuído via sherpa-onnx), `embeddingDim = 192`, com **EER = 0,50% ratificado** na
bancada de avaliação F4. Substitui o ECAPA-TDNN/speechbrain cuja URL ONNX nunca existiu.
Download por URL pública HTTPS com **SHA-256 pinado**.

A dimensão do embedding é **autodetectada em runtime a partir da shape do output ONNX**
(CAM++ advanced = 192; `fallback` 192 quando a detecção não retorna). O valor **512**
persiste **apenas** no caminho stub-sem-modelo (contrato do teste ID-164) e **não é** a
dimensão de produção — não deve ser "corrigido" para 512 no catálogo.

### 4. Classificação de identidade: greedy com âncora DoctorLock

A identidade do falante é resolvida por **classificação greedy ancorada** (não
clustering): para cada turno, compara-se o embedding contra a âncora do médico
(DoctorLock) e contra os falantes já registrados na sessão, por similaridade de cosseno
com thresholds **assimétricos** — `cos > 0,85` → MÉDICO (alta precisão, evita
falso-positivo do médico), `cos > 0,70` → PACIENTE_N (maior recall), senão cria novo
falante, até o teto configurado. O `reset()` de sessão preserva a âncora do médico e
limpa só os pacientes.

### 5. `MotorDiarizacaoPyannoteCpp` orquestra; seleção de motor em runtime

`MotorDiarizacaoPyannoteCpp` (`IMotorDiarizacao`) encadeia segmentação (138) +
embedding/featurizer (139) + VAD neural (141) + classificação greedy ancorada (ID-142). A
seleção do motor é em **runtime** via `QSettings["diarizacao/motor"] = "ecapa" |
"pyannote"`, lido no momento da chamada (padrão ID-17), com `"pyannote"` como caminho de
produção.

### 6. `MotorDiarizacao` ECAPA legado: `[[deprecated]]`, baseline histórico

O `MotorDiarizacao` ECAPA original (ID-10) é mantido como **baseline histórico**, marcado
`[[deprecated]]`, selecionável apenas via `QSettings["diarizacao/motor"] = "ecapa"`. Não é
iniciado em nenhum path de produção. A limpeza da referência speechbrain 404 no catálogo
de modelos é tratada à parte (ID-300).

### 7. Mandato zero-Python no runtime (verificado por teste)

Todo o pipeline (segmentação + embedding + featurizer + VAD) é **C++ puro + ONNX
Runtime**, sem Python no runtime (ID-142). O mandato é verificado por teste automatizado
(ID-251): `tdd_zeroPythonNoRuntime` roda `ldd` no binário final via `QProcess` e exige que
`ldd | grep -i python` retorne **vazio** (sem `libpython`/`torch` transitivo via ONNX).

### 8. Máximo de falantes configurável em runtime

O teto de falantes é configurável **1..9, default 2** (decisão do líder, ID-292), lido em
runtime pelos dois motores via `QSettings["diarizacao/maxFalantes"]` (helper
`limiteFalantes()`, clamp 1..9), ajustável durante a gravação sem reiniciar o motor. O
`LIMITE_FALANTES=9` hardcoded foi eliminado — o controle deixou de ser teatro. O slider
controla o **teto**, não a lista nominal de presentes (gestão nominal é ID-293).

## Opções consideradas

1. **(Escolhida) Segmentação pyannote (ONNX/C++) + embedding CAM++ advanced + greedy
   ancorado.** Cobre segmentação, overlap e identidade com modelos permissivos
   (Apache/MIT), C++ puro, EER 0,50%. Adequado ao caso clínico 2–3 falantes.
2. **(Rejeitada) ECAPA-TDNN/speechbrain como modelo de produção.** Era o plano original
   (ID-10/ID-288), mas **não existe artefato ONNX oficial** — só checkpoint PyTorch.
   Exportar/manter um ONNX próprio adicionaria pipeline Python de build e risco de
   divergência. Rebaixado a baseline histórico `[[deprecated]]`.
3. **(Rejeitada — ID-140, descartado 2026-04-24) Clustering Agglomerative + PLDA.**
   **Overkill clínico** para 2–3 falantes: complexidade de scoring PLDA e ajuste de
   threshold de corte de dendrograma sem ganho prático no cenário médico. Substituído pela
   classificação greedy com âncora DoctorLock (reúsa a lógica de ID-10). Decisão: se
   surgir necessidade de clustering, **parar e perguntar ao líder**.
4. **(Rejeitada) Especificar a ordem das ops do fbank na mão.** Frágil — qualquer passo
   fora de ordem alimentaria lixo ao ONNX sem erro visível. Substituída por **paridade
   contra gabarito** da lib real (`cos_sim > 0.9999`): o oracle se auto-corrige e a ordem
   correta emerge do gabarito.
5. **(Rejeitada) Duas pipelines mel "gêmeas" (segmentador e embedding compartilhando
   featurizer).** Os modelos têm specs distintas; forçar uma pipeline única introduziria
   acoplamento errado. Mantidas **separadas por design**, com comentário-âncora contra
   reunificação acidental.
6. **(Rejeitada) `LIMITE_FALANTES` fixo.** O teto hardcoded ignorava a preferência do
   usuário (controle de UI sem efeito). Substituído por leitura em runtime de `QSettings`,
   1..9, default 2.

## Consequências

**Positivas:**

- Diarização real **end-to-end** pela primeira vez no projeto: segmentação de turnos +
  embedding de speaker com modelo que **de fato baixa** (URL HTTPS + SHA-256 pinado),
  fechando o ID-288.
- Modelos de produção **permissivos** (Apache-2.0 / MIT) — sem cadeia copyleft no
  pipeline de diarização (alinha com ADR-0006).
- Featurizer **provado por gabarito** (paridade ~1e-11) — elimina a classe de bugs
  "shape certa, pré-processamento errado" silencioso.
- EER **0,50%** ratificado em bancada (F4) dá base quantitativa para a escolha do modelo.
- Zero-Python no runtime **verificável mecanicamente** (teste `ldd`, ID-251), não por
  inspeção manual.
- Teto de falantes ajustável em runtime sem reiniciar o motor — UX clínica real.

**Negativas / trade-offs aceitos:**

- **Classificação greedy não corrige retroativamente.** Diferente de clustering em lote,
  a decisão de identidade por turno é incremental; um turno mal-rotulado no início não é
  re-clusterizado depois. Aceito ante a simplicidade e o cenário 2–3 falantes; mitigado
  pelos thresholds assimétricos e pela âncora DoctorLock.
- **Dois featurizers mel** (segmentador + embedding) a manter — divergência intencional,
  mas exige disciplina (comentário-âncora) para não "reunificar".
- **Dois motores coexistem** (`pyannote` produção + `ecapa` legado `[[deprecated]]`),
  mantendo o código do baseline vivo até sua remoção formal (ID-300).
- O gabarito do fbank depende de um script Python de **build/teste** (`gen_fbank_golden.py`)
  — Python fora do runtime, apenas para regenerar a fixture; o runtime permanece zero-Python.
- O **layout time-major** `[1,T,80]` casa o featurizer ao `CreateTensor` do ONNX — trocar
  um sem o outro é one-way door de regressão silenciosa (registrado nos insights do projeto).

## Reversibilidade

- A **escolha de modelo de embedding** (CAM++ advanced, `embeddingDim = 192`
  autodetectado da shape do ONNX) é **two-way**: é configuração de catálogo (URL +
  SHA-256); trocar por outro modelo ONNX compatível com `[1,T,80]` não toca o código do
  motor — a dimensão é re-detectada em runtime — mas exige revalidar EER na bancada F4 e
  reconfirmar layout/CMN/banda do novo modelo.
- A **arquitetura** (segmentação pyannote + greedy ancorado, descartando clustering) é
  efetivamente **one-way** no design: reintroduzir clustering PLDA exigiria reabrir ID-140
  e parar para decisão do líder.
- A **seleção de motor em runtime** (`QSettings["diarizacao/motor"]`) é two-way por
  natureza; o ECAPA legado fica disponível como fallback até remoção formal.

## Referências

- [ADR-0004](0004-iaudioframe.md) — `IAudioFrame` (PCM em `SecureVec<float>`) é o tipo de
  entrada de `IMotorDiarizacao::extrairEmbedding(const IAudioFrame&)`.
- [ADR-0006](0006-remediacao-cadeias-copyleft-gpl.md) — licenças das dependências; os
  modelos de diarização de produção (pyannote-onnx, CAM++ advanced) são permissivos,
  coerentes com a remediação copyleft.
- `TODO.md` — ID-138/139/141/142 (motor pyannote), ID-288 (causa-raiz 404 / resolução),
  ID-292 (máximo de falantes), ID-251 (teste zero-Python), ID-300 (limpeza ref legada),
  ID-293 (gestão nominal de falantes, futura).
- `CLAUDE.md` (raiz) — insights "F3 / ID-288 — Featurizer fbank Kaldi" e "ID-10 —
  MotorDiarizacao ECAPA-TDNN ONNX".
