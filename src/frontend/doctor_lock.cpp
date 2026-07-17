#include "frontend/doctor_lock.hpp"
#include "backend/repositorio_perfil_voz.hpp" // W-M3 T4: persiste o perfil extraído
#include "backend/resolvedor_chave_mestra.hpp"
#include "backend/wav_writer.hpp" // W-M3 T4: WAV temp do sidecar (LGPD, zeroing)
#include "foundation/IAnalisadorPosSessao.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IFoundation.hpp" // ID-189: estaAtiva() = fonte da verdade da sessão
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/audio_constants.hpp" // audio::kSampleRate
#include "foundation/secure_memory.hpp"   // SecureVec — exigido por escreverWavTemporario
#include "utils/criptografia.hpp"
#include "utils/settings_keys.hpp"
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>
#include <cmath>
#include <numeric>
#include <openssl/crypto.h> // ID-231: OPENSSL_cleanse das QStrings de chave na borda

DoctorLock::DoctorLock(IMotorDiarizacao* motorDiarizacao, IAudioCaptura* capturador,
                       IFoundation* foundation, QWidget* parent, IAnalisadorPosSessao* analisador)
    : QDialog(parent), capturador_(capturador), motorDiarizacao_(motorDiarizacao),
      foundation_(foundation), analisador_(analisador) {
    setupUi();
    // ID-230: IAudioCaptura é porta QObject — connect tipado direto (sem IQObjectAdapter).
    if (capturador_) {
        connect(capturador_, &IAudioCaptura::amostrasProntas, this, &DoctorLock::processarAudio);
    }
    // W-M3 T4: conecta os sinais do modo "enroll" uma única vez (analisador_ é fixo
    // pela vida do objeto — mesmo padrão do connect de capturador_ acima).
    if (analisador_) {
        connect(analisador_, &IAnalisadorPosSessao::perfilVozExtraido, this,
                &DoctorLock::onPerfilVozExtraido);
        connect(analisador_, &IAnalisadorPosSessao::perfilVozFalhou, this,
                &DoctorLock::onPerfilVozFalhou);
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
        QString chave = ChaveMestra::doProcesso(); // ID-169: keystore do SO
        if (!chave.isEmpty()) {
            Criptografia c;
            // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
            QByteArray chaveUtf8 = chave.toUtf8();
            c.setChaveMestre(
                SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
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

    labelInstrucoes_ =
        new QLabel("Fale naturalmente por 5 segundos para calibrar o sistema.", this);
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
    const bool sessaoAtiva = foundation_ && foundation_->estaAtiva();
    const bool hwOcupado = capturador_ && capturador_->estaCapturando();
    if (sessaoAtiva || hwOcupado) {
        const QString motivo = "Sessão em andamento — pare a gravação antes de calibrar.";
        labelInstrucoes_->setText(motivo);
        btnIniciar_->setEnabled(true);
        emit calibracaoIndisponivel(motivo);
        return false;
    }

    // W-M3 T4: reentrância — o modo "enroll" do sidecar é assíncrono; uma nova
    // tentativa não pode começar enquanto a anterior ainda está em voo (o botão já
    // fica desabilitado nesse período, mas o slot é invocável via metaobject/teste).
    if (processando_) {
        const QString motivo = "Calibração anterior ainda em processamento — aguarde.";
        labelInstrucoes_->setText(motivo);
        emit calibracaoIndisponivel(motivo);
        return false;
    }

    btnIniciar_->setEnabled(false);
    bufferAudio_.clear();
    somaRMS_ = 0;
    contagemFrames_ = 0;
    progresso_->setValue(0);

    if (capturador_ && capturador_->iniciar()) {
        calibrando_ = true; // ID-189: habilita o consumo de amostras a partir daqui
        labelInstrucoes_->setText("Gravando... Por favor, continue falando.");
        QTimer::singleShot(5000, this, &DoctorLock::finalizar);
        return true;
    }

    const QString motivo =
        capturador_ ? "Erro ao acessar microfone." : "Microfone não configurado.";
    labelInstrucoes_->setText(motivo);
    btnIniciar_->setEnabled(true);
    emit calibracaoIndisponivel(motivo);
    return false;
}

void DoctorLock::processarAudio(const std::vector<int16_t>& amostrasInt) {
    // ID-189: ignora amostras quando não há calibração em andamento. O capturador é
    // compartilhado com a Foundation; durante a consulta este slot continua ligado a
    // amostrasProntas, mas NÃO pode acumular o áudio da consulta (PII/LGPD).
    if (!calibrando_)
        return;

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
    if (eraCalibracao && capturador_)
        capturador_->parar();

    float avgRMS = (contagemFrames_ > 0) ? (somaRMS_ / static_cast<float>(contagemFrames_)) : 0.05f;

    // Sugestão de threshold para o VAD (metade do RMS médio do médico)
    float suggestedThreshold = avgRMS * 0.5f;

    // ID-148: persistir nome cifrado; apagar chave plaintext legada. W-M3 T4: movido
    // para ANTES da bifurcação sidecar/legado — roda nos DOIS caminhos (o corpo do
    // bloco é o mesmo de antes, inalterado; só a POSIÇÃO mudou, porque o caminho novo
    // faz `return` cedo — assíncrono — e não pode depender de um bloco compartilhado
    // que só rodaria depois dele).
    QString nome = nomeInput_->text().trimmed();
    if (nome.isEmpty())
        nome = "MÉDICO";
    QSettings s;
    QString chave = ChaveMestra::doProcesso(); // ID-169: keystore do SO
    if (!chave.isEmpty()) {
        Criptografia c;
        // ID-231: borda QString→SecureString para a chave; zerar a QString origem.
        QByteArray chaveUtf8 = chave.toUtf8();
        c.setChaveMestre(
            SecureString(chaveUtf8.constData(), static_cast<size_t>(chaveUtf8.size())));
        if (!chaveUtf8.isEmpty())
            OPENSSL_cleanse(chaveUtf8.data(), static_cast<size_t>(chaveUtf8.size()));
        OPENSSL_cleanse(chave.data(), static_cast<size_t>(chave.size()) * sizeof(QChar));
        auto encBytes = c.criptografarTexto(nome);
        // ID-237/118: só persistir cifrado E apagar o plaintext legado APÓS confirmar que
        // a cifra deu certo; senão grava nome vazio e remove o legado = perde o nome.
        if (encBytes) {
            s.setValue(SK::kDoctorNomeMedicoEnc, QString::fromLatin1(encBytes->toBase64()));
            s.remove(SK::kDoctorNomeMedico); // apaga plaintext legado ao calibrar
        } else {
            qWarning() << "DoctorLock: cifra do nome do médico falhou — mantendo estado anterior";
        }
    } else {
        s.setValue(SK::kDoctorNomeMedico, nome); // edge: keyring indisponível
    }
    s.sync();

    // W-M3 T4: caminho NOVO (sidecar, modo "enroll") quando disponível — mesmo gate
    // de Foundation::pararSessao (analisador_->disponivel()). Assíncrono: o desfecho
    // chega via onPerfilVozExtraido/onPerfilVozFalhou; esta função retorna cedo.
    if (analisador_ && analisador_->disponivel()) {
        processando_ = true;
        labelInstrucoes_->setText("Processando calibração...");
        btnIniciar_->setEnabled(false);

        // escreverWavTemporario exige SecureVec<float> (zeroing por tipo); bufferAudio_
        // é um vector<float> comum (ver comentário no header) — copiamos para o tipo
        // seguro só aqui, no ÚNICO caminho que grava o áudio em disco (o legado nunca
        // toca disco).
        const SecureVec<float> amostrasSeguras(bufferAudio_.begin(), bufferAudio_.end());
        auto wavR = escreverWavTemporario(amostrasSeguras, audio::kSampleRate);
        if (!wavR) {
            qWarning() << "DoctorLock: falha ao escrever WAV de calibração para o sidecar";
            labelInstrucoes_->setText("Erro ao preparar áudio de calibração. Tente novamente.");
            btnIniciar_->setEnabled(true);
            processando_ = false;
        } else {
            wavTempPath_ = *wavR;
            ParamsEnroll params;
            params.wavPath = wavTempPath_;
            params.device = "auto";
            params.pyannoteDir = QSettings().value(SK::kSidecarPyannoteDir).toString();
            analisador_->extrairPerfilVoz(params);
        }

        // LGPD: o buffer de calibração (biométrico) já foi escrito ao WAV temp (ou a
        // tentativa falhou) — não é mais necessário em RAM nos dois desfechos acima.
        if (!bufferAudio_.empty())
            OPENSSL_cleanse(bufferAudio_.data(), bufferAudio_.size() * sizeof(float));
        return;
    }

    // ── Caminho LEGADO (fallback): CAM++ síncrono — byte-idêntico ao comportamento
    // anterior a W-M3 (sem analisador_ injetado, ou analisador_->disponivel()==false).
    std::vector<float> embedding;
    if (motorDiarizacao_) {
        // ID-13 (ADR-0004): empacota o buffer do médico num IAudioFrame (16 kHz mono).
        embedding = motorDiarizacao_->extrairEmbedding(IAudioFrame(bufferAudio_));
    } else {
        // Fallback: embedding vazio (não deve ocorrer em uso normal)
        embedding.clear();
    }

    // LGPD (W-M3 T4): o buffer de calibração é biométrico e hoje não era zerado.
    if (!bufferAudio_.empty())
        OPENSSL_cleanse(bufferAudio_.data(), bufferAudio_.size() * sizeof(float));

    labelInstrucoes_->setText("Calibração concluída com sucesso!");
    btnIniciar_->setText("Finalizar");
    btnIniciar_->setEnabled(true);

    disconnect(btnIniciar_, &QPushButton::clicked, this, &DoctorLock::iniciarCalibracao);
    connect(btnIniciar_, &QPushButton::clicked, this, &QDialog::accept);

    emit calibracaoConcluida(suggestedThreshold, embedding);
}

void DoctorLock::onPerfilVozExtraido(const PerfilVoz& perfil) {
    // Apaga o WAV temp (zeroing, LGPD) em QUALQUER desfecho — inclusive quando o
    // resultado será ignorado abaixo (diálogo fechado durante o processamento).
    apagarWavComZeroing(wavTempPath_);
    wavTempPath_.clear();

    if (!processando_)
        return; // reject() já zerou a flag — resultado tardio, ignorado (LGPD)
    processando_ = false;

    if (!perfilRepo_)
        perfilRepo_ = std::make_unique<RepositorioPerfilVoz>();

    auto r = perfilRepo_->salvar(perfil);
    if (!r) {
        qWarning() << "DoctorLock: falha ao persistir o perfil de voz do médico (erro"
                   << static_cast<int>(r.error()) << ")";
        labelInstrucoes_->setText("Erro ao salvar a calibração. Tente novamente.");
        btnIniciar_->setEnabled(true);
        return;
    }

    labelInstrucoes_->setText("Calibração concluída com sucesso!");
    btnIniciar_->setText("Finalizar");
    btnIniciar_->setEnabled(true);

    disconnect(btnIniciar_, &QPushButton::clicked, this, &DoctorLock::iniciarCalibracao);
    connect(btnIniciar_, &QPushButton::clicked, this, &QDialog::accept);

    emit perfilVozCalibrado();
}

void DoctorLock::onPerfilVozFalhou(ErroSidecar erro) {
    apagarWavComZeroing(wavTempPath_);
    wavTempPath_.clear();

    if (!processando_)
        return; // reject() já zerou a flag — resultado tardio, ignorado (LGPD)
    processando_ = false;

    // ADR-0003: nunca texto livre do processo (PII) — só o nome/código do enum.
    qWarning() << "DoctorLock: extração do perfil de voz falhou (ErroSidecar"
               << static_cast<int>(erro) << ")";
    labelInstrucoes_->setText("Falha ao calibrar a voz. Tente novamente.");
    btnIniciar_->setEnabled(true);
}

void DoctorLock::reject() {
    // W-M3 T4: fechar o diálogo durante o processamento assíncrono não cancela o
    // subprocesso do sidecar em curso — só marca o resultado como IGNORADO quando
    // ele chegar (onPerfilVozExtraido/onPerfilVozFalhou checam processando_). LGPD:
    // uma calibração que o usuário CANCELOU não deve ter seu perfil biométrico
    // persistido, mesmo que o sidecar termine a extração depois do fechamento.
    processando_ = false;
    QDialog::reject();
}
