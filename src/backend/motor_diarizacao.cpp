#include "backend/motor_diarizacao.hpp"
#include <QDebug>
#include <cmath>
#include <algorithm>
#include <numeric>

/**
 * @file motor_diarizacao.cpp
 * @brief Implementação do motor de diarização (Identificação de Falantes)
 * 
 * Camada: Backend
 * Responsabilidade: Extrair assinaturas vocais e agrupar por similaridade
 */

struct MotorDiarizacao::Impl {
    std::vector<float> embeddingMedico;
    struct FalanteConhecido {
        QString nome;
        std::vector<float> embedding;
        int frequencia;
    };
    std::vector<FalanteConhecido> falantes;
    bool inicializado = false;
    
    const float THRESHOLD_MEDICO = 0.88f;   // Exigência alta para o médico
    const float THRESHOLD_NOVO = 0.75f;     // Se menor que isso, criamos novo falante
};

MotorDiarizacao::MotorDiarizacao() 
    : pimpl_(std::make_unique<Impl>()) 
{
}

MotorDiarizacao::~MotorDiarizacao() = default;

bool MotorDiarizacao::inicializar() {
    qDebug() << "MotorDiarizacao: Inicializado (Heurística Espectral)";
    pimpl_->inicializado = true;
    return true;
}

std::vector<float> MotorDiarizacao::extrairEmbedding(const std::vector<float>& amostras) {
    if (!pimpl_->inicializado || amostras.empty()) return {};

    // Heurística de Características Vocais (Espectro Simplificado)
    // Extraímos 128 "características" baseadas na energia de sub-bandas
    const int numDimensoes = 128;
    std::vector<float> embedding(numDimensoes, 0.0f);
    
    size_t samplesPerBand = amostras.size() / numDimensoes;
    if (samplesPerBand == 0) return {};

    for (int i = 0; i < numDimensoes; ++i) {
        double soma = 0;
        size_t start = i * samplesPerBand;
        for (size_t j = 0; j < samplesPerBand && (start + j) < amostras.size(); ++j) {
            soma += std::abs(static_cast<double>(amostras[start + j]));
        }
        embedding[i] = static_cast<float>(soma / samplesPerBand);
    }

    // Normalização L2 (para Similaridade de Cosseno)
    float normaSq = 0;
    for (float v : embedding) normaSq += v * v;
    float norma = std::sqrt(normaSq);
    if (norma > 1e-6f) {
        for (float& v : embedding) v /= norma;
    }

    return embedding;
}

float MotorDiarizacao::compararEmbeddings(const std::vector<float>& emb1, const std::vector<float>& emb2) {
    if (emb1.size() != emb2.size() || emb1.empty()) return 0.0f;
    
    // Como os vetores estão normalizados L2, o produto escalar é a Similaridade de Cosseno
    float dot = 0;
    for (size_t i = 0; i < emb1.size(); ++i) {
        dot += emb1[i] * emb2[i];
    }
    return std::clamp(dot, -1.0f, 1.0f);
}

void MotorDiarizacao::registrarMedico(const std::vector<float>& embedding) {
    pimpl_->embeddingMedico = embedding;
    qDebug() << "MotorDiarizacao: Assinatura do médico registrada (DoctorLock)";
}

QString MotorDiarizacao::identificarFalante(const std::vector<float>& embedding) {
    if (embedding.empty()) return "Desconhecido";

    // 1. Verificar contra o Médico (Prioridade Total)
    if (!pimpl_->embeddingMedico.empty()) {
        float sim = compararEmbeddings(embedding, pimpl_->embeddingMedico);
        if (sim > pimpl_->THRESHOLD_MEDICO) return "MÉDICO";
    }

    // 2. Verificar contra falantes já detectados nesta sessão
    float melhorSim = -1.0f;
    int melhorIdx = -1;

    for (int i = 0; i < static_cast<int>(pimpl_->falantes.size()); ++i) {
        float sim = compararEmbeddings(embedding, pimpl_->falantes[i].embedding);
        if (sim > melhorSim) {
            melhorSim = sim;
            melhorIdx = i;
        }
    }

    if (melhorIdx != -1 && melhorSim > pimpl_->THRESHOLD_NOVO) {
        // Atualiza levemente o embedding do falante para se adaptar a mudanças de tom/posição
        for (size_t j = 0; j < embedding.size(); ++j) {
            pimpl_->falantes[melhorIdx].embedding[j] = 
                (pimpl_->falantes[melhorIdx].embedding[j] * 0.95f) + (embedding[j] * 0.05f);
        }
        return pimpl_->falantes[melhorIdx].nome;
    }

    // 3. Novo falante detectado
    QString novoNome = QString("PACIENTE %1").arg(pimpl_->falantes.size() + 1);
    pimpl_->falantes.push_back({novoNome, embedding, 1});
    qDebug() << "MotorDiarizacao: Novo timbre detectado ->" << novoNome;
    
    return novoNome;
}

void MotorDiarizacao::reset() {
    pimpl_->falantes.clear();
}
