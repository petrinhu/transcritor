#pragma once

#include <memory>
#include <vector>

#include "foundation/ISupressorRuido.hpp" // ID-229: implementa a porta de pipeline

/**
 * @class SupressorRuido
 * @brief Remove ruído de fundo preservando a voz usando RNNoise
 *
 * Camada: Middleware
 * Responsabilidade: Limpeza de áudio em tempo real
 */
class SupressorRuido : public ISupressorRuido {
public:
    SupressorRuido();
    ~SupressorRuido();

    /**
     * @brief Inicializa o supressor
     * @param taxaAmostragem Taxa do áudio de entrada (ex: 16000)
     */
    bool inicializar(int taxaAmostragem);

    /**
     * @brief Processa um bloco de áudio e remove o ruído
     * @param amostras Vetor de amostras float (modificado in-place)
     *
     * ID-311: se o supressor estiver DESLIGADO (default, ver definirHabilitado),
     * retorna cedo deixando `amostras` intacto — sem RNNoise, sem redimensionar.
     */
    void processar(std::vector<float>& amostras) override;

    /**
     * @brief Liga/desliga o estágio de supressão RNNoise.
     * @param habilitado true para processar com RNNoise; false (default) = bypass.
     *
     * ID-311: o RNNoise roda a 48kHz/480 amostras por frame, mas a entrada é
     * 16kHz/160 amostras. O caminho atual faz zero-padding 160→480, o que NÃO é
     * resample: a FFT do RNNoise vê 2/3 de silêncio, classifica como ruído e
     * suprime a VOZ (saída medida ~400× atenuada → VAD nunca abre, whisper nunca
     * dispara). Decisão do líder: desligar agora (bypass) e consertar depois com
     * resample real 16k↔48k (item futuro). Setter fica só no concreto — a porta
     * ISupressorRuido permanece mínima (ISP); o composition root configura.
     */
    void definirHabilitado(bool habilitado);

    /**
     * @brief Consulta se o estágio RNNoise está ligado (predicado).
     */
    [[nodiscard]] bool habilitado() const;

    /**
     * @brief Descarta amostras residuais pendentes (fim/limite de sessão)
     *
     * Zera com OPENSSL_cleanse o buffer de sobra de PCM biométrico. Deve ser
     * chamado entre sessões para evitar que áudio de um paciente vaze para o
     * processamento do próximo (LGPD).
     */
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
