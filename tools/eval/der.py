"""Medicao de DER (Diarization Error Rate) via pyannote.metrics.

Le RTTM (referencia e hipotese) de strings ja carregadas, monta as
pyannote.core.Annotation em memoria e calcula o DER (com e sem collar de
tolerancia, padrao 0.25s da area).
"""

from __future__ import annotations

from pyannote.core import Annotation, Segment
from pyannote.metrics.diarization import DiarizationErrorRate

COLLAR_PADRAO_S = 0.25


def _rttm_para_annotation(rttm: str) -> Annotation:
    """Converte texto RTTM (uma linha SPEAKER por turno) em Annotation.

    Parsing manual (em vez do loader de arquivo do pyannote.database) para o
    harness aceitar RTTM em memoria/string sem tocar disco.
    """
    annotation = Annotation()
    for linha in rttm.splitlines():
        linha = linha.strip()
        if not linha:
            continue
        campos = linha.split()
        # SPEAKER <uri> <chan> <inicio> <duracao> <NA> <NA> <falante> <NA> <NA>
        inicio = float(campos[3])
        duracao = float(campos[4])
        falante = campos[7]
        annotation[Segment(inicio, inicio + duracao)] = falante
    return annotation


def medir_der(ref_rttm: str, hyp_rttm: str) -> dict:
    """Calcula o DER entre referencia e hipotese (ambas como texto RTTM).

    Devolve DER total + componentes (miss/false alarm/confusion) e a
    variante com collar=0.25s (tolerancia de fronteira padrao da area).
    """
    ref = _rttm_para_annotation(ref_rttm)
    hyp = _rttm_para_annotation(hyp_rttm)

    metrica = DiarizationErrorRate()
    detalhado = metrica(ref, hyp, detailed=True)

    metrica_collar = DiarizationErrorRate(collar=COLLAR_PADRAO_S)
    der_collar = metrica_collar(ref, hyp)

    return {
        "der": detalhado["diarization error rate"],
        "missed_detection": detalhado["missed detection"],
        "false_alarm": detalhado["false alarm"],
        "confusion": detalhado["confusion"],
        "total": detalhado["total"],
        "der_collar_0_25": der_collar,
    }
