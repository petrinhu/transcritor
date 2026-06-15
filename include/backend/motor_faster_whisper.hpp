#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include <memory>
#include <optional>
#include <vector>

/**
 * @brief Adapter: IMotorTranscricao via CTranslate2 (faster-whisper).
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT com CTranslate2 + mel spectrogram (pocketfft).
 * Depende de: IMotorTranscricao (Foundation port).
 *
 * Compilação: requer -DWITH_FASTER_WHISPER=ON no CMake.
 * Sem a flag, transcrever() retorna nullopt; restante funciona normalmente.
 */
class MotorFasterWhisper : public IMotorTranscricao {
public:
    MotorFasterWhisper();
    ~MotorFasterWhisper() override;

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
