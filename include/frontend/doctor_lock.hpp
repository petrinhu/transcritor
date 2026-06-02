#pragma once

#include <QDialog>
#include <vector>

class QPushButton;
class QProgressBar;
class QLabel;
class QLineEdit;
class IAudioCaptura;
class IMotorDiarizacao;
class IFoundation;  // ID-189: fonte da verdade sobre sessão ativa (estaAtiva())

/**
 * @class DoctorLock
 * @brief Widget para calibração de voz e bloqueio de identidade do médico.
 * 
 * Camada: Frontend
 * Responsabilidade: Capturar amostra de voz do médico para calibrar 
 * o VAD e registrar o embedding inicial (DoctorLock).
 */
class DoctorLock : public QDialog {
    Q_OBJECT

public:
    explicit DoctorLock(IMotorDiarizacao* motorDiarizacao,
                        IAudioCaptura*    capturador   = nullptr,
                        IFoundation*      foundation   = nullptr,
                        QWidget*          parent       = nullptr);
    ~DoctorLock() override;

signals:
    /**
     * @brief Emitido quando a calibração termina
     * @param threshold Sugestão de threshold para o VAD
     * @param embedding Amostra de voz (para diarização futura)
     */
    void calibracaoConcluida(float threshold, const std::vector<float>& embedding);

    /**
     * @brief Emitido quando a calibração NÃO pode iniciar (ID-189).
     *
     * Causa típica: há uma sessão de gravação em andamento (Foundation::estaAtiva())
     * usando o mesmo capturador — calibrar agora pararia a gravação da consulta.
     * @param motivo Mensagem sem PII, pronta para exibir ao médico.
     */
    void calibracaoIndisponivel(const QString& motivo);

private slots:
    // Retorna true se a calibração iniciou; false se foi recusada (sessão ativa /
    // capturador ocupado / microfone indisponível). Slot invocável via metaobject.
    bool iniciarCalibracao();
    void processarAudio(const std::vector<int16_t>& amostras);
    void finalizar();

private:
    void setupUi();

    QPushButton* btnIniciar_ = nullptr;
    QProgressBar* progresso_ = nullptr;
    QLabel* labelInstrucoes_ = nullptr;
    QLineEdit* nomeInput_ = nullptr;

    IAudioCaptura*    capturador_      = nullptr;
    IMotorDiarizacao* motorDiarizacao_ = nullptr;
    IFoundation*      foundation_      = nullptr;  // ID-189: raw não-owning (composition root)
    std::vector<float> bufferAudio_;
    int segundosRestantes_ = 5;
    float somaRMS_ = 0;
    int contagemFrames_ = 0;
    // ID-189: o capturador é compartilhado com a Foundation. Sem este guard, o slot
    // processarAudio() (ligado a amostrasProntas) acumularia áudio da CONSULTA no
    // bufferAudio_ mesmo sem calibração ativa — vazamento de PII (LGPD). Só consome
    // amostras entre um iniciarCalibracao() bem-sucedido e o finalizar().
    bool calibrando_ = false;
};
