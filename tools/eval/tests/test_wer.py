"""Testes de WER/cpWER (tools/eval/wer.py) via jiwer.

A normalizacao (caixa baixa + remocao de pontuacao) e parte da metrica: sem
ela, numeros de rodadas diferentes nao sao comparaveis (mesma frase, cifra
diferente por causa de maiuscula/pontuacao). Por isso e testada em separado.
"""

import pytest

from wer import cpwer, normalizar, wer


def test_wer_dez_palavras_duas_substituicoes_da_0_2():
    ref = "o paciente relata dor no peito ha tres dias hoje"
    hyp = "o paciente relata dor no peito ha dois dias ontem"

    assert len(ref.split()) == 10
    assert wer(ref, hyp)["wer"] == pytest.approx(0.2, abs=1e-9)


def test_wer_ref_igual_hyp_e_zero():
    ref = "consulta de rotina sem queixas"

    assert wer(ref, ref)["wer"] == 0.0


def test_normalizar_minusculiza_e_remove_pontuacao():
    assert normalizar("O Paciente, relata: dor!") == "o paciente relata dor"


def test_normalizar_preserva_acentos():
    assert normalizar("Há três dias, sem melhora.") == "há três dias sem melhora"


def test_wer_usa_normalizacao_antes_de_comparar():
    # Sem normalizar, "Dor." != "dor" e "O" != "o" contam como erro; apos
    # normalizar, os textos sao identicos -> WER 0.
    ref = "O paciente relata dor."
    hyp = "o paciente relata dor"

    assert wer(ref, hyp)["wer"] == 0.0


def test_cpwer_encontra_pareamento_que_minimiza_o_erro():
    # rotulos de referencia e hipotese nao batem por nome (esperado: cpWER
    # busca a permutacao de pareamento falante_ref<->falante_hyp que
    # MINIMIZA o erro total, nao a correspondencia textual literal do nome).
    ref_por_falante = {
        "medico": "ola bom dia como vai",
        "paciente": "estou bem obrigado",
    }
    hyp_por_falante = {
        "pessoa_0": "estou bem obrigado",
        "pessoa_1": "ola bom dia como vou",
    }

    resultado = cpwer(ref_por_falante, hyp_por_falante)

    assert resultado["cpwer"] == pytest.approx(1 / 8, abs=1e-9)
    assert resultado["mapeamento"] == {"medico": "pessoa_1", "paciente": "pessoa_0"}


def test_cpwer_falantes_identicos_da_zero():
    ref_por_falante = {"medico": "bom dia", "paciente": "tudo bem"}
    hyp_por_falante = {"medico": "bom dia", "paciente": "tudo bem"}

    resultado = cpwer(ref_por_falante, hyp_por_falante)

    assert resultado["cpwer"] == 0.0
    assert resultado["mapeamento"] == {"medico": "medico", "paciente": "paciente"}


def test_cpwer_com_tres_falantes_busca_todas_as_permutacoes():
    ref_por_falante = {
        "medico": "primeira fala do medico",
        "paciente": "segunda fala do paciente",
        "acompanhante": "terceira fala do acompanhante",
    }
    hyp_por_falante = {
        "pessoa_0": "terceira fala do acompanhante",
        "pessoa_1": "primeira fala do medico",
        "pessoa_2": "segunda fala do paciente",
    }

    resultado = cpwer(ref_por_falante, hyp_por_falante)

    assert resultado["cpwer"] == 0.0
    assert resultado["mapeamento"] == {
        "medico": "pessoa_1",
        "paciente": "pessoa_2",
        "acompanhante": "pessoa_0",
    }
