"""Gerador ÚNICO da fixture-ponte tests/fixtures/sidecar_saida_exemplo.json.

Cenario SINTETICO (nao a voz do lider): ~10s, 2 falantes, roteiro de
consulta curto, com uma janela de overlap. Reusa contrato.py/normalizacao.py
(as MESMAS funcoes que pipeline.py usaria em producao) para garantir que a
fixture bate exatamente com o schema do contrato -- nao e JSON digitado a
mao.
"""

import json
import sys
from pathlib import Path

RAIZ_SIDECAR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(RAIZ_SIDECAR))

from transcritor_sidecar import contrato, normalizacao  # noqa: E402

DURACAO_MS = 10_000

# Roteiro sintetico (rotulos JA normalizados -- o roteiro representa o que
# sai DEPOIS de normalizar_rotulos, que e testado isoladamente em
# test_normalizacao.py).
SEGMENTOS_BASE = [
    (0, 2500, "pessoa_0", "bom dia, pode sentar"),
    (2600, 5200, "pessoa_1", "bom dia doutor, obrigada"),
    (5200, 8000, "pessoa_0", "como voce esta se sentindo hoje"),
    (8000, 10000, "pessoa_1", "estou com uma dor no peito"),
]

TURNOS_OVERLAP = [
    {"inicio_ms": 4900, "fim_ms": 5200, "falantes": ["pessoa_0", "pessoa_1"]},
]

PALAVRAS_BASE = [
    # (inicio_ms, fim_ms, texto, falante, score)
    (0, 300, "bom", "pessoa_0", 0.95),
    (300, 700, "dia,", "pessoa_0", 0.92),
    (700, 1200, "pode", "pessoa_0", 0.9),
    (1200, 2500, "sentar", "pessoa_0", 0.93),
    (2600, 2950, "bom", "pessoa_1", 0.88),
    (2950, 3400, "dia", "pessoa_1", 0.87),
    (3400, 4200, "doutor,", "pessoa_1", 0.85),
    # janela de overlap real (4900-5200): a paciente ainda fala "obrigada"
    # enquanto o medico ja comeca a proxima frase.
    (4200, 5100, "obrigada", "pessoa_1", 0.8),
    (4950, 5200, "entao", "pessoa_0", 0.7),
    (5200, 5500, "como", "pessoa_0", 0.94),
    (5500, 5750, "voce", "pessoa_0", 0.93),
    (5750, 6100, "esta", "pessoa_0", 0.92),
    (6100, 6600, "se", "pessoa_0", 0.9),
    (6600, 8000, "sentindo hoje", "pessoa_0", 0.89),
    (8000, 8300, "estou", "pessoa_1", 0.86),
    (8300, 8600, "com", "pessoa_1", 0.9),
    (8600, 8900, "uma", "pessoa_1", 0.91),
    (8900, 9300, "dor", "pessoa_1", 0.93),
    (9300, 9600, "no", "pessoa_1", 0.92),
    (9600, 10000, "peito", "pessoa_1", 0.94),
]


def main() -> None:
    segmentos = [
        {"inicio_ms": ini, "fim_ms": fim, "texto": texto, "falante": falante, "overlap": False}
        for ini, fim, falante, texto in SEGMENTOS_BASE
    ]
    palavras = [
        {"inicio_ms": ini, "fim_ms": fim, "texto": texto, "falante": falante, "score": score, "overlap": False}
        for ini, fim, texto, falante, score in PALAVRAS_BASE
    ]

    # overlap derivado pela MESMA funcao pura que pipeline.py usa -- nao e
    # setado a mao por segmento/palavra.
    segmentos = normalizacao.marcar_overlap(segmentos, TURNOS_OVERLAP)
    palavras = normalizacao.marcar_overlap(palavras, TURNOS_OVERLAP)

    # sugestao de MEDICO -- pessoa_0 tem timbre mais proximo do embedding
    # registrado (cenario: medico fez enroll antes da consulta).
    similaridades = {"pessoa_0": 0.88, "pessoa_1": 0.22}
    mapa_falantes = normalizacao.sugerir_medico(similaridades, normalizacao.LIMIAR_MEDICO_PADRAO)

    saida = contrato.montar_saida_diarize(
        duracao_audio_ms=DURACAO_MS,
        palavras=palavras,
        segmentos=segmentos,
        turnos_overlap=TURNOS_OVERLAP,
        mapa_falantes=mapa_falantes,
        metricas={
            "device": "cpu",
            "num_falantes_detectados": 2,
            "versoes": {"whisperx": "3.x-exemplo", "pyannote": "3.x-exemplo", "sidecar": "0.1.0"},
        },
    )

    caminho = RAIZ_SIDECAR / "tests" / "fixtures" / "sidecar_saida_exemplo.json"
    with caminho.open("w", encoding="utf-8") as f:
        json.dump(saida, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"escrito: {caminho}")


if __name__ == "__main__":
    main()
