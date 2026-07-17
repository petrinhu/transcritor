"""Entry point do sidecar: stdin (JSON) -> dispatch -> stdout (JSON).

IMPORTANTE (parecer legal, condicao vinculante 3): o offline forcado
(HF_HUB_OFFLINE / TRANSFORMERS_OFFLINE) precisa ser a PRIMEIRA linha
executavel deste modulo, ANTES de qualquer import de ML. Por isso as
duas linhas abaixo vem antes de qualquer outro import do projeto.
"""

import os

os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"

import json
import sys


def main() -> int:
    bruto = sys.stdin.read()
    if not bruto.strip():
        print(
            json.dumps(
                {
                    "versao_contrato": 1,
                    "ok": False,
                    "modo": None,
                    "erro": {
                        "codigo": "PARAMS_INVALIDOS",
                        "mensagem": "params ausentes (stdin vazio)",
                        "fase": "parsing",
                    },
                },
                ensure_ascii=False,
            )
        )
        return 2
    # TODO (passo 7): dispatch completo via contrato.validar + pipeline.executar.
    return 0


if __name__ == "__main__":
    sys.exit(main())
