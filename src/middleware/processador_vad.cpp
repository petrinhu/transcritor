#include "middleware/processador_vad.hpp"
#include <QDebug>

/**
 * @file processador_vad.cpp
 * @brief Implementação do detector de voz (VAD)
 * 
 * Camada: Middleware
 * Responsabilidade: Detectar quando há voz vs silêncio
 */

struct ProcessadorVAD::Impl {
    int sampleRate;
    float threshold;
    bool inicializado;
};

ProcessadorVAD::ProcessadorVAD() 
    : pimpl_(std::make_unique<Impl>()) 
{
    pimpl_->inicializado = false;
    pimpl_->threshold = 0.5f;
}

ProcessadorVAD::~ProcessadorVAD() = default;

bool ProcessadorVAD::inicializar(int sampleRate) {
    qDebug() << "ProcessadorVAD: Inicializando com sample rate" << sampleRate;
    
    pimpl_->sampleRate = sampleRate;
    pimpl_->inicializado = true;
    
    // TODO: Inicializar WebRTC VAD ou Silero VAD
    
    return true;
}

bool ProcessadorVAD::detectarVoz(const std::vector<float>& amostras) {
    if (!pimpl_->inicializado || amostras.empty()) {
        return false;
    }

    // TODO: Implementar detecção real com WebRTC/Silero
    // Skeleton: detecção simples por energia RMS
    
    float energia = 0.0f;
    for (const auto& amostra : amostras) {
        energia += amostra * amostra;
    }
    energia = std::sqrt(energia / amostras.size());
    
    return energia > pimpl_->threshold;
}

std::vector<std::pair<int64_t, int64_t>> ProcessadorVAD::extrairSegmentosVoz(
    const std::vector<float>& amostras
) {
    // TODO: Implementar extração de segmentos
    // Retorna skeleton vazio
    return {};
}

void ProcessadorVAD::setSensibilidade(float threshold) {
    pimpl_->threshold = std::clamp(threshold, 0.0f, 1.0f);
    qDebug() << "ProcessadorVAD: Sensibilidade ajustada para" << pimpl_->threshold;
}
