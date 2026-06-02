#include "frontend/doctor_lock.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IFoundation.hpp"  // ID-189: estaAtiva() = fonte da verdade da sessão
#include "backend/resolvedor_chave_mestra.hpp"
#include "utils/settings_keys.hpp"
#include "utils/criptografia.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include <openssl/crypto.h>  // ID-231: OPENSSL_cleanse das QStrings de chave na borda
#include <QVBoxLayout>
#include <QPushButton>
#include <QProgressBar>
#include <QLabel>
#include <QLineEdit>
#include <QTimer>
#include <QSettings>
#include <cmath>
#include <numeric>

DoctorLock::DoctorLock(IMotorDiarizacao* motorDiarizacao, IAudioCaptura* capturador,
                       IFoundation* foundation, QWidget* parent)
    : QDialog(parent), capturador_(capturador), motorDiarizacao_(motorDiarizacao),
      foundation_(foundation) {
    setupUi();
    // ID-230: IAudioCaptura é porta QObject — connect tipado direto (sem IQObjectAdapter).
    if (capturador_) {
        connect(capturador_, &IAudioCaptura::amostrasProntas,
                this, &DoctorLock::processarAudio);
    }
}

DoctorLock::~DoctorLock() = default;

void DoctorLock::setupUi() {
    setWindowTitle("DoctorLock - Calibração de Voz");
    setMinimumSize(400, 240);
    setSizeGripEnabled(true);

    auto* layout = new QVBoxLayout(this);

    auto* labelNome = new QLabel("Nome do médico:", this);
    nomeInput_ = new QLineEdit(this);
    nomeInput_->setObjectName("nomeInput");
    // ID-148: ler nome cifrado; fallback para chave plaintext legada
    QSettings s;
    QString nomeLido = "MÉDICO";
    QString enc = s.value(SK::kDoctorNomeMedicoEnc).toString();
    if (!enc.isEmpty()) {
        QString chave = ChaveMestra::doProcesso();  // ID-169: keystore do SO
        if (!chave.isEmpty()) {
            Criptografia c;
            // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
            QByteArray chaveUtf8 = chave.toUtf8();
            c.setChaveMestre(SecureString(chaveUtf8.constData(),
                                          static_cast<size_t>(chaveUtf8.size())));
            if (!chaveUtf8.isEmpty())
                OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
            OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
            // ID-118: nome decifrado e não-vazio → usa; falha mantém o default "MÉDICO".
            // ID-231: *dec é SecureString → borda para QString (modelo de UI é QString).
            auto dec = c.descriptografarTexto(QByteArray::fromBase64(enc.toLatin1()));
            if (dec && !dec->empty())
                nomeLido = QString::fromUtf8(dec->data(), static_cast<int>(dec->size()));
        }
    } else {
        nomeLido = s.value(SK::kDoctorNomeMedico, "MÉDICO").toString();
    }
    nomeInput_->setText(nomeLido);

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

bool DoctorLock::iniciarCalibracao() {
    // ID-189: GUARDA ANTES de mexer em qualquer estado. O capturador é COMPARTILHADO
    // com a Foundation; se houver sessão ativa e seguíssemos, o finalizar() chamaria
    // capturador_->parar() e mataria a gravação da consulta em andamento, deixando a
    // Foundation com estaAtiva()==true sobre hardware parado.
    //
    // Fonte da verdade = Foundation::estaAtiva() (estado da SESSÃO), não estaCapturando()
    // (predicado do adapter de hardware — pode estar false entre blocos ou pausado mesmo
    // com a sessão ativa). estaCapturando() permanece como defesa secundária para o caso
    // de não termos a porta de Foundation injetada (foundation_ == nullptr).
    const bool sessaoAtiva   = foundation_ && foundation_->estaAtiva();
    const bool hwOcupado     = capturador_ && capturador_->estaCapturando();
    if (sessaoAtiva || hwOcupado) {
        const QString motivo = "Sessão em andamento — pare a gravação antes de calibrar.";
        labelInstrucoes_->setText(motivo);
        btnIniciar_->setEnabled(true);
        emit calibracaoIndisponivel(motivo);
        return false;
    }

    btnIniciar_->setEnabled(false);
    bufferAudio_.clear();
    somaRMS_ = 0;
    contagemFrames_ = 0;
    progresso_->setValue(0);

    if (capturador_ && capturador_->iniciar()) {
        calibrando_ = true;  // ID-189: habilita o consumo de amostras a partir daqui
        labelInstrucoes_->setText("Gravando... Por favor, continue falando.");
        QTimer::singleShot(5000, this, &DoctorLock::finalizar);
        return true;
    }

    const QString motivo = capturador_ ? "Erro ao acessar microfone."
                                       : "Microfone não configurado.";
    labelInstrucoes_->setText(motivo);
    btnIniciar_->setEnabled(true);
    emit calibracaoIndisponivel(motivo);
    return false;
}

void DoctorLock::processarAudio(const std::vector<int16_t>& amostrasInt) {
    // ID-189: ignora amostras quando não há calibração em andamento. O capturador é
    // compartilhado com a Foundation; durante a consulta este slot continua ligado a
    // amostrasProntas, mas NÃO pode acumular o áudio da consulta (PII/LGPD).
    if (!calibrando_) return;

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
    // ID-189: só para o capturador se ESTE DoctorLock o iniciou (calibrando_). Caso
    // contrário não toca o hardware — evita parar uma sessão da Foundation que use o
    // mesmo capturador. Reseta o flag para cessar o consumo de amostras.
    const bool eraCalibracao = calibrando_;
    calibrando_ = false;
    if (eraCalibracao && capturador_) capturador_->parar();

    float avgRMS = (contagemFrames_ > 0) ? (somaRMS_ / static_cast<float>(contagemFrames_)) : 0.05f;

    // Sugestão de threshold para o VAD (metade do RMS médio do médico)
    float suggestedThreshold = avgRMS * 0.5f;

    // ID-18: Extrair embedding ECAPA-TDNN do buffer de áudio do médico
    std::vector<float> embedding;
    if (motorDiarizacao_) {
        // ID-13 (ADR-0004): empacota o buffer do médico num IAudioFrame (16 kHz mono).
        embedding = motorDiarizacao_->extrairEmbedding(IAudioFrame(bufferAudio_));
    } else {
        // Fallback: embedding vazio (não deve ocorrer em uso normal)
        embedding.clear();
    }

    // ID-148: persistir nome cifrado; apagar chave plaintext legada
    QString nome = nomeInput_->text().trimmed();
    if (nome.isEmpty()) nome = "MÉDICO";
    QSettings s;
    QString chave = ChaveMestra::doProcesso();  // ID-169: keystore do SO
    if (!chave.isEmpty()) {
        Criptografia c;
        // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
        QByteArray chaveUtf8 = chave.toUtf8();
        c.setChaveMestre(SecureString(chaveUtf8.constData(),
                                      static_cast<size_t>(chaveUtf8.size())));
        if (!chaveUtf8.isEmpty())
            OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
        OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
        auto encBytes = c.criptografarTexto(nome);
        // ID-237/118: só persistir cifrado E apagar o plaintext legado APÓS confirmar que
        // a cifra deu certo; senão grava nome vazio e remove o legado = perde o nome.
        if (encBytes) {
            s.setValue(SK::kDoctorNomeMedicoEnc, QString::fromLatin1(encBytes->toBase64()));
            s.remove(SK::kDoctorNomeMedico);  // apaga plaintext legado ao calibrar
        } else {
            qWarning() << "DoctorLock: cifra do nome do médico falhou — mantendo estado anterior";
        }
    } else {
        s.setValue(SK::kDoctorNomeMedico, nome);  // edge: keyring indisponível
    }
    s.sync();

    labelInstrucoes_->setText("Calibração concluída com sucesso!");
    btnIniciar_->setText("Finalizar");
    btnIniciar_->setEnabled(true);

    disconnect(btnIniciar_, &QPushButton::clicked, this, &DoctorLock::iniciarCalibracao);
    connect(btnIniciar_, &QPushButton::clicked, this, &QDialog::accept);

    emit calibracaoConcluida(suggestedThreshold, embedding);
}
