#ifndef IMOTORDIARIZACAO_HPP
#define IMOTORDIARIZACAO_HPP

#include <QString>
#include <vector>

/**
 * @brief Port: contrato de diarização de falantes.
 *
 * Camada: Foundation (porta de entrada para Backend Diarização)
 * Implementado por: MotorDiarizacao
 * ISP: ≤5 métodos de responsabilidade única (identificação de falantes).
 */
class IMotorDiarizacao {
public:
    virtual ~IMotorDiarizacao() = default;

    virtual bool inicializar() = 0;
    virtual std::vector<float> extrairEmbedding(const std::vector<float>& amostras) = 0;
    virtual float compararEmbeddings(
        const std::vector<float>& emb1,
        const std::vector<float>& emb2) = 0;
    virtual void registrarMedico(const std::vector<float>& embedding) = 0;
    virtual QString identificarFalante(const std::vector<float>& embedding) = 0;
};

#endif // IMOTORDIARIZACAO_HPP
