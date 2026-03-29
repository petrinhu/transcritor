#ifndef NORMALIZADOR_AUDIO_HPP
#define NORMALIZADOR_AUDIO_HPP

#include <vector>
#include <cstdint>

/**
 * @class NormalizadorAudio
 * @brief Normalização de áudio (ganho, RMS)
 * 
 * Camada: Middleware
 * Responsabilidade: Ajustar nível de áudio para -16dB RMS
 */
class NormalizadorAudio {
public:
    explicit NormalizadorAudio(float alvoDb = -16.0f);
    ~NormalizadorAudio() = default;

    void normalizar(std::vector<float>& dados);
    void setAlvoDb(float db);
    [[nodiscard]] float getRmsAtual(const std::vector<float>& dados) const;

private:
    float alvoDb_;
    float calcularFatorGanho(float rmsAtual) const;
};

#endif // NORMALIZADOR_AUDIO_HPP
