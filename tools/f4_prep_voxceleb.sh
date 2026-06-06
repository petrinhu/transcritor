#!/usr/bin/env bash
# ─────────────────────────────────────────────────────────────────────────────
# F4 / ID-288 — Prepara um subconjunto do VoxCeleb1 test para o EER.
#
# VoxCeleb1 test: ~40 falantes (idXXXXX), cada um com varias falas (.wav 16kHz).
# É publico, gold-standard de EER de speaker, e SEM PII de paciente (celebridades
# em entrevistas no YouTube; nenhum dado clinico). Idioma EN — embeddings de
# speaker capturam TIMBRE (~language-agnostic), entao o EER ainda mede discriminacao
# de falante; a calibracao fina PT-BR dos thresholds e trabalho futuro.
#
# Subamostra N_SPK falantes x N_UTT falas para manter trials/runtime sob controle,
# converte cada .wav -> .f32 (mono 16k float32) via ffmpeg e emite o manifesto TSV
# (rotulo=id_do_falante <TAB> caminho.f32) consumido pelo f4_eval_embeddings.
#
# Uso: f4_prep_voxceleb.sh <zip> <outdir> [N_SPK] [N_UTT]
# ─────────────────────────────────────────────────────────────────────────────
set -euo pipefail

ZIP="${1:?uso: f4_prep_voxceleb.sh <zip> <outdir> [N_SPK] [N_UTT]}"
OUT="${2:?falta outdir}"
N_SPK="${3:-40}"
N_UTT="${4:-6}"

WAVROOT="$OUT/wav_extracted"
F32DIR="$OUT/f32"
MAN="$OUT/manifesto_voxceleb.tsv"

mkdir -p "$WAVROOT" "$F32DIR"

echo "[1/4] extraindo zip (pode demorar)..."
unzip -q -o "$ZIP" -d "$WAVROOT"

# A estrutura e wav/idXXXXX/<youtube>/<utt>.wav
BASE="$WAVROOT/wav"
[ -d "$BASE" ] || BASE="$WAVROOT"

echo "[2/4] selecionando $N_SPK falantes x ate $N_UTT falas..."
: > "$MAN"
spk_count=0
for spkdir in $(ls -d "$BASE"/id* 2>/dev/null | sort); do
  spk=$(basename "$spkdir")
  # pega ate N_UTT wavs determinísticos (sort) deste falante, de qualquer subpasta
  mapfile -t wavs < <(find "$spkdir" -name '*.wav' | sort | head -n "$N_UTT")
  [ "${#wavs[@]}" -ge 2 ] || continue   # precisa >=2 p/ formar par target
  i=0
  for w in "${wavs[@]}"; do
    out="$F32DIR/${spk}_$i.f32"
    ffmpeg -y -loglevel error -i "$w" -f f32le -ac 1 -ar 16000 "$out" 2>/dev/null || continue
    printf '%s\t%s\n' "$spk" "$out" >> "$MAN"
    i=$((i+1))
  done
  spk_count=$((spk_count+1))
  [ "$spk_count" -ge "$N_SPK" ] && break
done

echo "[3/4] manifesto: $MAN"
n_audio=$(wc -l < "$MAN")
n_spk=$(cut -f1 "$MAN" | sort -u | wc -l)
echo "[4/4] resumo: $n_spk falantes, $n_audio audios"
echo "  (trials target/non-target serao montados pelo scorer)"
