#pragma once

#include "foundation/IAudioFrame.hpp" // ID-13 (ADR-0004): quadro de áudio
#include <QString>
#include <optional>

/**
 * @brief Port: contrato de transcrição de voz (STT).
 *
 * Camada: Foundation (porta de entrada para Backend STT)
 * Implementado por: MotorWhisper
 * ISP: ≤5 métodos de responsabilidade única (transcrição).
 */
class IMotorTranscricao {
public:
    virtual ~IMotorTranscricao() = default;

    /** Tipo de resultado compartilhado entre interface e implementações. */
    struct ResultadoTranscricao {
        QString texto;
        float confianca = 0.0f; // 0.0 a 1.0
    };

    virtual bool carregarModelo(const QString& caminho) = 0;
    virtual bool modeloCarregado() const = 0;
    // ID-13 (ADR-0004): consome o quadro por move — o pcm (SecureVec) é zerado ao
    // fim da chamada (RAII), inclusive em exceção; o move evita cópia do PCM.
    virtual std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                            const QString& idioma = "pt") = 0;
    virtual void definirPromptInicial(const QString& prompt) = 0;
    virtual QString backendAtivo() const = 0;

    /**
     * @brief Fixa a preferência de dispositivo de inferência (GPU vs CPU).
     *
     * Generaliza o toggle "Usar na CPU" (ID-305/306) para qualquer engine STT.
     * `forcarCpu=true` instrui o engine a NÃO usar a GPU na próxima carga de
     * modelo (ex.: provider="cpu" no sherpa-onnx, use_gpu=false no whisper.cpp).
     *
     * Default no-op (virtual NÃO-puro): engines que não distinguem dispositivo
     * (ou que tratam o toggle por outro caminho, como MotorWhisper::forcarCpu)
     * ignoram a chamada sem precisar implementá-la. Aplicar ANTES de
     * carregarModelo() — engines que já criaram contexto podem ignorar.
     *
     * @param forcarCpu true = forçar CPU; false = permitir GPU (default do engine).
     */
    virtual void definirPreferenciaDispositivo(bool forcarCpu) { (void) forcarCpu; }

    /**
     * @brief Libera o modelo carregado e os recursos de inferência associados.
     *
     * Generaliza MotorWhisper::descarregarModelo() (pool de contextos whisper.cpp)
     * para qualquer engine STT. Default no-op (virtual NÃO-puro, mesmo padrão de
     * definirPreferenciaDispositivo): engines sem esse ciclo de vida explícito
     * (ou que descarregam via destrutor) ignoram a chamada sem precisar implementá-la.
     */
    virtual void descarregarModelo() {}
};
