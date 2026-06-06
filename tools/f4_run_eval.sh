#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# F4 / ID-288 — Orquestra o EER fim-a-fim para os modelos candidatos.
#
# Dado um manifesto (rotulo<TAB>caminho.f32) e um diretorio de modelos, roda o
# eval tool C++ (featurizer F3 + ONNX, caminho REAL de producao) em cada modelo e
# depois o scorer Python (EER). Imprime os EERs lado a lado.
#
# Pre-requisito: build com -DBUILD_F4_EVAL_TOOL=ON (alvo f4_eval_embeddings).
#
# Uso: f4_run_eval.sh <manifesto.tsv> <out_emb_dir>
#   Modelos lidos de F4_MODELS_DIR (default /tmp/f4_models): *.onnx
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

MAN="${1:?uso: f4_run_eval.sh <manifesto.tsv> <out_emb_dir>}"
EMB="${2:?falta out_emb_dir}"
MODELS_DIR="${F4_MODELS_DIR:-/tmp/f4_models}"

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
TOOL="$REPO/build/f4_eval_embeddings"
SCORER="$REPO/tools/f4_score_eer.py"

[ -x "$TOOL" ] || { echo "ERRO: $TOOL nao existe. Compile com -DBUILD_F4_EVAL_TOOL=ON"; exit 1; }
mkdir -p "$EMB"

prefixes=()
for onnx in "$MODELS_DIR"/*.onnx; do
  nome=$(basename "$onnx" .onnx)
  echo "=== extraindo embeddings: $nome ==="
  "$TOOL" "$onnx" "$MAN" "$EMB/$nome"
  prefixes+=("$EMB/$nome")
done

echo
echo "=== EER (featurizer F3 + ONNX, caminho real de producao) ==="
python3 "$SCORER" "${prefixes[@]}"
