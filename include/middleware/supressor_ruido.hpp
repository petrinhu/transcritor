#pragma once

#include <vector>
#include <memory>

#include "foundation/ISupressorRuido.hpp"  // ID-229: implementa a porta de pipeline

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
     */
    void processar(std::vector<float>& amostras) override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

