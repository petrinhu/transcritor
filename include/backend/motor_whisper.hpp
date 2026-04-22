#ifndef MOTOR_WHISPER_HPP
#define MOTOR_WHISPER_HPP

#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IWhisperPool.hpp"
#include <vector>
#include <memory>
#include <optional>

/**
 * @brief Adapter: implementação concreta de IMotorTranscricao via whisper.cpp
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT usando whisper.cpp
 * Depende de: IMotorTranscricao (port definido em Foundation)
 */
class MotorWhisper : public IMotorTranscricao {
public:
    MotorWhisper();
    // Construtor de injeção para testes: pool pré-criado, carregarModelo() valida path.
    explicit MotorWhisper(IWhisperPool* pool_injetado);
    ~MotorWhisper() override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>& amostras,
        const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    // Métodos extras do adapter (não expostos pela interface)
    void descarregarModelo();
    std::optional<QString> transcreverArquivo(
        const QString& caminhoArquivo,
        const QString& idioma = "pt");
    std::vector<std::pair<int64_t, QString>> obterSegmentos() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // MOTOR_WHISPER_HPP
