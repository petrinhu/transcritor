"""Teste E2E do sidecar completo (whisperX + pyannote) sobre o golden do
lider. So roda no container do spike (comando exato em sidecar/README.md),
NUNCA no dev-loop do laptop -- os testes marcados ``pesado`` importam
torch/whisperx/pyannote e exigem GPU/modelos locais reais.

O WAV do golden e biometrico e NUNCA e copiado para o repo (repo =
cloud-sync IDrive); e montado read-only no container. ``--network=none`` na
invocacao do podman e o artefato de conformidade de egress-zero (parecer
legal, condicao 3): se o pipeline tentasse baixar algo do HuggingFace em
runtime, a chamada falharia com a rede desligada e este teste falharia
junto -- offline-forcado precisa ser um FATO observavel, nao so codigo lido.
"""

import json
import os
import subprocess
import sys

import pytest

GOLDEN_WAV = os.environ.get(
    "TRANSCRITOR_GOLDEN_WAV", "/golden/voz_conversa_2falantes_2026-07-16.wav"
)
DEVICE = os.environ.get("TRANSCRITOR_DEVICE", "auto")
WHISPER_DIR = os.environ.get("TRANSCRITOR_MODELO_WHISPER_DIR", "/modelos/faster-whisper-large-v3")
ALIGN_DIR = os.environ.get(
    "TRANSCRITOR_MODELO_ALIGN_DIR", "/modelos/wav2vec2-xlsr-53-portuguese"
)
PYANNOTE_DIR = os.environ.get("TRANSCRITOR_MODELO_PYANNOTE_DIR", "/modelos/pyannote-community-1")

_PARAMS_DISPONIVEIS = (
    os.path.isfile(GOLDEN_WAV)
    and os.path.isdir(WHISPER_DIR)
    and os.path.isdir(ALIGN_DIR)
    and os.path.isdir(PYANNOTE_DIR)
)
_pula_se_ausente = pytest.mark.skipif(
    not _PARAMS_DISPONIVEIS,
    reason=(
        "golden e/ou modelos ausentes -- so roda no container do spike com "
        "tudo montado (ver sidecar/README.md secao 'Teste pesado')"
    ),
)


def _rodar_sidecar(params: dict, timeout_s: int) -> dict:
    resultado = subprocess.run(
        [sys.executable, "-m", "transcritor_sidecar"],
        input=json.dumps(params),
        capture_output=True,
        text=True,
        timeout=timeout_s,
    )
    assert resultado.returncode == 0, (
        f"exit={resultado.returncode}\nstdout={resultado.stdout}\nstderr={resultado.stderr}"
    )
    return json.loads(resultado.stdout)


def test_offline_forcado_antes_de_qualquer_import():
    # NAO marcado 'pesado' -- so importa __main__.py (leve). Roda no laptop
    # tambem, como prova adicional (em runtime real, nao so leitura de
    # codigo) de que HF_HUB_OFFLINE/TRANSFORMERS_OFFLINE sao setados antes
    # de qualquer coisa. Importar o modulo (sem executar main()) ja basta:
    # __name__ != "__main__", entao so o efeito colateral top-level roda.
    resultado = subprocess.run(
        [
            sys.executable,
            "-c",
            "import transcritor_sidecar.__main__; import os; "
            "print(os.environ.get('HF_HUB_OFFLINE'), os.environ.get('TRANSFORMERS_OFFLINE'))",
        ],
        capture_output=True,
        text=True,
        timeout=5,
    )
    assert resultado.stdout.strip() == "1 1", resultado.stderr


@pytest.mark.pesado
@_pula_se_ausente
def test_diarize_e2e_sobre_golden_do_lider():
    params = {
        "versao_contrato": 1,
        "modo": "diarize",
        "wav": GOLDEN_WAV,
        "idioma": "pt",
        "device": DEVICE,
        "modelos": {
            "whisper_dir": WHISPER_DIR,
            "align_dir": ALIGN_DIR,
            "pyannote_dir": PYANNOTE_DIR,
        },
        "min_speakers": 2,
        "max_speakers": 4,
        # Reflete o que o C++ (DetectorGPU) mandaria num alvo 4GB (RTX 3050):
        # int8 + batch_size=1. float16 large-v3 estouraria os 4GB. Se este
        # E2E passa com int8/1, e a prova de que o pipeline cabe no hardware
        # de referencia, nao so numa GPU generosa.
        "compute_type": "int8",
        "batch_size": 1,
    }
    saida = _rodar_sidecar(params, timeout_s=900)

    assert saida["ok"] is True
    assert saida["versao_contrato"] == 1
    assert saida["modo"] == "diarize"

    duracao = saida["duracao_audio_ms"]
    assert duracao > 0

    # gabarito do golden: 2-3 falantes reais; min/max=2/4 e a faixa que a UI
    # (min_speakers/max_speakers) permitiria numa consulta com acompanhante.
    assert 2 <= saida["metricas"]["num_falantes_detectados"] <= 4

    # a gravacao do golden TEM sobreposicao documentada (groundtruth.md)
    assert len(saida["turnos_overlap"]) > 0

    # tempos monotonicos e dentro de [0, duracao_audio_ms]
    for item in saida["palavras"] + saida["segmentos"]:
        assert 0 <= item["inicio_ms"] <= item["fim_ms"] <= duracao

    for turno in saida["turnos_overlap"]:
        assert 0 <= turno["inicio_ms"] < turno["fim_ms"] <= duracao

    # rotulos pessoa_N contiguos desde 0 -- nunca um SPEAKER_XX cru vazando,
    # nunca um buraco na numeracao (pessoa_1 sem pessoa_0).
    pessoas = sorted({p["falante"] for p in saida["palavras"]})
    assert pessoas == [f"pessoa_{i}" for i in range(len(pessoas))]
    for pessoa in pessoas:
        assert pessoa in saida["mapa_falantes"]


@pytest.mark.pesado
@_pula_se_ausente
def test_enroll_e2e_dim_consistente():
    # A qualidade do embedding nao e o que este teste mede (isso e trabalho
    # do harness W-M0/calibracao do limiar) -- so a FORMA da saida: dim
    # bate com len(embedding), pipeline nao quebra sobre um WAV real.
    params = {
        "versao_contrato": 1,
        "modo": "enroll",
        "wav": GOLDEN_WAV,
        "device": DEVICE,
        "modelos": {"pyannote_dir": PYANNOTE_DIR},
    }
    saida = _rodar_sidecar(params, timeout_s=300)

    assert saida["ok"] is True
    assert saida["modo"] == "enroll"
    assert saida["dim"] > 0
    assert len(saida["embedding"]) == saida["dim"]
