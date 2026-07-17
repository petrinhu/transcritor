# transcritor-sidecar

Sidecar Python chamado pelo C++ (`QProcess`) no momento do STOP de uma sessao.
Roda whisperX (ASR + alinhamento word-level) + pyannote community-1
(diarizacao com overlap) e devolve o contrato JSON versionado descrito em
`docs/superpowers/plans/2026-07-16-migracao-hibrida.md` secao 0.

## Contrato (resumo)

- Entrada: JSON via **stdin** (nunca argv, pois `embedding_medico` e biometrico).
- Saida: JSON via **stdout** (unica coisa no stdout). Progresso/log em **stderr**
  (linhas `PROGRESSO <fase> <pct>`).
- `versao_contrato: 1`. Ver schema completo no plano, secao 0.2-0.5.
- Offline forcado no codigo (`HF_HUB_OFFLINE`/`TRANSFORMERS_OFFLINE`), antes de
  qualquer import de ML: condicao vinculante do parecer legal.

## Dev-loop (laptop, SEM stack ML)

```bash
python3 -m venv /var/tmp/transcritor-sidecar-venv
/var/tmp/transcritor-sidecar-venv/bin/pip install -e '.[dev]' --no-deps
/var/tmp/transcritor-sidecar-venv/bin/pip install pytest
cd sidecar && /var/tmp/transcritor-sidecar-venv/bin/pytest -m "not pesado"
```

Os testes rapidos (`test_contrato.py`, `test_normalizacao.py`, `test_main_erros.py`)
importam APENAS a stdlib, nunca instale whisperx/torch/pyannote no laptop de dev.
`pipeline.py` (import pesado, lazy) so e exercitado pelo teste `@pytest.mark.pesado`.

## Teste pesado (container/CI `claudio`, NUNCA no laptop)

Reusa o container do spike (`/var/tmp/transcritor-spike/`, Python 3.11, `--memory=8g`).
O WAV do golden (biometrico) e montado read-only, nunca copiado para o repo:

```bash
podman run --rm --network=none --memory=8g \
  -v ~/.local/share/transcritor-golden:/golden:ro \
  -v /caminho/para/os/modelos:/modelos:ro \
  -v "$(pwd)":/sidecar \
  -w /sidecar \
  -e TRANSCRITOR_GOLDEN_WAV=/golden/voz_conversa_2falantes_2026-07-16.wav \
  -e TRANSCRITOR_MODELO_WHISPER_DIR=/modelos/faster-whisper-large-v3 \
  -e TRANSCRITOR_MODELO_ALIGN_DIR=/modelos/wav2vec2-xlsr-53-portuguese \
  -e TRANSCRITOR_MODELO_PYANNOTE_DIR=/modelos/pyannote-community-1 \
  -e TRANSCRITOR_DEVICE=cuda \
  transcritor-spike:latest \
  /var/tmp/transcritor-spike-venv/bin/pytest -m pesado
```

As quatro variaveis `TRANSCRITOR_GOLDEN_WAV`/`TRANSCRITOR_MODELO_*_DIR` tem
defaults (`/golden/...`, `/modelos/...`) que casam com os mount points acima;
`test_pipeline_pesado.py` faz `skipif` automatico se algum caminho nao
existir, em vez de falhar com erro confuso. `TRANSCRITOR_DEVICE` default e
`auto` (cuda se disponivel).

`--network=none` e o artefato de conformidade de egress-zero (condicao 3 do
parecer legal, mesmo padrao do ID-299): se o teste pesado passa sem rede, o
pipeline nao tenta baixar nada do HuggingFace em runtime.

No CI `claudio`, o mesmo container roda como job dedicado; o teste pesado
NUNCA entra no dev-loop do laptop (memoria/tempo).
