"""Testes de medir_der (tools/eval/der.py) via pyannote.metrics.

RTTM sintetico construido em memoria (sem depender de arquivo em disco) para
manter os casos deterministicos e legiveis.
"""

import pytest

from der import medir_der


def _rttm(*turnos, uri="sessao_teste"):
    """Monta um RTTM a partir de tuplas (inicio, duracao, falante)."""
    linhas = [
        f"SPEAKER {uri} 1 {inicio:.3f} {duracao:.3f} <NA> <NA> {falante} <NA> <NA>"
        for inicio, duracao, falante in turnos
    ]
    return "\n".join(linhas) + "\n"


def test_ref_igual_hyp_der_zero():
    rttm = _rttm((0.0, 10.0, "medico"))

    resultado = medir_der(rttm, rttm)

    assert resultado["der"] == 0.0
    assert resultado["confusion"] == 0.0
    assert resultado["missed_detection"] == 0.0
    assert resultado["false_alarm"] == 0.0


def test_metade_do_tempo_com_falante_trocado_der_aproximadamente_meio():
    ref = _rttm((0.0, 5.0, "medico"), (5.0, 5.0, "paciente"))
    # segunda metade: hyp diz "medico" onde a referencia diz "paciente".
    hyp = _rttm((0.0, 5.0, "medico"), (5.0, 5.0, "medico"))

    resultado = medir_der(ref, hyp)

    assert resultado["der"] == pytest.approx(0.5, abs=1e-6)


def test_resultado_inclui_variante_com_collar():
    rttm = _rttm((0.0, 10.0, "medico"))

    resultado = medir_der(rttm, rttm)

    assert "der_collar_0_25" in resultado
    assert resultado["der_collar_0_25"] == 0.0
