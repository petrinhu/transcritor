"""Testes das funcoes puras de normalizacao (pessoa_N, MEDICO, overlap).

Estes testes SAO a codificacao executavel da invariante clinica: o medico
nunca e inferido pela ordem de fala, so por timbre registrado (similaridade
de embedding). Stdlib only.
"""

from transcritor_sidecar.normalizacao import (
    LIMIAR_MEDICO_PADRAO,
    marcar_overlap,
    normalizar_rotulos,
    sugerir_medico,
)


def test_normalizar_rotulos_por_primeira_aparicao_nao_por_indice():
    # SPEAKER_03 fala primeiro (0.0s), SPEAKER_01 fala depois (5.0s) -- o
    # rotulo cru numerado NAO pode vazar como pessoa_1 antes de pessoa_0.
    turnos = [
        (5.0, 8.0, "SPEAKER_01"),
        (0.0, 4.0, "SPEAKER_03"),
        (9.0, 12.0, "SPEAKER_01"),
    ]
    mapa = normalizar_rotulos(turnos)
    assert mapa["SPEAKER_03"] == "pessoa_0"
    assert mapa["SPEAKER_01"] == "pessoa_1"


def test_normalizar_rotulos_determinismo_em_empate():
    # Dois falantes comecam exatamente no mesmo instante -- desempate por
    # rotulo cru (ordem lexicografica), sempre o mesmo resultado.
    turnos = [
        (0.0, 3.0, "SPEAKER_09"),
        (0.0, 3.0, "SPEAKER_02"),
    ]
    mapa = normalizar_rotulos(turnos)
    assert mapa["SPEAKER_02"] == "pessoa_0"
    assert mapa["SPEAKER_09"] == "pessoa_1"


def test_normalizar_rotulos_usa_a_menor_ocorrencia_do_rotulo():
    # SPEAKER_01 tem dois turnos; a primeira aparicao (a mais cedo) e o
    # que conta, nao a ordem de insercao na lista.
    turnos = [
        (10.0, 12.0, "SPEAKER_01"),
        (0.0, 2.0, "SPEAKER_00"),
        (1.0, 3.0, "SPEAKER_01"),
    ]
    mapa = normalizar_rotulos(turnos)
    assert mapa["SPEAKER_00"] == "pessoa_0"
    assert mapa["SPEAKER_01"] == "pessoa_1"


def test_sugerir_medico_acima_do_limiar_marca_so_o_melhor_cluster():
    similaridades = {"pessoa_0": 0.91, "pessoa_1": 0.34}
    mapa = sugerir_medico(similaridades, LIMIAR_MEDICO_PADRAO)
    assert mapa["pessoa_0"]["rotulo_sugerido"] == "MEDICO"
    assert mapa["pessoa_0"]["similaridade_medico"] == 0.91
    assert mapa["pessoa_1"]["rotulo_sugerido"] == "pessoa_1"
    assert mapa["pessoa_1"]["similaridade_medico"] == 0.34


def test_sugerir_medico_abaixo_do_limiar_ninguem_e_medico():
    similaridades = {"pessoa_0": 0.55, "pessoa_1": 0.40}
    mapa = sugerir_medico(similaridades, LIMIAR_MEDICO_PADRAO)
    assert mapa["pessoa_0"]["rotulo_sugerido"] == "pessoa_0"
    assert mapa["pessoa_1"]["rotulo_sugerido"] == "pessoa_1"
    assert "MEDICO" not in {v["rotulo_sugerido"] for v in mapa.values()}


def test_sugerir_medico_sem_embedding_mapa_vazio():
    # Sem embedding_medico nos params, o pipeline nunca chama sugerir_medico
    # com similaridades reais -- mas a funcao precisa degradar com seguranca
    # (dict vazio) em vez de quebrar.
    assert sugerir_medico({}, LIMIAR_MEDICO_PADRAO) == {}
    assert sugerir_medico(None, LIMIAR_MEDICO_PADRAO) == {}


def test_sugerir_medico_nunca_infere_pela_ordem_de_fala():
    # pessoa_0 fala primeiro (e o rotulo "menor"), mas quem tem a maior
    # similaridade com o embedding do medico e pessoa_1 -- MEDICO tem que
    # seguir o timbre, nao a ordem.
    similaridades = {"pessoa_0": 0.62, "pessoa_1": 0.95}
    mapa = sugerir_medico(similaridades, LIMIAR_MEDICO_PADRAO)
    assert mapa["pessoa_1"]["rotulo_sugerido"] == "MEDICO"
    assert mapa["pessoa_0"]["rotulo_sugerido"] == "pessoa_0"


def test_marcar_overlap_interseccao_real():
    palavras = [{"inicio_ms": 61500, "fim_ms": 61800, "texto": "sim", "falante": "pessoa_0"}]
    turnos_overlap = [{"inicio_ms": 61000, "fim_ms": 63500, "falantes": ["pessoa_0", "pessoa_1"]}]
    saida = marcar_overlap(palavras, turnos_overlap)
    assert saida[0]["overlap"] is True


def test_marcar_overlap_fronteira_exata_nao_conta():
    # fim da palavra == inicio do turno de overlap: toque, nao interseccao.
    palavras = [{"inicio_ms": 100, "fim_ms": 61000, "texto": "entao", "falante": "pessoa_0"}]
    turnos_overlap = [{"inicio_ms": 61000, "fim_ms": 63500, "falantes": ["pessoa_0", "pessoa_1"]}]
    saida = marcar_overlap(palavras, turnos_overlap)
    assert saida[0]["overlap"] is False


def test_marcar_overlap_sem_turnos_tudo_false():
    palavras = [{"inicio_ms": 0, "fim_ms": 500, "texto": "oi", "falante": "pessoa_0"}]
    saida = marcar_overlap(palavras, [])
    assert saida[0]["overlap"] is False


def test_marcar_overlap_preserva_campos_originais():
    palavras = [
        {"inicio_ms": 0, "fim_ms": 500, "texto": "oi", "falante": "pessoa_0", "score": 0.9}
    ]
    saida = marcar_overlap(palavras, [])
    assert saida[0]["texto"] == "oi"
    assert saida[0]["score"] == 0.9
