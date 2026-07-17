#!/usr/bin/env bash
# Fake sidecar: erro tipado do contrato (ok:false, erro.codigo=SEM_GPU).
set -euo pipefail
cat <<'JSON'
{"versao_contrato":1,"ok":false,"modo":"diarize","erro":{"codigo":"SEM_GPU","mensagem":"sem GPU disponivel","fase":"carga"}}
JSON
exit 4
