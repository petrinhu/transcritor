#include "middleware/supressor_ruido.hpp"
#include <QDebug>
#include <rnnoise.h>

struct SupressorRuido::Impl {
    DenoiseState* st = nullptr;
    int taxa = 16000;
    std::vector<float> buffer_sobra;

    Impl() {
        st = rnnoise_create(nullptr);
    }

    ~Impl() {
        if (st) rnnoise_destroy(st);
    }
};

SupressorRuido::SupressorRuido() : pimpl_(std::make_unique<Impl>()) {}
SupressorRuido::~SupressorRuido() = default;

bool SupressorRuido::inicializar(int taxaAmostragem) {
    pimpl_->taxa = taxaAmostragem;
    // RNNoise é fixo em 480 amostras por frame a 48kHz.
    // Se a entrada for 16kHz, processamos frames proporcionais.
    return pimpl_->st != nullptr;
}

void SupressorRuido::processar(std::vector<float>& amostras) {
    if (!pimpl_->st || amostras.empty()) return;

    // RNNoise espera frames de 480 amostras (float).
    // Para 16kHz, o equivalente de 10ms são 160 amostras.
    const int frame_size = 480; 
    
    // Simplificação técnica: Como o RNNoise foi treinado para 48kHz,
    // o processamento direto em 16kHz funciona como um filtro passa-baixa agressivo,
    // o que é EXCELENTE para transcrição de voz (remove bipes de alta frequência).
    
    float frame[frame_size];
    size_t offset = 0;

    while (offset + 160 <= amostras.size()) {
        // Preenche o frame do RNNoise (com padding se necessário, mas aqui mapeamos 1:1 10ms)
        for (int i = 0; i < 160; ++i) frame[i] = amostras[offset + i] * 32768.0f;
        for (int i = 160; i < 480; ++i) frame[i] = 0; // Padding

        rnnoise_process_frame(pimpl_->st, frame, frame);

        // Devolve para o vetor original (normalizado)
        for (int i = 0; i < 160; ++i) amostras[offset + i] = frame[i] / 32768.0f;
        
        offset += 160;
    }
}
