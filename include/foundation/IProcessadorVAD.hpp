#pragma once

#include <vector>

/**
 * @class IProcessadorVAD
 * @brief Porta (DIP) para o estágio de Voice Activity Detection do pipeline.
 *
 * Camada: Foundation (Core)
 * ID-229: a Foundation orquestra o pipeline contra esta abstração em vez de
 * depender do concreto ProcessadorVAD (Middleware). Mínima por design —
 * expõe apenas o método consumido internamente em processarAudio().
 *
 * Não é QObject: o estágio é chamado de forma síncrona dentro do worker
 * QtConcurrent, sem sinais.
 */
class IProcessadorVAD {
public:
    virtual ~IProcessadorVAD() = default;

    /**
     * @brief Detecta presença de voz no bloco de amostras.
     * @param amostras Áudio em float32 (já pré-processado pelo supressor).
     * @return true se voz detectada.
     */
    virtual bool detectarVoz(const std::vector<float>& amostras) = 0;
};
