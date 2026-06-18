#include "middleware/processador_vad.hpp"
#include "foundation/audio_constants.hpp"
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
    int sampleRate = audio::kSampleRate;
    // ID-311: limiar HÍBRIDO robusto para hardware distribuível. O critério é
    //   rms > max(piso, ruido_fundo * FATOR)
    // - `piso` (absoluto) capta fala de mic fraco (medido ~0.02–0.04 no Alder Lake)
    //   e rejeita silêncio/ruído de fundo (medido ~0.0007). Default 0.008.
    // - `ruido_fundo * FATOR` (relativo) protege em ambientes mais ruidosos, onde o
    //   piso sozinho deixaria passar ruído elevado sustentado.
    // O limiar ABSOLUTO antigo (rms > ruido_fundo + 0.05) reprovava fala de mic
    // interno (pico < 0.05) → whisper nunca disparava (causa-raiz do ID-311).
    float piso = 0.008f;                 // Piso absoluto (slider de sensibilidade ajusta)
    static constexpr float FATOR = 3.5f; // Multiplicador do ruído de fundo estimado
    // ruido_fundo parte BAIXO (próximo do silêncio real de mic, ~0.001) para que o
    // piso absoluto domine já na primeira janela de fala — senão o termo relativo
    // (0.01*3.5=0.035) reprovaria fala fraca antes da estimativa convergir.
    float ruido_fundo = 0.001f; // Estimativa dinâmica do silêncio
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
    pimpl_->ruido_fundo = 0.001f; // ID-311: parte baixo (silêncio real de mic)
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

    // 3. Critério de Detecção HÍBRIDO (ID-311): rms > max(piso, ruido_fundo*FATOR).
    // O piso absoluto capta fala de mic fraco; o termo relativo rejeita ruído de
    // fundo elevado sustentado. Substitui o limiar absoluto alto antigo (ruido+0.05)
    // que reprovava fala de mic interno (pico < 0.05) → whisper nunca disparava.
    const float limiar = std::max(pimpl_->piso, pimpl_->ruido_fundo * Impl::FATOR);
    bool vozPresenteNoFrame = rms > limiar;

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
                          << "ruido_fundo=" << pimpl_->ruido_fundo << "piso=" << pimpl_->piso
                          << "limiar=" << limiar << "vozNoFrame=" << vozPresenteNoFrame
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

std::vector<SegmentoFala> ProcessadorVAD::segmentosFala(const std::vector<float>& amostras) {
    // ID-322: a porta entrega o tipo de domínio SegmentoFala; reaproveitamos a
    // detecção fatiada de extrairSegmentosVoz (sampleRate real) e só adaptamos o
    // par → struct nomeada. Uma única máquina de estados (sem duplicação).
    std::vector<SegmentoFala> segmentos;
    for (const auto& [inicio, fim] : extrairSegmentosVoz(amostras))
        segmentos.push_back({inicio, fim});
    return segmentos;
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

void ProcessadorVAD::setSensibilidade(float sensibilidade) {
    // ID-311: o slider ajusta o PISO ABSOLUTO do limiar híbrido. 1.0 = mais
    // sensível (piso baixo, detecta fala fraca); 0.0 = mais exigente (piso alto,
    // só fala forte). Mapeia linearmente [0,1] → piso [0.2 .. 0.002]; o default
    // (sem chamar este setter) é 0.008, calibrado para mic interno distribuível.
    constexpr float kPisoExigente = 0.2f;   // slider 0.0 → rejeita até sinal 0.1
    constexpr float kPisoSensivel = 0.002f; // slider 1.0 → capta fala muito fraca
    const float s = std::clamp(sensibilidade, 0.0f, 1.0f);
    pimpl_->piso = kPisoExigente + s * (kPisoSensivel - kPisoExigente);
    qDebug() << "ProcessadorVAD: Sensibilidade ajustada. Piso:" << pimpl_->piso;
}
