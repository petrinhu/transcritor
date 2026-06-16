#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

/**
 * @struct SegmentoFala
 * @brief Fronteiras temporais de UM trecho de fala dentro de um bloco de áudio.
 *
 * Camada: Foundation (tipo de domínio do estágio VAD; ubiquitous language).
 *
 * ID-322: dá nome às fronteiras t0/t1 que o VAD computa — substitui o
 * std::pair<int64_t,int64_t> mágico (em que first/second não dizem o que são).
 * Os tempos são RELATIVOS ao início do bloco analisado (não Unix epoch), em
 * milissegundos. Invariante: inicio_ms <= fim_ms.
 */
struct SegmentoFala {
    int64_t inicio_ms = 0; ///< Início da fala no bloco, em ms (relativo ao bloco).
    int64_t fim_ms = 0;    ///< Fim da fala no bloco, em ms (relativo ao bloco).

    bool operator==(const SegmentoFala&) const = default;
};

/**
 * @class IProcessadorVAD
 * @brief Porta (DIP) para o estágio de Voice Activity Detection do pipeline.
 *
 * Camada: Foundation (Core)
 * ID-229: a Foundation orquestra o pipeline contra esta abstração em vez de
 * depender do concreto ProcessadorVAD (Middleware). Mínima por design —
 * expõe apenas os métodos consumidos internamente em processarAudio().
 *
 * ISP: 3 métodos (detectarVoz, temVozNoBloco, segmentosFala) — todos com a mesma
 * responsabilidade (decisão de voz/silêncio sobre um bloco), abaixo do teto de 5.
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

    /**
     * @brief Extrai os SEGMENTOS de fala (fronteiras t0/t1) do bloco — base do
     *        chunking VAD-driven (ID-322).
     *
     * O chunking de 3 s por relógio (causa-raiz nº1 da baixa qualidade, C1) corta o
     * áudio no meio de palavras; o Whisper foi treinado em janelas de até 30 s e
     * precisa de fala completa para contextualizar. A Foundation usa estes segmentos
     * para acumular PCM até o FIM DE FALA (silêncio sustentado) e só então despachar
     * uma janela de fala íntegra ao motor STT.
     *
     * Implementação default (16 kHz, fatiamento de 30 ms reusando detectarVoz):
     * abre um segmento quando uma janela tem voz e o fecha quando volta o silêncio,
     * exatamente como ProcessadorVAD::extrairSegmentosVoz. Mantém a porta mínima
     * (ISP) e serve a TODOS os implementadores legados (VadSilero, fakes de teste)
     * sem obrigá-los a implementar. Concretos com informação melhor sobrescrevem:
     *  - ProcessadorVAD usa o sampleRate REAL configurado;
     *  - VadSileroWhisper devolve os segmentos NATIVOS do LSTM Silero (t0/t1 do
     *    whisper_vad), bem mais precisos que o RMS fatiado.
     *
     * @param amostras Bloco de áudio float32 (16 kHz mono na default).
     * @return Segmentos de fala em ordem temporal; vazio se só houver silêncio.
     */
    virtual std::vector<SegmentoFala> segmentosFala(const std::vector<float>& amostras) {
        constexpr std::size_t kSampleRate = 16000;
        constexpr std::size_t kFrame = (kSampleRate * 30) / 1000; // 480 amostras = 30 ms @16k
        std::vector<SegmentoFala> segmentos;
        if (kFrame == 0 || amostras.size() < kFrame)
            return segmentos;

        bool emVoz = false;
        int64_t inicioMs = 0;
        for (std::size_t i = 0; i + kFrame <= amostras.size(); i += kFrame) {
            const std::vector<float> janela(amostras.begin() + static_cast<std::ptrdiff_t>(i),
                                            amostras.begin() +
                                                static_cast<std::ptrdiff_t>(i + kFrame));
            const bool voz = detectarVoz(janela);
            const auto tempoMs = static_cast<int64_t>(i) * 1000 / static_cast<int64_t>(kSampleRate);
            if (voz && !emVoz) {
                emVoz = true;
                inicioMs = tempoMs;
            } else if (!voz && emVoz) {
                emVoz = false;
                segmentos.push_back({inicioMs, tempoMs});
            }
        }
        if (emVoz) {
            const auto fimMs =
                static_cast<int64_t>(amostras.size()) * 1000 / static_cast<int64_t>(kSampleRate);
            segmentos.push_back({inicioMs, fimMs});
        }
        return segmentos;
    }
};
