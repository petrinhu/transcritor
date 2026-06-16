#pragma once

#include <memory>
#include <vector>

#include "foundation/IProcessadorVAD.hpp" // ID-229: implementa a porta de pipeline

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
     * @brief Gate de despacho fatiado (ID-311): há voz em algum frame de 30 ms?
     *
     * Sobrescreve a default da porta para usar o sampleRate real configurado em
     * inicializar() (a default da porta assume 16 kHz). Fatia em janelas de 30 ms
     * e retorna true se qualquer janela passar detectarVoz — a MESMA granularidade
     * usada por extrairSegmentosVoz, sem inflar a interface (ISP).
     */
    bool temVozNoBloco(const std::vector<float>& amostras) override;

    /**
     * @brief Segmentos de fala do bloco (porta IProcessadorVAD, ID-322).
     *
     * Sobrescreve a default da porta (que assume 16 kHz) para usar o sampleRate
     * REAL configurado em inicializar(). Reaproveita o fatiamento de 30 ms de
     * extrairSegmentosVoz e adapta o par (inicio,fim) ao tipo de domínio
     * SegmentoFala — uma única lógica de detecção, sem duplicar a máquina de estados.
     */
    std::vector<SegmentoFala> segmentosFala(const std::vector<float>& amostras) override;

    /**
     * @brief Processa chunk e retorna segmentos de voz
     * @param amostras Áudio completo
     * @return Lista de (inicio_ms, fim_ms) dos segmentos de voz
     */
    std::vector<std::pair<int64_t, int64_t>>
    extrairSegmentosVoz(const std::vector<float>& amostras);

    /**
     * @brief Define threshold de sensibilidade
     * @param threshold 0.0 (menos sensível) a 1.0 (mais sensível)
     */
    void setSensibilidade(float threshold);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
