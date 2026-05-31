#pragma once

#include <vector>

/**
 * @class ISupressorRuido
 * @brief Porta (DIP) para o estágio de supressão de ruído do pipeline.
 *
 * Camada: Foundation (Core)
 * ID-229: a Foundation orquestra o pipeline contra esta abstração em vez de
 * depender do concreto SupressorRuido (Middleware). Mínima por design —
 * expõe apenas o método consumido internamente em processarAudio().
 *
 * Não é QObject: o estágio é chamado de forma síncrona, sem sinais.
 */
class ISupressorRuido {
public:
    virtual ~ISupressorRuido() = default;

    /**
     * @brief Remove ruído de fundo preservando a voz.
     * @param buffer Vetor de amostras float, modificado in-place.
     */
    virtual void processar(std::vector<float>& buffer) = 0;
};
