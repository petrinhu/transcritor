#!/usr/bin/env bash
# Fake sidecar: sucesso (modo enroll). Ecoa a fixture do contrato
# (sidecar_saida_enroll_exemplo.json) apontada por FAKE_FIXTURE, ignorando o
# stdin recebido.
set -euo pipefail
cat "$FAKE_FIXTURE"
