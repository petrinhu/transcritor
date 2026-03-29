#include "middleware/normalizador_audio.hpp"
#include <cmath>
#include <algorithm>

NormalizadorAudio::NormalizadorAudio(float alvoDb) : alvoDb_(alvoDb) {}

void NormalizadorAudio::normalizar(std::vector<float>& dados) {
    if (dados.empty()) return;
    
    float rms = getRmsAtual(dados);
    if (rms < 1e-6f) return;  // Sinal mudo
    
    float fator = calcularFatorGanho(rms);
    for (auto& ammo : dados) {
        ammo = std::clamp(ammo * fator, -1.0f, 1.0f);
    }
}

void NormalizadorAudio::setAlvoDb(float db) {
    alvoDb_ = db;
}

float NormalizadorAudio::getRmsAtual(const std::vector<float>& dados) const {
    if (dados.empty()) return 0.0f;
    
    float soma = 0.0f;
    for (float ammo : dados) {
        soma += ammo * ammo;
    }
    return std::sqrt(soma / static_cast<float>(dados.size()));
}

float NormalizadorAudio::calcularFatorGanho(float rmsAtual) const {
    // Converter dB para linear: fator = 10^(dB/20)
    float alvoLinear = std::pow(10.0f, alvoDb_ / 20.0f);
    return alvoLinear / rmsAtual;
}
