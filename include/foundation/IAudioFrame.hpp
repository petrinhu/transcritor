#pragma once

#include "foundation/audio_constants.hpp"
#include "foundation/secure_memory.hpp"
#include <vector>

/**
 * @brief Quadro de áudio do pipeline (PCM + metadados). Ver ADR-0004.
 *
 * Camada: Foundation (tipo de domínio trafegado pelas portas STT/diarização).
 *
 * ID-13: dá nome ao "quadro de áudio" (ubiquitous language) e transporta os
 * metadados (sampleRate, canais) junto com as amostras — eliminando os pressupostos
 * implícitos "16 kHz mono" espalhados em constantes mágicas.
 *
 * O campo `pcm` usa SecureVec<float> (ZeroingAllocator, ID-231): o PCM de voz é dado
 * biométrico/LGPD, e a zeroização em TODO realloc e na destruição passa a ser garantia
 * de TIPO — não depende mais de envolver manualmente em SecureBuffer (ID-176) em cada
 * método. Fail-secure por construção.
 */
struct IAudioFrame {
    SecureVec<float> pcm;                ///< Amostras PCM; zeroadas no dtor/realloc.
    int sampleRate = audio::kSampleRate; ///< Taxa de amostragem em Hz (default 16 kHz).
    int canais = 1;                      ///< Número de canais (default mono).

    IAudioFrame() = default;

    /**
     * @brief Constrói a partir de um vector<float> cru (caminho de migração).
     *
     * Copia os elementos para o SecureVec (begin/end). Usado no ponto de entrada do
     * pipeline (ex.: converterParaFloat → IAudioFrame). Movimentos internos posteriores
     * do IAudioFrame não copiam.
     */
    explicit IAudioFrame(std::vector<float> data, int sr = audio::kSampleRate, int ch = 1)
        : pcm(data.begin(), data.end()), sampleRate(sr), canais(ch) {}
};
