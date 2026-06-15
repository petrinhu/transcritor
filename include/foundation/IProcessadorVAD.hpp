#pragma once

#include <cstddef>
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

    /**
     * @brief Gate de despacho fatiado: há voz em ALGUM frame de 30 ms do bloco?
     *
     * ID-311: o gate de produção (Foundation::processarBufferCompleto) recebe o
     * bloco INTEIRO de ~3 s. Chamar detectarVoz() sobre 3 s calcula UM único RMS
     * médio — numa fala com pausas naturais a energia da voz é diluída pelo
     * silêncio e o RMS médio cai abaixo do limiar, fechando o gate eternamente
     * (o whisper nunca é chamado). Este método fatia o bloco em janelas de 30 ms
     * e retorna true se QUALQUER janela tiver voz.
     *
     * Trade-off clínico (decisão do líder, ID-311): falso-negativo (perder fala)
     * é pior que falso-positivo barato (transcrever silêncio → whisper devolve
     * texto vazio, já filtrado a jusante). Por isso a semântica é "OR de frames".
     *
     * Implementação default (16 kHz / 480 amostras por frame) reaproveita apenas
     * detectarVoz() — não infla a interface (ISP: porta com 2 métodos) e serve a
     * TODOS os implementadores sem alterá-los. O concreto ProcessadorVAD a
     * sobrescreve para usar seu sampleRate real.
     *
     * @param amostras Bloco de áudio float32 (tipicamente ~3 s).
     * @return true se ao menos um frame de 30 ms contiver voz.
     */
    virtual bool temVozNoBloco(const std::vector<float>& amostras) {
        constexpr std::size_t kFrame = (16000 * 30) / 1000; // 480 amostras = 30 ms @16k
        if (amostras.size() < kFrame)
            return detectarVoz(amostras);
        for (std::size_t i = 0; i + kFrame <= amostras.size(); i += kFrame) {
            const std::vector<float> janela(amostras.begin() + static_cast<std::ptrdiff_t>(i),
                                            amostras.begin() +
                                                static_cast<std::ptrdiff_t>(i + kFrame));
            if (detectarVoz(janela))
                return true;
        }
        return false;
    }
};
