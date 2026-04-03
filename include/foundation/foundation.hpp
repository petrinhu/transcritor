#ifndef FOUNDATION_HPP
#define FOUNDATION_HPP

#include <QObject>
#include <memory>
#include <vector>
#include <QString>

// Forward declarations para manter o header limpo
class MotorWhisper;
class MotorDiarizacao;
class CapturadorAudio;
class ProcessadorVAD;
class SupressorRuido;
class ProcessadorComandos;
class SanitizadorMedico;
class AnonimizadorLGPD;
class DetectorGPU;

/**
 * @class Foundation
 * @brief Fachada principal que encapsula todo o "Processo de Fundação" do app.
 * 
 * Responsável por: Áudio, IA (Transcrição/Diarização), Segurança e Processamento.
 * Camada: Fundação (Core)
 */
class Foundation : public QObject {
    Q_OBJECT

public:
    explicit Foundation(QObject* parent = nullptr);
    ~Foundation() override;

    // Controle de Fluxo
    bool inicializar();
    bool iniciarSessao();
    void pararSessao();
    bool estaAtiva() const;

    // Acessores de Motores (para conexão de sinais)
    CapturadorAudio* capturador() const;
    ProcessadorComandos* comandos() const;
    MotorWhisper* motor() const;
    
    // Status e Telemetria
    QString infoHardware() const;

private slots:
    void processarAudio(const std::vector<int16_t>& amostras);

signals:
    void novaTranscricao(const QString& texto, float confianca);
    void falanteAtivoAlterado(const QString& nome);
    void ajudaSolicitada();
    void statusAlterado(const QString& status);
    void erroOcorrido(const QString& mensagem);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // FOUNDATION_HPP
