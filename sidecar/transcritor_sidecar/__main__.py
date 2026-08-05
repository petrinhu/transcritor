"""Entry point do sidecar: stdin (JSON) -> dispatch -> stdout (JSON).

IMPORTANTE (parecer legal, condicao vinculante 3): o offline forcado
(HF_HUB_OFFLINE / TRANSFORMERS_OFFLINE) precisa ser a PRIMEIRA linha
executavel deste modulo, ANTES de qualquer import de ML. Por isso as
duas linhas abaixo vem antes de qualquer outro import do projeto.
"""

import os

os.environ["HF_HUB_OFFLINE"] = "1"
os.environ["TRANSFORMERS_OFFLINE"] = "1"

import contextlib
import json
import sys
from pathlib import Path
from typing import Any

from .contrato import MODELOS_OBRIGATORIOS_POR_MODO, ErroContrato, montar_erro, validar

# Mapa fechado codigo->exit code. O CONTRATO (secao 0.1) diz que o JSON de
# erro no stdout tem precedencia sobre o exit code quando ambos presentes --
# o exit code aqui e um sinal SECUNDARIO (util pra script fake de teste e
# pra log), nao a fonte de verdade do C++.
CODIGO_PARA_EXIT = {
    "PARAMS_INVALIDOS": 2,
    "WAV_AUSENTE": 3,
    "WAV_INVALIDO": 4,
    "MODELO_AUSENTE": 5,
    "SEM_GPU": 6,
    "FALHA_INFERENCIA": 7,
    "VERSAO_CONTRATO": 8,
}


def _emitir_erro(codigo: str, mensagem: str, fase: str, modo: str | None = None) -> int:
    print(json.dumps(montar_erro(codigo, mensagem, fase, modo), ensure_ascii=False))
    return CODIGO_PARA_EXIT[codigo]


def main() -> int:
    bruto_texto = sys.stdin.read()
    if not bruto_texto.strip():
        return _emitir_erro("PARAMS_INVALIDOS", "params ausentes (stdin vazio)", "parsing")

    try:
        bruto: Any = json.loads(bruto_texto)
    except json.JSONDecodeError as exc:
        return _emitir_erro("PARAMS_INVALIDOS", f"stdin nao e JSON valido: {exc}", "parsing")

    try:
        params = validar(bruto)
    except ErroContrato as exc:
        modo_bruto = bruto.get("modo") if isinstance(bruto, dict) else None
        return _emitir_erro(exc.codigo, exc.mensagem, exc.fase, modo_bruto)

    # (3) checagens baratas -- NENHUMA delas importa ML. So depois de todas
    # passarem e que o import pesado (pipeline.py) acontece, la embaixo.
    if not Path(params.wav).is_file():
        return _emitir_erro(
            "WAV_AUSENTE", f"wav nao encontrado: {params.wav}", "checagem", params.modo
        )

    modelos_dict = {
        "whisper_dir": params.modelos.whisper_dir,
        "align_dir": params.modelos.align_dir,
        "pyannote_dir": params.modelos.pyannote_dir,
    }
    for campo in MODELOS_OBRIGATORIOS_POR_MODO[params.modo]:
        caminho = modelos_dict[campo]
        if not Path(caminho).exists():
            return _emitir_erro(
                "MODELO_AUSENTE",
                f"modelos.{campo} nao existe: {caminho}",
                "checagem",
                params.modo,
            )

    # SEM_GPU (device="cuda" pedido explicitamente e indisponivel) so pode
    # ser decidido depois de importar torch -- fica dentro de pipeline.py
    # (import pesado), nao aqui.

    # (4) so agora, lazy: o import pesado + a execucao. whisperx/pyannote/
    # pytorch-lightning imprimem banners e progresso DIRETO no stdout (ex.:
    # "Performing voice activity detection using Pyannote..."). Como o stdout
    # do sidecar carrega SO o JSON do contrato (o C++ faz json.loads dele),
    # todo esse ruido e desviado pro stderr via redirect_stdout. Os prints de
    # progresso proprios (_progresso) ja vao explicitamente pro stderr; os
    # logs via logging sao roteados em pipeline._rotear_logs_para_stderr.
    # O import fica DENTRO do redirect tambem: alguns imports de lib imprimem
    # avisos no stdout ja no carregamento.
    try:
        with contextlib.redirect_stdout(sys.stderr):
            from .pipeline import executar

            saida = executar(params)
    except ErroContrato as exc:  # pragma: no cover - caminho pesado, sem teste rapido
        # pipeline.py levanta ErroContrato tipado (ex.: SEM_GPU, MODELO_AUSENTE)
        # quando a causa da falha ja e conhecida -- preserva o codigo exato
        # em vez de achatar tudo em FALHA_INFERENCIA.
        return _emitir_erro(exc.codigo, exc.mensagem, exc.fase, params.modo)
    except Exception as exc:  # pragma: no cover - caminho pesado, sem teste rapido
        return _emitir_erro("FALHA_INFERENCIA", str(exc), "inferencia", params.modo)

    # Fora do redirect: sys.stdout ja foi restaurado -> o JSON vai pro stdout
    # REAL, a unica coisa que o parser C++ deve encontrar la.
    print(json.dumps(saida, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    sys.exit(main())
