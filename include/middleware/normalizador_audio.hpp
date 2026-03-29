#ifndef NORMALIZADOR_AUDIO_HPP
#define NORMALIZADOR_AUDIO_HPP

#include <vector>
#include <memory>
#include <cstdint>

/**
 * @class NormalizadorAudio
 * @brief Normalização de áudio (AGC - Automatic Gain Control)
 * 
 * Camada: Middleware
 * Responsabilidade: Ajustar nível de áudio para um RMS alvo (ex: -16dB)
 * de forma suave e protegendo contra clipping.
 */
class NormalizadorAudio {
public:
    explicit NormalizadorAudio(float alvoDb = -16.0f);
    ~NormalizadorAudio();

    /**
     * @brief Aplica normalização automática ao buffer de áudio
     */
    void normalizar(std::vector<float>& dados);

    /**
     * @brief Define o nível RMS alvo em decibéis
     */
    void setAlvoDb(float db);

    /**
     * @brief Calcula o RMS atual de um bloco de áudio
     */
    [[nodiscard]] float getRmsAtual(const std::vector<float>& dados) const;

private:
    float calcularFatorGanho(float rmsAtual) const;

    float alvoDb_;
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // NORMALIZADOR_AUDIO_HPP
