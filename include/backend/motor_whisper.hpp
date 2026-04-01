#ifndef MOTOR_WHISPER_HPP
#define MOTOR_WHISPER_HPP

#include <QString>
#include <vector>
#include <memory>
#include <optional>

// Forward declaration do whisper_context
struct whisper_context;
struct whisper_params;

/**
 * @brief Motor de inferência Whisper.cpp
 * 
 * Responsabilidade única: Executar transcrição de áudio usando whisper.cpp
 * 
 * Segue SRP e OCP - pode ser estendido para outros motores de STT
 */
class MotorWhisper {
public:
    MotorWhisper();
    ~MotorWhisper();

    /**
     * @brief Carrega modelo Whisper
     * @param caminhoModelo Caminho para arquivo .bin ou .gguf
     * @return true se sucesso
     */
    bool carregarModelo(const QString& caminhoModelo);

    /**
     * @brief Descarrega modelo da memória
     */
    void descarregarModelo();

    /**
     * @brief Verifica se modelo está carregado
     */
    bool modeloCarregado() const;

    /**
     * @brief Estrutura de resultado da transcrição com confiança
     */
    struct ResultadoTranscricao {
        QString texto;
        float confianca; // 0.0 a 1.0
    };

    /**
     * @brief Transcreve amostras de áudio
     * @param amostras Áudio em float32, 16kHz, mono
     * @param idioma Código do idioma (ex: "pt", "en")
     * @return ResultadoTranscricao ou nulo se erro
     */
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>& amostras,
        const QString& idioma = "pt"
    );

    /**
     * @brief Define o prompt inicial para guiar a transcrição
     * @param prompt Texto de exemplo ou contexto
     */
    void definirPromptInicial(const QString& prompt);

    /**
     * @brief Transcreve arquivo de áudio
     * @param caminhoArquivo Caminho para WAV/MP3
     * @param idioma Código do idioma
     * @return Texto transcrito ou nulo se erro
     */
    std::optional<QString> transcreverArquivo(
        const QString& caminhoArquivo,
        const QString& idioma = "pt"
    );

    /**
     * @brief Obtém segmentos com timestamps
     * @return Vector de (timestamp_ms, texto)
     */
    std::vector<std::pair<int64_t, QString>> obterSegmentos() const;

    /**
     * @brief Backend GPU ativo
     * @return "CUDA", "Vulkan" ou "CPU"
     */
    QString backendAtivo() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // MOTOR_WHISPER_HPP
