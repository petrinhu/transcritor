#include "frontend/doctor_lock.hpp"
#include "backend/capturador_audio.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include <QVBoxLayout>
#include <QPushButton>
#include <QProgressBar>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QSettings>
#include <cmath>
#include <numeric>

DoctorLock::DoctorLock(IMotorDiarizacao* motorDiarizacao, QWidget* parent)
    : QDialog(parent), motorDiarizacao_(motorDiarizacao) {
    setupUi();
    capturador_ = std::make_unique<CapturadorAudio>(this);

    connect(capturador_.get(), &CapturadorAudio::amostrasProntas, this, &DoctorLock::processarAudio);
}

DoctorLock::~DoctorLock() = default;

void DoctorLock::setupUi() {
    setWindowTitle("DoctorLock - Calibração de Voz");
    setFixedSize(400, 240);

    auto* layout = new QVBoxLayout(this);

    auto* labelNome = new QLabel("Nome do médico:", this);
    nomeInput_ = new QLineEdit(this);
    nomeInput_->setObjectName("nomeInput");
    QSettings s;
    nomeInput_->setText(s.value("doctor/nome_medico", "MÉDICO").toString());

    labelInstrucoes_ = new QLabel("Fale naturalmente por 5 segundos para calibrar o sistema.", this);
    labelInstrucoes_->setWordWrap(true);
    labelInstrucoes_->setAlignment(Qt::AlignCenter);

    progresso_ = new QProgressBar(this);
    progresso_->setRange(0, 50); // 5000ms / 100ms
    progresso_->setValue(0);

    btnIniciar_ = new QPushButton("Iniciar Calibração", this);

    layout->addWidget(labelNome);
    layout->addWidget(nomeInput_);
    layout->addWidget(labelInstrucoes_);
    layout->addWidget(progresso_);
    layout->addWidget(btnIniciar_);

    connect(btnIniciar_, &QPushButton::clicked, this, &DoctorLock::iniciarCalibracao);
}

void DoctorLock::iniciarCalibracao() {
    btnIniciar_->setEnabled(false);
    bufferAudio_.clear();
    somaRMS_ = 0;
    contagemFrames_ = 0;
    progresso_->setValue(0);
    
    if (capturador_->iniciar()) {
        labelInstrucoes_->setText("Gravando... Por favor, continue falando.");
        QTimer::singleShot(5000, this, &DoctorLock::finalizar);
    } else {
        labelInstrucoes_->setText("Erro ao acessar microfone.");
        btnIniciar_->setEnabled(true);
    }
}

void DoctorLock::processarAudio(const std::vector<int16_t>& amostrasInt) {
    std::vector<float> amostrasFloat(amostrasInt.size());
    double somaQuad = 0;
    
    for (size_t i = 0; i < amostrasInt.size(); ++i) {
        float s = static_cast<float>(amostrasInt[i]) / 32768.0f;
        amostrasFloat[i] = s;
        somaQuad += s * s;
    }
    
    float rms = std::sqrt(static_cast<float>(somaQuad / static_cast<double>(amostrasInt.size())));
    somaRMS_ += rms;
    contagemFrames_++;
    
    progresso_->setValue(progresso_->value() + 1);
    bufferAudio_.insert(bufferAudio_.end(), amostrasFloat.begin(), amostrasFloat.end());
}

void DoctorLock::finalizar() {
    capturador_->parar();

    float avgRMS = (contagemFrames_ > 0) ? (somaRMS_ / static_cast<float>(contagemFrames_)) : 0.05f;

    // Sugestão de threshold para o VAD (metade do RMS médio do médico)
    float suggestedThreshold = avgRMS * 0.5f;

    // ID-18: Extrair embedding ECAPA-TDNN do buffer de áudio do médico
    std::vector<float> embedding;
    if (motorDiarizacao_) {
        embedding = motorDiarizacao_->extrairEmbedding(bufferAudio_);
    } else {
        // Fallback: embedding vazio (não deve ocorrer em uso normal)
        embedding.clear();
    }

    // Persiste o nome do médico configurado
    QString nome = nomeInput_->text().trimmed();
    if (nome.isEmpty()) nome = "MÉDICO";
    QSettings s;
    s.setValue("doctor/nome_medico", nome);
    s.sync();

    labelInstrucoes_->setText("Calibração concluída com sucesso!");
    btnIniciar_->setText("Finalizar");
    btnIniciar_->setEnabled(true);

    disconnect(btnIniciar_, &QPushButton::clicked, this, &DoctorLock::iniciarCalibracao);
    connect(btnIniciar_, &QPushButton::clicked, this, &QDialog::accept);

    emit calibracaoConcluida(suggestedThreshold, embedding);
}
