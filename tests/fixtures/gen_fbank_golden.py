#!/usr/bin/env python3
"""Gera o gabarito (golden) de paridade do featurizer fbank do GerenciadorEmbeddings (F3, ID-288).

CONTEXTO
========
O front-end acústico do `GerenciadorEmbeddings` (src/middleware/gerenciador_embeddings.cpp)
foi migrado de log-mel "caseiro" (MEL-MAJOR [1,80,T], SEM CMN) para fbank estilo Kaldi
80-dim TIME-MAJOR [1,T,80] + CMN global (mean-only). Os modelos de speaker embedding
(CAM++/WeSpeaker/pyannote-onnx) esperam exatamente esse front-end; divergência degrada o
embedding SEM dar erro (risco clínico). Este script produz o gabarito numérico que trava a
corretude do C++ via teste de paridade (cos_sim > 0.9999).

LIB DE REFERÊNCIA
=================
kaldi-native-fbank == 1.22.3  (impl canônica C++ do fbank do Kaldi, é a que os modelos
                               onnx de speaker usam a montante). numpy == 2.4.x.
Instale (ambiente de DEV, 1x; NÃO entra no build do app):

    python3 -m venv /tmp/f3venv
    /tmp/f3venv/bin/pip install kaldi-native-fbank numpy

COMO REGENERAR
==============
    /tmp/f3venv/bin/python tests/fixtures/gen_fbank_golden.py

Isto reescreve:
    tests/fixtures/fbank_input_pcm.f32   (sinal PCM de entrada, float32 cru little-endian)
    tests/fixtures/fbank_golden.f32      (features [T,80] time-major float32, JÁ com CMN global)

SEED / DETERMINISMO
===================
PCM = soma de senoides em frequências fixas + ruído gaussiano de numpy.random.default_rng(SEED).
SEED é fixa (abaixo). Mesmo SEED + mesma versão da lib => mesmos bytes. ~1.5 s @ 16 kHz.

SPEC DO FEATURIZER (TRAVADA — fbank Kaldi 80-dim)
=================================================
  - 16 kHz mono, frame_length 25 ms (400 samp), frame_shift 10 ms (160 samp), n_fft 512.
  - dither 0, snip_edges False, use_energy False, remove_dc_offset True, preemphasis 0.97.
  - janela POVEY, escala mel HTK/Kaldi (NÃO slaney), use_power True, use_log_fbank True.
  - high_freq = -400  (=> Nyquist-400 = 7600 Hz). low_freq e demais => default da lib.
  - CMN GLOBAL, MEAN-ONLY: feats[:,d] -= mean_t(feats[:,d])  (aplicado AQUI e no C++).

FORMATO DO .f32 (à prova de ambiguidade)
========================================
  fbank_golden.f32:  [int32 T][int32 80] cabeçalho, depois T*80 float32 TIME-MAJOR
                     (linha = frame t; coluna = mel bin d). Já com CMN aplicado.
  fbank_input_pcm.f32: [int32 N] cabeçalho, depois N float32 (PCM cru em [-1,1]).

O C++ (computarFbankParaTeste) deve bater cos_sim(flatten(C++), flatten(golden)) > 0.9999.
"""

from __future__ import annotations

import struct
from pathlib import Path

import numpy as np
import kaldi_native_fbank as knf

# ── Parâmetros do gabarito ────────────────────────────────────────────────────
SEED = 20260605          # data da tarefa F3; fixa => determinismo
SAMPLE_RATE = 16000
DURACAO_S = 1.5
N_SAMPLES = int(round(SAMPLE_RATE * DURACAO_S))  # 24000
N_MELS = 80
HIGH_FREQ = -400.0       # Nyquist - 400 = 7600 Hz (spec)

FIXTURES_DIR = Path(__file__).resolve().parent
PCM_OUT = FIXTURES_DIR / "fbank_input_pcm.f32"
GOLDEN_OUT = FIXTURES_DIR / "fbank_golden.f32"


def gerar_pcm() -> np.ndarray:
    """Sinal determinístico: soma de senoides (formantes-ish) + ruído gaussiano leve.

    Frequências escolhidas dentro da banda útil de voz para exercitar vários mel bins.
    Amplitude final normalizada para ~[-1, 1] (float32), como o PCM real do pipeline.
    """
    rng = np.random.default_rng(SEED)
    t = np.arange(N_SAMPLES, dtype=np.float64) / SAMPLE_RATE
    sig = (
        0.60 * np.sin(2.0 * np.pi * 220.0 * t)   # fundamental grave
        + 0.30 * np.sin(2.0 * np.pi * 740.0 * t)  # formante 1
        + 0.18 * np.sin(2.0 * np.pi * 1650.0 * t)  # formante 2
        + 0.10 * np.sin(2.0 * np.pi * 3000.0 * t)  # alta
    )
    sig += 0.02 * rng.standard_normal(N_SAMPLES)  # ruído determinístico (rng com SEED)
    # Normaliza para |x| <= 1 com folga (evita clipping), preservando forma.
    pico = float(np.max(np.abs(sig)))
    if pico > 0.0:
        sig = sig / (pico * 1.02)
    return sig.astype(np.float32)


def calcular_fbank(pcm: np.ndarray) -> np.ndarray:
    """Roda o fbank de referência (kaldi-native-fbank) com a spec travada.

    Retorna [T, 80] time-major float32, SEM CMN (CMN é aplicado em seguida).
    """
    opts = knf.FbankOptions()

    fo = opts.frame_opts
    fo.samp_freq = float(SAMPLE_RATE)
    fo.frame_length_ms = 25.0   # 400 samp @ 16k
    fo.frame_shift_ms = 10.0    # 160 samp @ 16k
    fo.dither = 0.0
    fo.preemph_coeff = 0.97
    fo.remove_dc_offset = True
    fo.window_type = "povey"
    fo.snip_edges = False
    fo.round_to_power_of_two = True  # 400 -> 512 = n_fft (spec)

    mo = opts.mel_opts
    mo.num_bins = N_MELS
    mo.high_freq = HIGH_FREQ
    # low_freq e demais => default da lib (a verdade é o gabarito).
    # Escala mel HTK/Kaldi clássica (1127*ln(1+f/700)) — NÃO slaney/librosa.
    mo.use_slaney_mel_scale = False
    mo.is_librosa = False

    opts.use_energy = False
    opts.use_power = True
    opts.use_log_fbank = True

    fbank = knf.OnlineFbank(opts)
    fbank.accept_waveform(float(SAMPLE_RATE), pcm.tolist())
    fbank.input_finished()

    n = fbank.num_frames_ready
    if n <= 0:
        raise RuntimeError("fbank produziu 0 frames — sinal curto demais?")
    feats = np.empty((n, N_MELS), dtype=np.float32)
    for i in range(n):
        feats[i, :] = np.asarray(fbank.get_frame(i), dtype=np.float32)
    return feats


def aplicar_cmn_global_mean_only(feats: np.ndarray) -> np.ndarray:
    """CMN global mean-only: subtrai a média ao longo do tempo por dimensão.

    feats[:, d] -= mean_t(feats[:, d]). MESMA normalização exigida do C++.
    """
    media = feats.mean(axis=0, keepdims=True)  # [1, 80]
    return (feats - media).astype(np.float32)


def gravar_pcm(path: Path, pcm: np.ndarray) -> None:
    with open(path, "wb") as f:
        f.write(struct.pack("<i", int(pcm.shape[0])))  # int32 N
        f.write(pcm.astype("<f4").tobytes())


def gravar_golden(path: Path, feats: np.ndarray) -> None:
    t_frames, n_mels = feats.shape
    assert n_mels == N_MELS, f"esperava {N_MELS} mel bins, veio {n_mels}"
    with open(path, "wb") as f:
        f.write(struct.pack("<ii", int(t_frames), int(n_mels)))  # int32 T, int32 80
        # time-major: linha t, depois bins 0..79 — tobytes() de array C-contíguo já é assim.
        f.write(np.ascontiguousarray(feats, dtype="<f4").tobytes())


def main() -> None:
    pcm = gerar_pcm()
    feats = calcular_fbank(pcm)
    feats_cmn = aplicar_cmn_global_mean_only(feats)

    gravar_pcm(PCM_OUT, pcm)
    gravar_golden(GOLDEN_OUT, feats_cmn)

    t_frames = feats_cmn.shape[0]
    print(f"kaldi-native-fbank == {knf.__version__}")
    print(f"SEED               = {SEED}")
    print(f"PCM N_SAMPLES      = {pcm.shape[0]}  ({DURACAO_S}s @ {SAMPLE_RATE} Hz)")
    print(f"FBANK shape [T,80] = [{t_frames}, {N_MELS}] (time-major, CMN global mean-only)")
    print(f"high_freq          = {HIGH_FREQ}  (Nyquist-400 = 7600 Hz)")
    print(f"escreveu           : {PCM_OUT}")
    print(f"escreveu           : {GOLDEN_OUT}")
    print("C++ alvo de paridade: cos_sim(flatten(C++), flatten(golden)) > 0.9999")


if __name__ == "__main__":
    main()
