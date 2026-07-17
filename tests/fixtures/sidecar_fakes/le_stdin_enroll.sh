#!/usr/bin/env bash
# Fake sidecar: prova que os params do modo enroll trafegam por STDIN (não
# argv/env). Lê o stdin inteiro, valida a presença de "enroll" (modo) e
# "pyannote_dir" (único campo obrigatório de "modelos" nesse modo); se
# ausentes, falha (exit 1) sem produzir stdout — só então ecoa a fixture de
# sucesso.
set -euo pipefail
entrada="$(cat)"
if [[ "$entrada" != *enroll* || "$entrada" != *pyannote_dir* ]]; then
    exit 1
fi
cat "$FAKE_FIXTURE"
