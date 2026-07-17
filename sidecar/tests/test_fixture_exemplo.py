"""Valida a fixture-ponte usada pelos testes C++ de W-M2
(``tests/fixtures/sidecar_saida_exemplo.json``).

A fixture NAO e gerada por este teste -- foi montada uma vez com
``contrato.montar_saida_diarize``/``normalizacao.marcar_overlap`` sobre um
roteiro sintetico de 10s/2-falantes (nunca a voz do lider; repo =
cloud-sync). Este teste so garante que ela CONTINUA valida contra o
contrato v1 enquanto o codigo evolui -- se `contrato.py`/`normalizacao.py`
mudarem de um jeito que quebre a fixture, este teste pega antes do W-M2.
"""

import json
from pathlib import Path

FIXTURE = Path(__file__).parent / "fixtures" / "sidecar_saida_exemplo.json"


def _carregar() -> dict:
    return json.loads(FIXTURE.read_text(encoding="utf-8"))


def test_fixture_existe_e_e_json_valido():
    assert FIXTURE.is_file()
    _carregar()


def test_fixture_bate_com_o_contrato_diarize():
    saida = _carregar()

    assert saida["versao_contrato"] == 1
    assert saida["ok"] is True
    assert saida["modo"] == "diarize"

    duracao = saida["duracao_audio_ms"]
    assert duracao > 0

    for item in saida["palavras"] + saida["segmentos"]:
        assert 0 <= item["inicio_ms"] <= item["fim_ms"] <= duracao
        assert item["falante"].startswith("pessoa_")
        assert isinstance(item["overlap"], bool)

    # pessoa_N contiguos desde 0 -- mesma invariante do teste pesado E2E.
    pessoas = sorted({p["falante"] for p in saida["palavras"]})
    assert pessoas == [f"pessoa_{i}" for i in range(len(pessoas))]

    # a fixture existe pra exercitar overlap+MEDICO no parser C++ -- os
    # dois precisam estar presentes, senao W-M2 nao testa esses campos.
    assert len(saida["turnos_overlap"]) > 0
    for turno in saida["turnos_overlap"]:
        assert 0 <= turno["inicio_ms"] < turno["fim_ms"] <= duracao
        assert len(turno["falantes"]) >= 2

    for pessoa in pessoas:
        assert pessoa in saida["mapa_falantes"]
    assert any(
        v["rotulo_sugerido"] == "MEDICO" for v in saida["mapa_falantes"].values()
    ), "fixture precisa exercitar o caso MEDICO sugerido (nao so pessoa_N)"
