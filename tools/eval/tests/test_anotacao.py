"""Testes do parser de anotacao simples -> RTTM (tools/eval/anotacao.py).

Formato de entrada: uma linha por turno, "inicio_s fim_s falante" (segundos,
float aceito), linhas vazias e comentarios '#' ignorados. Overlap entre turnos
e permitido (fala simultanea e um caso legitimo, nao um erro de anotacao).
"""

import pytest

from anotacao import parse_anotacao, para_rttm


def test_parse_anotacao_duas_linhas_devolve_turnos_ordenados():
    texto = "0.0 4.2 medico\n4.0 9.1 paciente"

    turnos = parse_anotacao(texto)

    assert turnos == [
        (0.0, 4.2, "medico"),
        (4.0, 9.1, "paciente"),
    ]


def test_parse_anotacao_ignora_linha_vazia_e_comentario():
    texto = "\n# comentario explicando a anotacao\n0.0 1.0 medico\n\n# outro\n1.0 2.0 paciente\n"

    turnos = parse_anotacao(texto)

    assert turnos == [
        (0.0, 1.0, "medico"),
        (1.0, 2.0, "paciente"),
    ]


def test_parse_anotacao_permite_overlap_entre_turnos():
    # paciente comeca a falar antes do medico terminar - overlap legitimo.
    texto = "0.0 5.0 medico\n4.5 8.0 paciente"

    turnos = parse_anotacao(texto)

    assert turnos == [
        (0.0, 5.0, "medico"),
        (4.5, 8.0, "paciente"),
    ]


def test_parse_anotacao_fim_menor_que_inicio_leva_a_value_error():
    texto = "5.0 2.0 medico"

    with pytest.raises(ValueError):
        parse_anotacao(texto)


def test_para_rttm_serializa_linha_valida_por_turno():
    turnos = [(0.0, 4.2, "medico"), (4.0, 9.1, "paciente")]

    rttm = para_rttm(turnos, uri="sessao_teste")

    linhas = rttm.strip("\n").split("\n")
    assert linhas == [
        "SPEAKER sessao_teste 1 0.000 4.200 <NA> <NA> medico <NA> <NA>",
        "SPEAKER sessao_teste 1 4.000 5.100 <NA> <NA> paciente <NA> <NA>",
    ]


def test_para_rttm_lista_vazia_devolve_string_vazia():
    assert para_rttm([], uri="sessao_teste") == ""
