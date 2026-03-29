#include "backend/motor_diarizacao.hpp"
#include <QDebug>
#include <cmath>

/**
 * @file motor_diarizacao.cpp
 * @brief Implementação do motor de diarização
 * 
 * Camada: Backend
 * Responsabilidade: Identificação de falantes via embeddings
 */

struct MotorDiarizacao::Impl {
    std::vector<float> embeddingMedico;
    std::vector<std::vector<float>> embeddingsPacientes;
    std::vector<QString> nomesPacientes;
    bool inicializado;
};

MotorDiarizacao::MotorDiarizacao() 
    : pimpl_(std::make_unique<Impl>()) 
{
    pimpl_->inicializado = false;
}

MotorDiarizacao::~MotorDiarizacao() = default;

bool MotorDiarizacao::inicializar() {
    qDebug() << "MotorDiarizacao: Inicializando...";
    
    // TODO: Carregar modelo de embeddings (ONNX)
    pimpl_->inicializado = true;
    
    return true;
}

std::vector<float> MotorDiarizacao::extrairEmbedding(
    const std::vector<float>& amostras
) {
    if (!pimpl_->inicializado) {
        qWarning() << "MotorDiarizacao: Não inicializado";
        return {};
    }

    // TODO: Implementar extração de embeddings com ONNX
    // Retorna embedding dummy para skeleton
    return std::vector<float>(256, 0.5f);
}

float MotorDiarizacao::compararEmbeddings(
    const std::vector<float>& emb1,
    const std::vector<float>& emb2
) {
    if (emb1.size() != emb2.size() || emb1.empty()) {
        return 0.0f;
    }

    // Similaridade de cosseno
    float produto = 0.0f;
    float norma1 = 0.0f;
    float norma2 = 0.0f;

    for (size_t i = 0; i < emb1.size(); ++i) {
        produto += emb1[i] * emb2[i];
        norma1 += emb1[i] * emb1[i];
        norma2 += emb2[i] * emb2[i];
    }

    if (norma1 == 0.0f || norma2 == 0.0f) {
        return 0.0f;
    }

    return produto / (std::sqrt(norma1) * std::sqrt(norma2));
}

void MotorDiarizacao::registrarMedico(const std::vector<float>& embedding) {
    pimpl_->embeddingMedico = embedding;
    qDebug() << "MotorDiarizacao: Médico registrado";
}

QString MotorDiarizacao::identificarFalante(
    const std::vector<float>& embedding
) {
    if (pimpl_->embeddingMedico.empty()) {
        return "desconhecido";
    }

    // Compara com médico
    float similaridadeMedico = compararEmbeddings(embedding, pimpl_->embeddingMedico);
    
    if (similaridadeMedico > 0.85f) {  // Threshold alto para médico
        return "médico";
    }

    // Compara com pacientes conhecidos
    for (size_t i = 0; i < pimpl_->embeddingsPacientes.size(); ++i) {
        float similaridade = compararEmbeddings(embedding, pimpl_->embeddingsPacientes[i]);
        
        if (similaridade > 0.75f) {  // Threshold para pacientes
            return pimpl_->nomesPacientes[i];
        }
    }

    // Novo paciente
    if (pimpl_->embeddingsPacientes.size() < 4) {
        QString novoNome = QString("pessoa%1").arg(pimpl_->embeddingsPacientes.size() + 1);
        
        pimpl_->embeddingsPacientes.push_back(embedding);
        pimpl_->nomesPacientes.push_back(novoNome);
        
        qDebug() << "MotorDiarizacao: Novo falante registrado:" << novoNome;
        
        return novoNome;
    }

    // Máximo de falantes atingido, retorna o mais próximo
    return "desconhecido";
}

void MotorDiarizacao::reset() {
    pimpl_->embeddingMedico.clear();
    pimpl_->embeddingsPacientes.clear();
    pimpl_->nomesPacientes.clear();
    qDebug() << "MotorDiarizacao: Resetado";
}
