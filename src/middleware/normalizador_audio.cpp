#include "middleware/normalizador_audio.hpp"
#include <QDebug>
#include <algorithm>
#include <cmath>

namespace {
const float GANHO_MAXIMO = 15.0f; // Máximo de ~23dB de amplificação
const float SUAVIZACAO = 0.05f;   // Fator de suavização do ganho (0.0 a 1.0)
} // namespace

struct NormalizadorAudio::Impl {
    float ganhoAtual = 1.0f;
    float alvoLinear = 0.158f; // -16dB padrão
};

NormalizadorAudio::NormalizadorAudio(float alvoDb)
    : alvoDb_(alvoDb), pimpl_(std::make_unique<Impl>()) {
    setAlvoDb(alvoDb);
}

NormalizadorAudio::~NormalizadorAudio() = default;

void NormalizadorAudio::normalizar(std::vector<float>& dados) {
    if (dados.empty())
        return;

    float rms = getRmsAtual(dados);

    // Se o sinal for muito baixo (silêncio), não tentamos normalizar
    // para evitar amplificar ruído de fundo.
    if (rms < 0.001f) {
        // Reduz ganho lentamente para o padrão durante o silêncio
        pimpl_->ganhoAtual = (pimpl_->ganhoAtual * (1.0f - SUAVIZACAO)) + (1.0f * SUAVIZACAO);
    } else {
        float fatorAlvo = pimpl_->alvoLinear / rms;
        fatorAlvo = std::clamp(fatorAlvo, 0.1f, GANHO_MAXIMO);

        // Aplica suavização (Interpolação linear do ganho)
        pimpl_->ganhoAtual = (pimpl_->ganhoAtual * (1.0f - SUAVIZACAO)) + (fatorAlvo * SUAVIZACAO);
    }

    // Aplica o ganho e limita (clipping protection)
    for (auto& s : dados) {
        s = std::clamp(s * pimpl_->ganhoAtual, -1.0f, 1.0f);
    }
}

void NormalizadorAudio::setAlvoDb(float db) {
    alvoDb_ = db;
    pimpl_->alvoLinear = std::pow(10.0f, alvoDb_ / 20.0f);
}

float NormalizadorAudio::getRmsAtual(const std::vector<float>& dados) const {
    if (dados.empty())
        return 0.0f;
    double soma = 0.0;
    for (float s : dados) {
        soma += static_cast<double>(s * s);
    }
    return std::sqrt(static_cast<float>(soma / static_cast<double>(dados.size())));
}

float NormalizadorAudio::calcularFatorGanho(float rmsAtual) const {
    if (rmsAtual < 1e-6f)
        return 1.0f;
    return std::clamp(pimpl_->alvoLinear / rmsAtual, 0.1f, GANHO_MAXIMO);
}
