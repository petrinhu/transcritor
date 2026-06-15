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
};
