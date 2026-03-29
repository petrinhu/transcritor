#include "backend/motor_whisper.hpp"
#include <QDebug>

/**
 * @file motor_whisper.cpp
 * @brief Implementação do motor de transcrição Whisper
 * 
 * Camada: Backend
 * Responsabilidade: Inferência STT usando whisper.cpp
 */

// Estrutura interna (pimpl pattern)
struct MotorWhisper::Impl {
    whisper_context* ctx = nullptr;
    std::vector<std::pair<int64_t, QString>> segmentos;
    QString backend;
};

MotorWhisper::MotorWhisper() : pimpl_(std::make_unique<Impl>()) {
    pimpl_->backend = "CPU";  // Default
}

MotorWhisper::~MotorWhisper() {
    descarregarModelo();
}

bool MotorWhisper::carregarModelo(const QString& caminhoModelo) {
    descarregarModelo();

    // TODO: Implementar carregamento usando whisper.cpp
    // whisper_init_from_file(caminhoModelo.toStdString().c_str())
    
    qDebug() << "MotorWhisper: Carregando modelo de" << caminhoModelo;
    
    // Simulação para skeleton - implementar depois
    pimpl_->ctx = nullptr;  // whisper_init_from_file(...);
    
    if (!pimpl_->ctx) {
        qCritical() << "MotorWhisper: Falha ao carregar modelo";
        return false;
    }

    // Detectar backend
#ifdef HAS_CUDA
    pimpl_->backend = "CUDA";
#elif HAS_VULKAN
    pimpl_->backend = "Vulkan";
#endif

    qDebug() << "MotorWhisper: Modelo carregado, backend:" << pimpl_->backend;
    return true;
}

void MotorWhisper::descarregarModelo() {
    if (pimpl_->ctx) {
        // whisper_free(pimpl_->ctx);
        pimpl_->ctx = nullptr;
    }
    pimpl_->segmentos.clear();
}

bool MotorWhisper::modeloCarregado() const {
    return pimpl_->ctx != nullptr;
}

std::optional<QString> MotorWhisper::transcrever(
    const std::vector<float>& amostras,
    const QString& idioma
) {
    if (!modeloCarregado()) {
        qWarning() << "MotorWhisper: Nenhum modelo carregado";
        return std::nullopt;
    }

    qDebug() << "MotorWhisper: Transcrevendo" << amostras.size() << "amostras";

    // TODO: Implementar inferência
    // whisper_full(params, amostras.data(), amostras.size())
    
    // Simulação para skeleton
    QString textoSimulado = "[Transcrição em implementação]";
    
    pimpl_->segmentos.clear();
    pimpl_->segmentos.emplace_back(0, textoSimulado);
    
    return textoSimulado;
}

std::optional<QString> MotorWhisper::transcreverArquivo(
    const QString& caminhoArquivo,
    const QString& idioma
) {
    qDebug() << "MotorWhisper: Transcrevendo arquivo" << caminhoArquivo;
    
    // TODO: Carregar arquivo WAV/MP3 e transcrever
    return transcrever({}, idioma);
}

std::vector<std::pair<int64_t, QString>> MotorWhisper::obterSegmentos() const {
    return pimpl_->segmentos;
}

QString MotorWhisper::backendAtivo() const {
    return pimpl_->backend;
}
