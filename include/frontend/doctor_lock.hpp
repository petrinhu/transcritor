#pragma once

#include <QDialog>
#include <vector>

class QPushButton;
class QProgressBar;
class QLabel;
class QLineEdit;
class IAudioCaptura;
class IMotorDiarizacao;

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
                        QWidget*          parent       = nullptr);
    ~DoctorLock() override;

signals:
    /**
     * @brief Emitido quando a calibração termina
     * @param threshold Sugestão de threshold para o VAD
     * @param embedding Amostra de voz (para diarização futura)
     */
    void calibracaoConcluida(float threshold, const std::vector<float>& embedding);

private slots:
    void iniciarCalibracao();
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
    std::vector<float> bufferAudio_;
    int segundosRestantes_ = 5;
    float somaRMS_ = 0;
    int contagemFrames_ = 0;
};
