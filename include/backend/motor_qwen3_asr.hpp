#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <QString>
#include <memory>
#include <optional>

/**
 * @brief Adapter: IMotorTranscricao via Qwen3-ASR-1.7B (ONNX Runtime, W6 ID-134).
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT multilíngue com Qwen3-ASR-1.7B
 *   exportado para ONNX, 100% offline (C++ puro, sem Python/transformers).
 *
 * ℹ️ COBERTURA DE IDIOMA (decisão líder W6): Qwen3-ASR cobre 52 idiomas,
 *   INCLUINDO pt-BR (Apache 2.0). Ao contrário do Parakeet (sem modelo pt-BR
 *   oficial), Qwen3-ASR é um candidato VÁLIDO para pt-BR — o seletor de engine
 *   (HotSwap, ID-60/136) pode ofertá-lo para qualquer um dos 52 idiomas.
 *
 * ⚠️ CUSTO DE RECURSO: o modelo 1.7B requer VRAM ≥4GB para inferência em GPU.
 *   Em CPU o footprint de RAM é alto e a latência elevada — o seletor de engine
 *   deve checar DetectorGPU/recursos antes de ofertar Qwen3-ASR em hardware
 *   modesto (preferir Vosk/Whisper-small quando VRAM < 4GB).
 *
 * Compilação: requer -DWITH_QWEN3=ON no CMake (análogo a -DWITH_PARAKEET=ON /
 *   -DWITH_VOSK=ON). Sem a flag (default): modo stub gracioso —
 *   carregarModelo() retorna false, transcrever() retorna nullopt; o app NÃO
 *   bloqueia nem crasha (fallback para outro engine).
 *
 * Contrato de áudio: Qwen3-ASR consome features log-mel [1, 80, T] derivadas de
 *   PCM float32 mono 16 kHz — o mesmo front-end de features usado pelo pipeline
 *   ECAPA (ID-10) e pelo MotorParakeet. O IAudioFrame carrega float32 [-1,1]; a
 *   extração das features log-mel é feita internamente em transcrever().
 */
class MotorQwen3ASR : public IMotorTranscricao {
public:
    MotorQwen3ASR();
    ~MotorQwen3ASR() override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
