"""Sidecar Python do transcritor medico.

Roda como subprocesso disparado pelo C++ no momento do STOP da sessao
(QProcess, JSON via stdin/stdout). Ver contrato em
docs/superpowers/plans/2026-07-16-migracao-hibrida.md secao 0.
"""

__version__ = "0.1.0"

VERSAO_CONTRATO = 1
