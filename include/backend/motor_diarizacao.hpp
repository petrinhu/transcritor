#pragma once

#include "foundation/IMotorDiarizacao.hpp"
#include <vector>
#include <memory>

/**
 * @brief Adapter LEGADO: identificação de falantes via ECAPA-TDNN/ONNX cru.
 *
 * Camada: Backend
 * Responsabilidade única: identificação de falantes por embeddings de voz
 * Depende de: IMotorDiarizacao (port definido em Foundation)
 *
 * @deprecated ID-288/F5 — caminho "ecapa" legado. É estruturalmente inadequado
 * (alimenta o ONNX com waveform cru + tensores hardcoded, sem o front-end fbank/CMN
 * nem segmentação). Substituído por MotorDiarizacaoPyannoteCpp (motor "pyannote",
 * agora o DEFAULT — vide migração no AppBootstrap). Mantido apenas para
 * compatibilidade de QSettings legados e dos testes unitários existentes; não deve
 * ser selecionado em produção nem em código novo.
 */
class [[deprecated("caminho ecapa legado — use pyannote (MotorDiarizacaoPyannoteCpp), ID-288/F5")]]
MotorDiarizacao : public IMotorDiarizacao {
public:
    MotorDiarizacao();
    ~MotorDiarizacao() override;

    // IMotorDiarizacao
    bool inicializar() override;
    std::vector<float> extrairEmbedding(const IAudioFrame& frame) override;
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
