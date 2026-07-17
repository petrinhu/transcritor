"""Teste de fumaca do CLI tools/eval/medir.py via subprocess.

Roda o script como processo real (nao importa como modulo) para provar que
o entrypoint funciona de ponta a ponta como sera invocado em CI: argv ->
stdout JSON.
"""

import json
import subprocess
import sys
from pathlib import Path

DIR_EVAL = Path(__file__).resolve().parent.parent
DIR_FIXTURES = Path(__file__).resolve().parent / "fixtures"


def _rodar(*args: str) -> dict:
    resultado = subprocess.run(
        [sys.executable, str(DIR_EVAL / "medir.py"), *args],
        capture_output=True,
        text=True,
        check=True,
    )
    return json.loads(resultado.stdout)


def test_cli_der_ref_igual_hyp_da_zero():
    saida = _rodar(
        "der",
        "--ref",
        str(DIR_FIXTURES / "exemplo_ref.rttm"),
        "--hyp",
        str(DIR_FIXTURES / "exemplo_ref.rttm"),
    )

    assert saida["der"] == 0.0


def test_cli_der_com_falante_trocado():
    saida = _rodar(
        "der",
        "--ref",
        str(DIR_FIXTURES / "exemplo_ref.rttm"),
        "--hyp",
        str(DIR_FIXTURES / "exemplo_hyp.rttm"),
    )

    assert saida["der"] > 0.0
    assert "der_collar_0_25" in saida


def test_cli_wer_normaliza_antes_de_comparar():
    saida = _rodar(
        "wer",
        "--ref",
        str(DIR_FIXTURES / "exemplo_ref.txt"),
        "--hyp",
        str(DIR_FIXTURES / "exemplo_hyp.txt"),
    )

    assert saida["wer"] == 0.0
