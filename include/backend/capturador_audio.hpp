#ifndef CAPTURADOR_AUDIO_HPP
#define CAPTURADOR_AUDIO_HPP

#include <QObject>
#include <QAudioDevice>
#include <QMediaDevices>
#include <QAudioSource>
#include <QIODevice>
#include <QTimer>
#include <QByteArray>
#include <atomic>
#include <memory>
#include <optional>

/**
 * @class CapturadorAudio
 * @brief Captura de áudio do microfone usando Qt6 Multimedia
 * 
 * Camada: Backend
 * Responsabilidade: Capturar áudio do microfone em 16kHz mono Int16
 * e fornecer amostras para o middleware (VAD/Whisper).
 * 
 * Segue SRP - só sabe capturar áudio.
 * Segue DIP - depende de abstrações Qt, não de implementação concreta.
 */
class CapturadorAudio : public QObject {
    Q_OBJECT

public:
    /**
     * @brief Typedef para formato de áudio interno
     */
    using audio_data_t = std::vector<int16_t>;

    explicit CapturadorAudio(QObject* parent = nullptr);
    ~CapturadorAudio() override;

    // Non-copyable
    CapturadorAudio(const CapturadorAudio&) = delete;
    CapturadorAudio& operator=(const CapturadorAudio&) = delete;

    /**
     * @brief Inicia captura de áudio
     * @param dispositivo Nome do dispositivo (vazio = padrão)
     * @return true se sucesso
     */
    bool iniciar(const QString& dispositivo = QString());

    /**
     * @brief Para captura de áudio
     */
    void parar();

    /**
     * @brief Verifica se está capturando
     */
    [[nodiscard]] bool estaCapturando() const;

    /**
     * @brief Pausa captura temporariamente
     */
    void pausar();

    /**
     * @brief Retoma captura após pausa
     */
    void retomar();

    /**
     * @brief Limpa o buffer de entrada
     */
    void limpar();

    /**
     * @brief Lista dispositivos de entrada disponíveis
     * @return Lista de nomes de dispositivos
     */
    [[nodiscard]] static QStringList listaDispositivos();

    /**
     * @brief Retorna o nome do dispositivo em uso
     */
    [[nodiscard]] QString dispositivoAtual() const;

    /**
     * @brief Taxa de amostragem usada (16kHz)
     */
    static constexpr int taxaAmostragem() { return 16000; }

signals:
    /**
     * @brief Emitido quando amostras de áudio estão disponíveis
     * @param dados Dados de áudio (Int16, 16kHz, mono)
     */
    void amostrasProntas(const CapturadorAudio::audio_data_t& dados);

    /**
     * @brief Emitido quando a captura começa
     */
    void capturaIniciada();

    /**
     * @brief Emitido quando a captura para
     */
    void capturaParada();

    /**
     * @brief Emitido quando há erro
     * @param mensagem Descrição do erro
     */
    void erro(const QString& mensagem);

    /**
     * @brief Emitido quando dispositivo é desconectado
     */
    void dispositivoDesconectado();

private slots:
    void processarTimeout();

private:
    /**
     * @brief Inicializa o áudio com o dispositivo selecionado
     * @param nomeDispositivo Nome do dispositivo (vazio = padrão)
     * @throws std::runtime_error se dispositivo não suportado
     */
    void inicializarAudio(const QString& nomeDispositivo);

    /**
     * @brief Lê dados do dispositivo de áudio
     * @param buf Buffer para receber dados
     * @param maxSize Tamanho máximo a ler
     * @return Par (dados, eof)
     */
    std::pair<QByteArray, bool> lerAudio(char* buf, size_t maxSize);

    /**
     * @brief Verifica se o formato é suportado
     */
    static QAudioFormat formatoAudio();

    // Timer para polling do dispositivo
    QTimer timer_;
    
    // Dispositivo de áudio Qt (RAII)
    std::unique_ptr<QAudioSource> fonteAudio_;
    
    // Device de leitura (não owned, gerenciado pela fonteAudio_)
    QIODevice* dispositivoAudio_ = nullptr;
    
    // Buffer temporário para dados de áudio
    QByteArray bufferLeitura_;
    
    // Controle de estado
    std::atomic<bool> capturando_{false};
    std::atomic<bool> pausado_{false};
    std::atomic<bool> parado_{false};
    
    // Controle de início/fim de stream
    bool primeiroBloco_ = true;
    bool fimStream_ = false;
    
    // Device atual
    QAudioDevice dispositivoAtual_;
    
    // Para reconexão automática
    QTimer reconexaoTimer_;
};

#endif // CAPTURADOR_AUDIO_HPP
