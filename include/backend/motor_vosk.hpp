#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <QString>
#include <memory>
#include <optional>

/**
 * @brief Adapter: IMotorTranscricao via Vosk (libvosk, Kaldi-based, W6 ID-132).
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT leve com Vosk (CPU ≤500MB RAM), pt-BR
 *   oficial, 100% offline. Ideal para hardware mínimo onde whisper.cpp é pesado.
 * Depende de: IMotorTranscricao (Foundation port).
 *
 * Compilação: requer -DWITH_VOSK=ON no CMake (análogo a -DWITH_FASTER_WHISPER=ON).
 * Sem a flag (default): modo stub gracioso — carregarModelo() retorna false,
 *   transcrever() retorna nullopt; o app NÃO bloqueia nem crasha (fallback).
 *
 * Contrato de áudio: Vosk consome PCM int16 mono 16 kHz. O IAudioFrame carrega
 *   float32 [-1,1]; a conversão int16 é feita internamente em transcrever().
 */
class MotorVosk : public IMotorTranscricao {
public:
    MotorVosk();
    ~MotorVosk() override;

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
