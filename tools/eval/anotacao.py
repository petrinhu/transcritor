"""Parser de anotacao simples (turno-a-turno) para RTTM.

Formato de entrada, uma linha por turno: ``inicio_s fim_s falante`` (segundos,
aceita float). Linhas vazias e comentarios iniciados com '#' sao ignorados.
Overlap entre turnos e permitido (fala simultanea e um dado legitimo da
anotacao, nao um erro de formatacao). Stdlib only.
"""

from __future__ import annotations

Turno = tuple[float, float, str]


def parse_anotacao(texto: str) -> list[Turno]:
    """Converte o texto de anotacao em uma lista de turnos (inicio, fim, falante).

    Levanta ``ValueError`` se uma linha tiver ``fim < inicio``.
    """
    turnos: list[Turno] = []
    for linha in texto.splitlines():
        linha = linha.strip()
        if not linha or linha.startswith("#"):
            continue
        inicio_s, fim_s, falante = linha.split(maxsplit=2)
        inicio, fim = float(inicio_s), float(fim_s)
        if fim < inicio:
            raise ValueError(f"turno com fim < inicio: {linha!r}")
        turnos.append((inicio, fim, falante))
    return turnos


def para_rttm(turnos: list[Turno], uri: str) -> str:
    """Serializa turnos no formato RTTM (uma linha 'SPEAKER' por turno).

    Formato: ``SPEAKER <uri> 1 <inicio> <duracao> <NA> <NA> <falante> <NA> <NA>``.
    """
    linhas = []
    for inicio, fim, falante in turnos:
        duracao = fim - inicio
        linhas.append(
            f"SPEAKER {uri} 1 {inicio:.3f} {duracao:.3f} <NA> <NA> {falante} <NA> <NA>"
        )
    if not linhas:
        return ""
    return "\n".join(linhas) + "\n"
