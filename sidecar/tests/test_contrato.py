"""Testes do contrato v1 (params + saida). Stdlib only, roda no laptop."""

import importlib.util
import json
from pathlib import Path

import pytest

from transcritor_sidecar import contrato
from transcritor_sidecar.contrato import ErroContrato, Params, validar

_RAIZ_SIDECAR = Path(__file__).resolve().parent.parent
_FIXTURE_ENROLL = _RAIZ_SIDECAR / "tests" / "fixtures" / "sidecar_saida_enroll_exemplo.json"
_SCRIPT_GERADOR_ENROLL = _RAIZ_SIDECAR / "scripts" / "gerar_fixture_enroll.py"


def _carregar_gerador_fixture_enroll():
    # Carrega scripts/gerar_fixture_enroll.py por caminho (nao e um pacote
    # instalavel) para reusar EMBEDDING/MODELO_EMBEDDING -- a mesma fonte que
    # escreveu a fixture no disco, nunca digitados de novo aqui.
    spec = importlib.util.spec_from_file_location(
        "gerar_fixture_enroll", _SCRIPT_GERADOR_ENROLL
    )
    modulo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(modulo)
    return modulo


def _params_diarize_minimos(**overrides):
    base = {
        "versao_contrato": 1,
        "modo": "diarize",
        "wav": "/tmp/sess.wav",
        "device": "auto",
        "modelos": {
            "whisper_dir": "/modelos/faster-whisper-large-v3",
            "align_dir": "/modelos/wav2vec2-xlsr-53-portuguese",
            "pyannote_dir": "/modelos/pyannote-community-1",
        },
    }
    base.update(overrides)
    return base


def test_params_diarize_validos_aplica_defaults():
    p = validar(_params_diarize_minimos())
    assert isinstance(p, Params)
    assert p.modo == "diarize"
    assert p.device == "auto"
    assert p.batch_size == 8
    assert p.idioma == "pt"
    assert p.min_speakers is None
    assert p.max_speakers is None
    assert p.embedding_medico is None
    assert p.modelos.whisper_dir == "/modelos/faster-whisper-large-v3"


def test_params_enroll_so_exige_subset():
    params = {
        "versao_contrato": 1,
        "modo": "enroll",
        "wav": "/tmp/calib.wav",
        "device": "cpu",
        "modelos": {"pyannote_dir": "/modelos/pyannote-community-1"},
    }
    p = validar(params)
    assert p.modo == "enroll"
    assert p.modelos.pyannote_dir == "/modelos/pyannote-community-1"


def test_versao_contrato_incompativel():
    with pytest.raises(ErroContrato) as exc:
        validar(_params_diarize_minimos(versao_contrato=2))
    assert exc.value.codigo == "VERSAO_CONTRATO"


def test_versao_contrato_ausente():
    p = _params_diarize_minimos()
    del p["versao_contrato"]
    with pytest.raises(ErroContrato) as exc:
        validar(p)
    assert exc.value.codigo == "VERSAO_CONTRATO"


def test_modo_desconhecido():
    with pytest.raises(ErroContrato) as exc:
        validar(_params_diarize_minimos(modo="transcrever"))
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "modo" in exc.value.mensagem


def test_campo_obrigatorio_ausente_wav():
    p = _params_diarize_minimos()
    del p["wav"]
    with pytest.raises(ErroContrato) as exc:
        validar(p)
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "wav" in exc.value.mensagem


def test_campo_obrigatorio_ausente_modelos_diarize():
    p = _params_diarize_minimos()
    del p["modelos"]["align_dir"]
    with pytest.raises(ErroContrato) as exc:
        validar(p)
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "align_dir" in exc.value.mensagem


def test_min_speakers_maior_que_max_speakers():
    with pytest.raises(ErroContrato) as exc:
        validar(_params_diarize_minimos(min_speakers=4, max_speakers=2))
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "min_speakers" in exc.value.mensagem and "max_speakers" in exc.value.mensagem


def test_embedding_medico_dim_inconsistente():
    with pytest.raises(ErroContrato) as exc:
        validar(
            _params_diarize_minimos(
                embedding_medico=[0.1, 0.2, 0.3],
                embedding_medico_dim=256,
            )
        )
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "embedding_medico" in exc.value.mensagem


def test_embedding_medico_dim_consistente_ok():
    p = validar(
        _params_diarize_minimos(
            embedding_medico=[0.1, 0.2, 0.3],
            embedding_medico_dim=3,
        )
    )
    assert p.embedding_medico == [0.1, 0.2, 0.3]
    assert p.embedding_medico_dim == 3


def test_device_invalido():
    with pytest.raises(ErroContrato) as exc:
        validar(_params_diarize_minimos(device="tpu"))
    assert exc.value.codigo == "PARAMS_INVALIDOS"
    assert "device" in exc.value.mensagem


def test_fixture_enroll_bate_com_o_contrato():
    # Regenera a saida de enroll com a MESMA fonte (scripts/gerar_fixture_enroll.py)
    # que escreveu a fixture -- garante que o JSON em disco nunca desvia do
    # contrato enquanto contrato.py evolui (mesmo espirito de
    # test_fixture_exemplo.py::test_fixture_bate_com_o_contrato_diarize).
    gerador = _carregar_gerador_fixture_enroll()
    saida_regenerada = contrato.montar_saida_enroll(
        embedding=gerador.EMBEDDING,
        dim=len(gerador.EMBEDDING),
        modelo_embedding=gerador.MODELO_EMBEDDING,
    )

    assert _FIXTURE_ENROLL.is_file()
    fixture_em_disco = json.loads(_FIXTURE_ENROLL.read_text(encoding="utf-8"))
    assert saida_regenerada == fixture_em_disco

    # Dimensao proposital pequena (8) -- diferente das reais de producao
    # (192/256) -- pra denunciar hardcode de dimensao no parser C++.
    assert fixture_em_disco["dim"] == 8
    assert len(fixture_em_disco["embedding"]) == 8
    assert fixture_em_disco["ok"] is True
    assert fixture_em_disco["modo"] == "enroll"
