#include "middleware/processador_vad.hpp"
#include <QDebug>
#include <algorithm>
#include <cmath>

// ID-311: logging diagnóstico atrás de TRANSCRITOR_DEBUG_AUDIO. Prova se o VAD está
// descartando o áudio por nível baixo (rms vs limiar dinâmico).
namespace {
bool debugAudioAtivo() {
    static const bool ativo = qEnvironmentVariableIsSet("TRANSCRITOR_DEBUG_AUDIO");
    return ativo;
}
} // namespace

/**
 * @file processador_vad.cpp
 * @brief Implementação do detector de voz (VAD) via Energia RMS e Hysteresis
 *
 * Camada: Middleware
 * Responsabilidade: Detectar presença de fala vs silêncio médico
 */

struct ProcessadorVAD::Impl {
    int sampleRate = 16000;
    float threshold = 0.05f;   // Sensibilidade base (ajustável)
    float ruido_fundo = 0.01f; // Estimativa dinâmica do silêncio
    bool inicializado = false;

    // Máquina de Estados
    bool estadoVoz = false;
    int64_t hangoverFrames = 0;      // Contador para manter voz ativa após queda de sinal
    const int64_t MAX_HANGOVER = 15; // Aproximadamente 300ms-500ms de tolerância
};

ProcessadorVAD::ProcessadorVAD() : pimpl_(std::make_unique<Impl>()) {}

ProcessadorVAD::~ProcessadorVAD() = default;

bool ProcessadorVAD::inicializar(int sampleRate) {
    qDebug() << "ProcessadorVAD: Inicializado em" << sampleRate << "Hz";
    pimpl_->sampleRate = sampleRate;
    pimpl_->inicializado = true;
    pimpl_->estadoVoz = false;
    pimpl_->ruido_fundo = 0.01f;
    return true;
}

bool ProcessadorVAD::detectarVoz(const std::vector<float>& amostras) {
    if (!pimpl_->inicializado || amostras.empty())
        return false;

    // 1. Calcular Energia RMS do frame atual
    double somaQuadrados = 0.0;
    for (float s : amostras) {
        somaQuadrados += static_cast<double>(s * s);
    }
    float rms = std::sqrt(static_cast<float>(somaQuadrados / static_cast<double>(amostras.size())));

    // 2. Atualizar estimativa de ruído de fundo (lentamente)
    // Se o sinal for muito baixo, assumimos que é o ruído do ambiente
    if (rms < pimpl_->ruido_fundo) {
        pimpl_->ruido_fundo = rms;
    } else {
        pimpl_->ruido_fundo = (pimpl_->ruido_fundo * 0.99f) + (rms * 0.01f);
    }

    // 3. Critério de Detecção (Sinal deve estar acima do ruído + threshold)
    bool vozPresenteNoFrame = rms > (pimpl_->ruido_fundo + pimpl_->threshold);

    // 4. Lógica de Hangover (Hysteresis)
    if (vozPresenteNoFrame) {
        pimpl_->estadoVoz = true;
        pimpl_->hangoverFrames = pimpl_->MAX_HANGOVER;
    } else {
        if (pimpl_->hangoverFrames > 0) {
            pimpl_->hangoverFrames--;
        } else {
            pimpl_->estadoVoz = false;
        }
    }

    // ID-311: prova se o VAD descarta o áudio. Mostra o rms do bloco, o limiar
    // dinâmico (ruido_fundo+threshold), o nº de amostras e o veredito retornado.
    // Se rms < limiar consistentemente, o whisper NUNCA é chamado (causa do "não
    // transcreve"). Atenção: aqui `amostras` é o bloco INTEIRO de ~3s (não um frame
    // de 30ms), então o rms é a média sobre 3s — tende a ficar abaixo do limiar.
    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] VAD: amostras=" << amostras.size() << "rms=" << rms
                          << "ruido_fundo=" << pimpl_->ruido_fundo
                          << "limiar=" << (pimpl_->ruido_fundo + pimpl_->threshold)
                          << "vozNoFrame=" << vozPresenteNoFrame
                          << "=> retorno=" << pimpl_->estadoVoz;
    }

    return pimpl_->estadoVoz;
}

bool ProcessadorVAD::temVozNoBloco(const std::vector<float>& amostras) {
    if (!pimpl_->inicializado || amostras.empty())
        return false;

    // ID-311: gate fatiado. Fatia em janelas de 30 ms (sampleRate real) e abre se
    // QUALQUER janela tiver voz. Resolve o falso-negativo do gate de produção que
    // chamava detectarVoz sobre o bloco INTEIRO de ~3 s (RMS médio diluído pelas
    // pausas naturais da fala → gate fechava eternamente). A granularidade de 30 ms
    // é a mesma de extrairSegmentosVoz; cada janela evolui a máquina de estados
    // (ruido_fundo + hangover) frame a frame, como foi projetada.
    const size_t tamanhoJanela = (static_cast<size_t>(pimpl_->sampleRate) * 30) / 1000;
    if (tamanhoJanela == 0 || amostras.size() < tamanhoJanela)
        return detectarVoz(amostras);

    for (size_t i = 0; i + tamanhoJanela <= amostras.size(); i += tamanhoJanela) {
        const std::vector<float> janela(amostras.begin() + static_cast<std::ptrdiff_t>(i),
                                        amostras.begin() +
                                            static_cast<std::ptrdiff_t>(i + tamanhoJanela));
        if (detectarVoz(janela))
            return true;
    }
    return false;
}

std::vector<std::pair<int64_t, int64_t>>
ProcessadorVAD::extrairSegmentosVoz(const std::vector<float>& amostras) {
    // Para extração em lote, dividimos em janelas de 30ms
    const size_t tamanhoJanela = (pimpl_->sampleRate * 30) / 1000;
    std::vector<std::pair<int64_t, int64_t>> segmentos;

    bool emVoz = false;
    int64_t inicioMs = 0;

    for (size_t i = 0; i + tamanhoJanela <= amostras.size(); i += tamanhoJanela) {
        std::vector<float> janela(amostras.begin() + static_cast<std::ptrdiff_t>(i),
                                  amostras.begin() +
                                      static_cast<std::ptrdiff_t>(i + tamanhoJanela));
        bool vozDetectada = detectarVoz(janela);
        int64_t tempoAtualMs = (static_cast<int64_t>(i) * 1000) / pimpl_->sampleRate;

        if (vozDetectada && !emVoz) {
            emVoz = true;
            inicioMs = tempoAtualMs;
        } else if (!vozDetectada && emVoz) {
            emVoz = false;
            segmentos.emplace_back(inicioMs, tempoAtualMs);
        }
    }

    if (emVoz) {
        segmentos.emplace_back(inicioMs,
                               (static_cast<int64_t>(amostras.size()) * 1000) / pimpl_->sampleRate);
    }

    return segmentos;
}

void ProcessadorVAD::setSensibilidade(float threshold) {
    // Invertemos para que 1.0 seja mais sensível (detecta mais fácil)
    // threshold original vai de 0.01 (sensível) a 0.2 (exigente)
    pimpl_->threshold = 0.2f * (1.0f - std::clamp(threshold, 0.0f, 1.0f));
    qDebug() << "ProcessadorVAD: Sensibilidade ajustada. Interno:" << pimpl_->threshold;
}
