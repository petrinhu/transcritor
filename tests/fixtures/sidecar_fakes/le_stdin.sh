#!/usr/bin/env bash
# Fake sidecar: prova que os params trafegam por STDIN (não argv/env). Lê o
# stdin inteiro, valida a presença de duas chaves do contrato; se ausentes,
# falha (exit 1) sem produzir stdout — só então ecoa a fixture de sucesso.
set -euo pipefail
entrada="$(cat)"
if [[ "$entrada" != *versao_contrato* || "$entrada" != *wav* ]]; then
    exit 1
fi
cat "$FAKE_FIXTURE"
