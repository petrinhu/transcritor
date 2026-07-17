"""Medicao de WER e cpWER via jiwer.

A normalizacao (minusculas + remocao de pontuacao) e parte da metrica, nao um
detalhe de implementacao: sem ela, numeros de rodadas diferentes deixam de
ser comparaveis (a mesma frase falada gera cifras diferentes so por causa de
maiuscula/pontuacao do transcritor). Por isso fica fixada aqui, documentada e
testada, em vez de deixada implicita no jiwer.
"""

from __future__ import annotations

import itertools
import re

import jiwer

_PONTUACAO_RE = re.compile(r"[^\w\s]", re.UNICODE)
_ESPACOS_RE = re.compile(r"\s+")


def normalizar(texto: str) -> str:
    """Minusculiza, remove pontuacao e colapsa espacos (preserva acentos)."""
    sem_pontuacao = _PONTUACAO_RE.sub("", texto)
    return _ESPACOS_RE.sub(" ", sem_pontuacao).strip().lower()


def wer(referencia: str, hipotese: str) -> dict:
    """WER entre referencia e hipotese, apos normalizacao de ambas."""
    saida = jiwer.process_words(normalizar(referencia), normalizar(hipotese))
    return {
        "wer": saida.wer,
        "hits": saida.hits,
        "substitutions": saida.substitutions,
        "deletions": saida.deletions,
        "insertions": saida.insertions,
    }


def cpwer(ref_por_falante: dict[str, str], hyp_por_falante: dict[str, str]) -> dict:
    """cpWER: WER concatenado por falante, com o pareamento que MINIMIZA o erro.

    O rotulo do falante na hipotese (ex.: `pessoa_0`) nao tem por que bater
    com o nome do falante na referencia (ex.: `medico`) -- por isso testa
    todas as permutacoes de pareamento (forca bruta; 2-4 falantes e barato)
    e escolhe a que minimiza o total de erros de palavra sobre o total de
    palavras de referencia.
    """
    falantes_ref = list(ref_por_falante.keys())
    falantes_hyp = list(hyp_por_falante.keys())
    if len(falantes_ref) != len(falantes_hyp):
        raise ValueError(
            "cpwer exige o mesmo numero de falantes em referencia e hipotese "
            f"({len(falantes_ref)} != {len(falantes_hyp)})"
        )

    melhor_erros = None
    melhor_total = None
    melhor_mapeamento: dict[str, str] = {}

    for permutacao in itertools.permutations(falantes_hyp):
        mapeamento = dict(zip(falantes_ref, permutacao))
        erros = 0
        total = 0
        for falante_ref, falante_hyp in mapeamento.items():
            detalhe = wer(ref_por_falante[falante_ref], hyp_por_falante[falante_hyp])
            erros += detalhe["substitutions"] + detalhe["deletions"] + detalhe["insertions"]
            total += len(normalizar(ref_por_falante[falante_ref]).split())

        if melhor_erros is None or erros < melhor_erros:
            melhor_erros = erros
            melhor_total = total
            melhor_mapeamento = mapeamento

    cpwer_valor = melhor_erros / melhor_total if melhor_total else 0.0
    return {"cpwer": cpwer_valor, "mapeamento": melhor_mapeamento}
