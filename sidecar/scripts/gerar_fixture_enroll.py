"""Gerador ÚNICO da fixture-ponte tests/fixtures/sidecar_saida_enroll_exemplo.json.

Cenario SINTETICO: embedding de dim=8 (proposital -- as dimensoes reais de
producao sao 192/256; usar um valor pequeno e DIFERENTE de ambas faz este
teste denunciar qualquer hardcode de dimensao no lado C++, cf. licao
ID-10 sobre thresholds/dims assimetricos). Reusa contrato.montar_saida_enroll
(a MESMA funcao que pipeline.py usaria em producao) para garantir que a
fixture bate exatamente com o schema do contrato -- nao e JSON digitado a
mao.
"""

import json
import sys
from pathlib import Path

RAIZ_SIDECAR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(RAIZ_SIDECAR))

from transcritor_sidecar import contrato  # noqa: E402

# Embedding sintetico deterministico, dim=8 -- NAO e um embedding real de
# nenhum modelo (pyannote community-1 produz 192/256 dims), so precisa ser
# estavel entre regeneracoes e ter dimensao pequena e distinta da producao.
EMBEDDING = [0.12, -0.34, 0.56, -0.78, 0.91, -0.23, 0.45, -0.67]
MODELO_EMBEDDING = "pyannote-community-1-exemplo"


def main() -> None:
    saida = contrato.montar_saida_enroll(
        embedding=EMBEDDING,
        dim=len(EMBEDDING),
        modelo_embedding=MODELO_EMBEDDING,
    )

    caminho = RAIZ_SIDECAR / "tests" / "fixtures" / "sidecar_saida_enroll_exemplo.json"
    with caminho.open("w", encoding="utf-8") as f:
        json.dump(saida, f, ensure_ascii=False, indent=2)
        f.write("\n")
    print(f"escrito: {caminho}")


if __name__ == "__main__":
    main()
