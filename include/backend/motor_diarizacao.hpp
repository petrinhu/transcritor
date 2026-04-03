#ifndef MOTOR_DIARIZACAO_HPP
#define MOTOR_DIARIZACAO_HPP

#include "foundation/IMotorDiarizacao.hpp"
#include <vector>
#include <memory>

/**
 * @brief Adapter: implementação concreta de IMotorDiarizacao via ECAPA-TDNN/ONNX
 *
 * Camada: Backend
 * Responsabilidade única: identificação de falantes por embeddings de voz
 * Depende de: IMotorDiarizacao (port definido em Foundation)
 */
class MotorDiarizacao : public IMotorDiarizacao {
public:
    MotorDiarizacao();
    ~MotorDiarizacao() override;

    // IMotorDiarizacao
    bool inicializar() override;
    std::vector<float> extrairEmbedding(const std::vector<float>& amostras) override;
    float compararEmbeddings(
        const std::vector<float>& emb1,
        const std::vector<float>& emb2) override;
    void registrarMedico(const std::vector<float>& embedding) override;
    QString identificarFalante(const std::vector<float>& embedding) override;

    // Método extra do adapter
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // MOTOR_DIARIZACAO_HPP
