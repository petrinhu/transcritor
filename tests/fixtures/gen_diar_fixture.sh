#!/usr/bin/env bash
# Gera a fixture de diarização de 2 vozes (R2-T2): tests/fixtures/diar_2vozes_16k.wav
#
# CONTEXTO
# ========
# O adapter MotorDiarizacaoSherpa (IDiarizadorLote) diariza uma gravação INTEIRA em lote
# (sherpa OfflineSpeakerDiarization) e rotula os falantes pessoa_0, pessoa_1, ... por
# ORDEM DE PRIMEIRA APARIÇÃO. O teste de aceitação (tests/test_diarizacao_sherpa.cpp)
# precisa de um WAV com DUAS vozes claramente distintas, em sequência temporal
# determinística (voz A primeiro, depois voz B), para validar:
#   (1) que o motor separa EXATAMENTE 2 falantes;
#   (2) que o rótulo pessoa_0 cai no segmento de menor inicio_ms (a 1ª voz).
#
# Por que sintético (espeak-ng) e não voz humana
# ===============================================
# - Reprodutível por qualquer dev/CI, sem PII (LGPD): nenhuma voz real de paciente.
# - Determinístico: as duas vozes são timbres MUITO diferentes (uma masculina grave,
#   +m3; uma feminina aguda, +f4) — separáveis pelo embedding CAM++ 192-dim.
# - Documentado e versionado como o gen_fbank_golden.py (F3/ID-288).
#
# FERRAMENTAS (DEV, não entram no build do app)
# ==============================================
#   espeak-ng  (síntese TTS por voz)   — dnf install espeak-ng
#   ffmpeg     (concat + resample)     — dnf install ffmpeg
#   (sox é alternativa para concat; usamos ffmpeg por padrão)
#
# USO
# ===
#   bash tests/fixtures/gen_diar_fixture.sh
# Saída: tests/fixtures/diar_2vozes_16k.wav  (mono, 16 kHz, PCM s16) — versionado no git.
#
# LAYOUT TEMPORAL DETERMINÍSTICO (o que o teste assume)
# =====================================================
#   [0.0s ............ voz A (masculina, +m3) ...........]
#   [............... 0.6s de silêncio (separa os turnos) ...............]
#   [.................... voz B (feminina, +f4) ....................]
# Logo: o PRIMEIRO segmento de fala é SEMPRE a voz A ⇒ pessoa_0 = voz A; voz B = pessoa_1.

set -euo pipefail

DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${DIR}/diar_2vozes_16k.wav"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT

for bin in espeak-ng ffmpeg; do
    command -v "${bin}" >/dev/null 2>&1 || {
        echo "ERRO: '${bin}' não encontrado. Instale (Fedora): sudo dnf install ${bin}" >&2
        exit 1
    }
done

# Voz A — masculina grave, fala portuguesa longa o bastante p/ o segmentador pegar turno.
espeak-ng -v "mb/mb-pt1" 2>/dev/null -w "${TMP}/a.wav" \
    "Bom dia doutor, vim aqui hoje por causa de uma dor no peito que sinto há vários dias." \
    || espeak-ng -v "pt+m3" -s 150 -w "${TMP}/a.wav" \
    "Bom dia doutor, vim aqui hoje por causa de uma dor no peito que sinto há vários dias."

# Voz B — feminina aguda, timbre claramente distinto da voz A.
espeak-ng -v "pt+f4" -s 165 -p 75 -w "${TMP}/b.wav" \
    "Entendo perfeitamente. Vamos examinar com calma e pedir alguns exames para investigar isso."

# 0.6 s de silêncio entre os turnos (mono, 16 kHz) — separa as falas no tempo.
ffmpeg -hide_banner -loglevel error -y \
    -f lavfi -i anullsrc=channel_layout=mono:sample_rate=16000 -t 0.6 "${TMP}/sil.wav"

# Normaliza cada voz para mono 16 kHz s16 antes de concatenar (espeak sai a 22050 Hz).
for f in a b; do
    ffmpeg -hide_banner -loglevel error -y -i "${TMP}/${f}.wav" \
        -ac 1 -ar 16000 -sample_fmt s16 "${TMP}/${f}_16k.wav"
done

# Concatena: A → silêncio → B. A ordem É o contrato (A primeiro ⇒ pessoa_0 = A).
ffmpeg -hide_banner -loglevel error -y \
    -i "${TMP}/a_16k.wav" -i "${TMP}/sil.wav" -i "${TMP}/b_16k.wav" \
    -filter_complex "[0:a][1:a][2:a]concat=n=3:v=0:a=1[out]" \
    -map "[out]" -ac 1 -ar 16000 -sample_fmt s16 "${OUT}"

echo "OK: fixture gerada em ${OUT}"
ffmpeg -hide_banner -i "${OUT}" 2>&1 | grep -E "Duration|Stream" || true
