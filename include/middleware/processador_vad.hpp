#pragma once

#include <vector>
#include <memory>

#include "foundation/IProcessadorVAD.hpp"  // ID-229: implementa a porta de pipeline

/**
 * @brief Processador de Voice Activity Detection (VAD)
 *
 * Responsabilidade única: Detectar segmentos de voz vs silêncio
 *
 * Usa algoritmo WebRTC VAD ou Silero VAD (ONNX) para detecção.
 */
class ProcessadorVAD : public IProcessadorVAD {
public:
    ProcessadorVAD();
    ~ProcessadorVAD();

    /**
     * @brief Inicializa processador VAD
     * @param sampleRate Taxa de amostragem (ex: 16000)
     * @return true se sucesso
     */
    bool inicializar(int sampleRate = 16000);

    /**
     * @brief Processa amostras e detecta voz
     * @param amostras Áudio em float32
     * @return true se voz detectada
     */
    bool detectarVoz(const std::vector<float>& amostras) override;

    /**
     * @brief Processa chunk e retorna segmentos de voz
     * @param amostras Áudio completo
     * @return Lista de (inicio_ms, fim_ms) dos segmentos de voz
     */
    std::vector<std::pair<int64_t, int64_t>> extrairSegmentosVoz(
        const std::vector<float>& amostras
    );

    /**
     * @brief Define threshold de sensibilidade
     * @param threshold 0.0 (menos sensível) a 1.0 (mais sensível)
     */
    void setSensibilidade(float threshold);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

