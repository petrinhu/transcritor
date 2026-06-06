#!/usr/bin/env python3
# ─────────────────────────────────────────────────────────────────────────────
# F4 / ID-288 — Scorer de EER a partir dos embeddings dumpados pelo eval tool C++.
#
# Lê <prefix>.emb.f32 (matriz [N,D] float32 LE, row-major) + <prefix>.meta.tsv
# (rotulo<TAB>D<TAB>nFrames por linha, mesma ordem), monta TODOS os pares de
# trial (target = mesmo rotulo, non-target = rotulos diferentes), calcula a
# similaridade cosseno de cada par e computa o EER (ponto onde FAR == FRR).
#
# Os embeddings JA vem L2-normalizados do GerenciadorEmbeddings (produto interno
# = cosseno); ainda assim re-normalizamos defensivamente.
#
# Uso: f4_score_eer.py <prefix1> [<prefix2> ...]   # 1+ modelos lado a lado
#      (cada <prefix> e o out_prefix usado no eval tool, sem .emb.f32)
#
# Sem dependencia alem de numpy. EER por varredura de threshold (denso o
# suficiente para o tamanho de eval set de F4); imprime tambem AUC e nº de trials.
# ─────────────────────────────────────────────────────────────────────────────
import sys
import os
import numpy as np


def carregar(prefix):
    meta_path = prefix + ".meta.tsv"
    emb_path = prefix + ".emb.f32"
    rotulos, dims = [], []
    with open(meta_path) as f:
        for ln in f:
            ln = ln.strip()
            if not ln:
                continue
            campos = ln.split("\t")
            rotulos.append(campos[0])
            dims.append(int(campos[1]))
    assert len(set(dims)) == 1, f"{prefix}: dims inconsistentes {set(dims)}"
    D = dims[0]
    raw = np.fromfile(emb_path, dtype="<f4")
    assert raw.size == len(rotulos) * D, (
        f"{prefix}: emb tem {raw.size} floats, esperado {len(rotulos)}*{D}={len(rotulos)*D}"
    )
    X = raw.reshape(len(rotulos), D).astype(np.float64)
    # re-normalizacao defensiva (ja vem L2-norm do C++).
    norms = np.linalg.norm(X, axis=1, keepdims=True)
    norms[norms < 1e-12] = 1.0
    X = X / norms
    return X, np.array(rotulos)


def montar_trials(X, rotulos):
    """Todos os pares (i<j). Score = cosseno. Label = 1 se mesmo falante."""
    n = len(rotulos)
    scores, labels = [], []
    for i in range(n):
        for j in range(i + 1, n):
            s = float(np.dot(X[i], X[j]))
            scores.append(s)
            labels.append(1 if rotulos[i] == rotulos[j] else 0)
    return np.array(scores), np.array(labels, dtype=int)


def eer_e_auc(scores, labels):
    """EER por varredura densa de threshold (cosseno em [-1,1]). Retorna eer, thr, auc."""
    tgt = scores[labels == 1]
    non = scores[labels == 0]
    if len(tgt) == 0 or len(non) == 0:
        return float("nan"), float("nan"), float("nan")

    # AUC (prob. de score(target) > score(non-target)) via contagem direta.
    # Mann-Whitney U normalizado. O(n_t * n_n) — ok para eval set de F4.
    greater = 0.0
    for s in tgt:
        greater += np.sum(s > non) + 0.5 * np.sum(s == non)
    auc = greater / (len(tgt) * len(non))

    # EER: varre thresholds nos valores unicos dos scores.
    thrs = np.unique(np.concatenate([scores, [-1.0, 1.0]]))
    best_eer, best_thr, best_gap = 1.0, 0.0, 9e9
    for thr in thrs:
        # aceita par se score >= thr.
        far = np.mean(non >= thr)          # non-target aceito = falso positivo
        frr = np.mean(tgt < thr)           # target rejeitado = falso negativo
        gap = abs(far - frr)
        if gap < best_gap:
            best_gap, best_eer, best_thr = gap, (far + frr) / 2.0, float(thr)
    return best_eer, best_thr, auc


def main():
    if len(sys.argv) < 2:
        print("uso: f4_score_eer.py <prefix1> [<prefix2> ...]", file=sys.stderr)
        sys.exit(2)

    print(f"{'MODELO':<34} {'D':>4} {'N':>4} {'tgt':>5} {'non':>6} {'EER%':>7} {'thr':>7} {'AUC':>6}")
    print("-" * 80)
    for prefix in sys.argv[1:]:
        nome = os.path.basename(prefix)
        X, rotulos = carregar(prefix)
        scores, labels = montar_trials(X, rotulos)
        n_tgt = int(np.sum(labels == 1))
        n_non = int(np.sum(labels == 0))
        eer, thr, auc = eer_e_auc(scores, labels)
        print(f"{nome:<34} {X.shape[1]:>4} {len(rotulos):>4} {n_tgt:>5} {n_non:>6} "
              f"{eer*100:>6.2f}% {thr:>7.4f} {auc:>6.4f}")


if __name__ == "__main__":
    main()
