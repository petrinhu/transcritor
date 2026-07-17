"""Funcoes puras de normalizacao: pessoa_N, sugestao de MEDICO, overlap.

Stdlib only. Estas funcoes sao a codificacao executavel da invariante
clinica do contrato (plano secao 0.3): o rotulo cru do pyannote
(``SPEAKER_XX``) NUNCA vaza para fora do sidecar, e o MEDICO so e sugerido
por similaridade de timbre -- nunca por ordem de fala.
"""

from __future__ import annotations

LIMIAR_MEDICO_PADRAO = 0.60


def normalizar_rotulos(turnos: list[tuple[float, float, str]]) -> dict[str, str]:
    """Mapeia rotulo cru -> ``pessoa_N`` por ordem de PRIMEIRA aparicao.

    ``turnos`` e uma lista de ``(inicio, fim, rotulo_cru)`` em qualquer
    ordem. A primeira aparicao de cada rotulo e o menor ``inicio`` entre
    todos os seus turnos (nao a ordem de insercao na lista). Empate no
    instante de inicio e desempatado pelo rotulo cru (ordem lexicografica),
    para o resultado ser deterministico entre rodadas.
    """
    primeira_aparicao: dict[str, float] = {}
    for inicio, _fim, rotulo in turnos:
        atual = primeira_aparicao.get(rotulo)
        if atual is None or inicio < atual:
            primeira_aparicao[rotulo] = inicio

    ordenados = sorted(primeira_aparicao.items(), key=lambda item: (item[1], item[0]))
    return {rotulo: f"pessoa_{indice}" for indice, (rotulo, _inicio) in enumerate(ordenados)}


def sugerir_medico(
    similaridades: dict[str, float] | None, limiar: float = LIMIAR_MEDICO_PADRAO
) -> dict[str, dict[str, object]]:
    """Sugere qual ``pessoa_N`` (ja normalizado) e o MEDICO, por timbre.

    ``similaridades`` mapeia ``pessoa_N -> similaridade coseno`` com o
    embedding do medico registrado (so existe quando o C++ mandou
    ``embedding_medico`` nos params). Regra (plano secao 0.3): SO o cluster
    de MAIOR similaridade pode virar MEDICO, e so se essa similaridade for
    ``>= limiar``; os demais recebem o proprio rotulo ``pessoa_N`` como
    ``rotulo_sugerido``. Sem similaridades (nenhum embedding foi enviado):
    dict vazio -- o chamador (pipeline.py) monta o ``mapa_falantes`` so com
    ``pessoa_N``, sem nunca inventar um MEDICO pela ordem de fala.
    """
    if not similaridades:
        return {}

    melhor_rotulo = max(similaridades, key=lambda rotulo: similaridades[rotulo])
    melhor_sim = similaridades[melhor_rotulo]

    mapa: dict[str, dict[str, object]] = {}
    for rotulo, sim in similaridades.items():
        if rotulo == melhor_rotulo and melhor_sim >= limiar:
            mapa[rotulo] = {"rotulo_sugerido": "MEDICO", "similaridade_medico": sim}
        else:
            mapa[rotulo] = {"rotulo_sugerido": rotulo, "similaridade_medico": sim}
    return mapa


def marcar_overlap(
    palavras: list[dict[str, object]], turnos_overlap: list[dict[str, object]]
) -> list[dict[str, object]]:
    """Devolve copia de ``palavras`` com o campo ``overlap`` preenchido.

    Uma palavra tem ``overlap: True`` quando seu intervalo ``[inicio_ms,
    fim_ms)`` tem INTERSECCAO REAL com algum turno de ``turnos_overlap`` --
    tocar a fronteira (``fim_ms == inicio_ms`` do turno) NAO conta.
    """
    saida: list[dict[str, object]] = []
    for palavra in palavras:
        copia = dict(palavra)
        copia["overlap"] = any(
            palavra["inicio_ms"] < turno["fim_ms"] and palavra["fim_ms"] > turno["inicio_ms"]
            for turno in turnos_overlap
        )
        saida.append(copia)
    return saida
