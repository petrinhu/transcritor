#pragma once

#include "foundation/IAudioFrame.hpp" // ID-13 (ADR-0004): quadro de áudio
#include <QString>
#include <vector>

/**
 * @brief Port: contrato de diarização de falantes.
 *
 * Camada: Foundation (porta de entrada para Backend Diarização)
 * Implementado por: MotorDiarizacaoPyannoteCpp (ID-302 removeu o motor legado)
 * ISP: ≤5 métodos de responsabilidade única (identificação de falantes).
 */
class IMotorDiarizacao {
public:
    virtual ~IMotorDiarizacao() = default;

    virtual bool inicializar() = 0;
    // ID-13 (ADR-0004): lê o quadro por referência const (não retém o áudio); o
    // retorno é o vetor de características (embedding), não-PII.
    virtual std::vector<float> extrairEmbedding(const IAudioFrame& frame) = 0;
    virtual float compararEmbeddings(const std::vector<float>& emb1,
                                     const std::vector<float>& emb2) = 0;
    virtual void registrarMedico(const std::vector<float>& embedding) = 0;
    virtual QString identificarFalante(const std::vector<float>& embedding) = 0;
};
