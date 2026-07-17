#!/usr/bin/env python3
"""CLI do harness de medicao: `medir.py der|wer --ref ... --hyp ...`.

Imprime o resultado como JSON no stdout (consumivel por CI/scripts). Erros
de leitura de arquivo saem por stderr com exit code != 0.
"""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from der import medir_der
from wer import wer as medir_wer


def _ler(caminho: str) -> str:
    return Path(caminho).read_text(encoding="utf-8")


def _comando_der(args: argparse.Namespace) -> dict:
    return medir_der(_ler(args.ref), _ler(args.hyp))


def _comando_wer(args: argparse.Namespace) -> dict:
    return medir_wer(_ler(args.ref), _ler(args.hyp))


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(prog="medir.py", description=__doc__)
    subparsers = parser.add_subparsers(dest="comando", required=True)

    p_der = subparsers.add_parser("der", help="DER entre dois RTTM")
    p_der.add_argument("--ref", required=True, help="RTTM de referencia")
    p_der.add_argument("--hyp", required=True, help="RTTM de hipotese")
    p_der.set_defaults(func=_comando_der)

    p_wer = subparsers.add_parser("wer", help="WER entre dois textos")
    p_wer.add_argument("--ref", required=True, help="texto de referencia")
    p_wer.add_argument("--hyp", required=True, help="texto de hipotese")
    p_wer.set_defaults(func=_comando_wer)

    args = parser.parse_args(argv)

    try:
        resultado = args.func(args)
    except OSError as erro:
        print(f"erro ao ler arquivo: {erro}", file=sys.stderr)
        return 1

    print(json.dumps(resultado, ensure_ascii=False))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
