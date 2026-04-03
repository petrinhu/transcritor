#include "foundation/foundation.hpp"
#include "backend/capturador_audio.hpp"
#include "backend/motor_whisper.hpp"
#include "backend/motor_diarizacao.hpp"
#include "backend/gerenciador_modelos.hpp"
#include "middleware/processador_vad.hpp"
#include "middleware/supressor_ruido.hpp"
#include "middleware/processador_comandos.hpp"
#include "middleware/sanitizador_medico.hpp"
#include "middleware/anonimizador_lgpd.hpp"
#include "middleware/detector_gpu.hpp"
#include <QDebug>
#include <QSettings>
#include <QFile>
#include <tuple>  // std::ignore

struct Foundation::Impl {
    std::unique_ptr<CapturadorAudio> capturador;
    std::unique_ptr<MotorWhisper> motor;
    std::unique_ptr<MotorDiarizacao> diarizacao;
    std::unique_ptr<ProcessadorVAD> vad;
    std::unique_ptr<SupressorRuido> supressor;
    std::unique_ptr<ProcessadorComandos> comandos;
    std::unique_ptr<SanitizadorMedico> sanitizador;
    std::unique_ptr<AnonimizadorLGPD> lgpd;
    std::unique_ptr<GerenciadorModelos> gerenciadorModelos;
    DetectorGPU detector;
    bool ativa = false;
    std::vector<float> bufferAcumulado;
};

Foundation::Foundation(QObject* parent)
    : QObject(parent)
    , pimpl_(std::make_unique<Impl>()) {
}

Foundation::~Foundation() = default;

bool Foundation::inicializar() {
    try {
        pimpl_->capturador = std::make_unique<CapturadorAudio>(this);
        pimpl_->motor = std::make_unique<MotorWhisper>();
        pimpl_->diarizacao = std::make_unique<MotorDiarizacao>();
        pimpl_->vad = std::make_unique<ProcessadorVAD>();
        pimpl_->vad->inicializar(16000);
        pimpl_->supressor = std::make_unique<SupressorRuido>();
        pimpl_->supressor->inicializar(16000);
        pimpl_->comandos = std::make_unique<ProcessadorComandos>(this);
        pimpl_->sanitizador = std::make_unique<SanitizadorMedico>();
        pimpl_->lgpd = std::make_unique<AnonimizadorLGPD>();
        pimpl_->gerenciadorModelos = std::make_unique<GerenciadorModelos>(this);
        
        // Conectar sinais internos
        connect(pimpl_->comandos.get(), &ProcessadorComandos::ajudaSolicitada, this, &Foundation::ajudaSolicitada);
        
        // Pipeline de Áudio: Capturador -> Foundation::processarAudio
        connect(pimpl_->capturador.get(), &CapturadorAudio::amostrasProntas, this, &Foundation::processarAudio);

        // Carregar modelo padrão do QSettings
        QSettings settings;
        QString nomeModelo = settings.value("ai/modelo_padrao", "base").toString();
        QString path = pimpl_->gerenciadorModelos->caminhoModelo(nomeModelo);
        
        qDebug() << "Foundation: Tentando carregar modelo:" << nomeModelo << "em" << path;

        if (!path.isEmpty() && QFile::exists(path)) {
            if (pimpl_->motor->carregarModelo(path)) {
                qDebug() << "Foundation: Modelo carregado com sucesso!";
            } else {
                qCritical() << "Foundation: Falha crítica ao carregar arquivo do modelo!";
            }
        } else {
            qWarning() << "Foundation: Arquivo do modelo não encontrado em:" << path;
            qWarning() << "Foundation: Por favor, execute o Assistente de Configuração ou baixe o modelo manualmente.";
        }
        
        qDebug() << "Foundation: Processo de Fundação inicializado com sucesso.";
        return true;
    } catch (const std::exception& e) {
        emit erroOcorrido(QString("Falha na inicialização da fundação: %1").arg(e.what()));
        return false;
    }
}

#include <QtConcurrent>
#include <QFuture>

void Foundation::processarAudio(const std::vector<int16_t>& amostras) {
    if (!pimpl_->ativa) return;

    // Convert samples to float for processing
    std::vector<float> samplesFloat(amostras.size());
    for (size_t i = 0; i < amostras.size(); ++i) {
        samplesFloat[i] = static_cast<float>(amostras[i]) / 32768.0f;
    }

    // 1. Supressão de Ruído (modifica in-place)
    pimpl_->supressor->processar(samplesFloat);

    // Acumula no buffer
    pimpl_->bufferAcumulado.insert(pimpl_->bufferAcumulado.end(), samplesFloat.begin(), samplesFloat.end());

    // Para o modelo Large, precisamos de mais contexto. Vamos usar 3 segundos.
    if (pimpl_->bufferAcumulado.size() < static_cast<size_t>(16000 * 3)) {
        return;
    }

    std::vector<float> audioParaProcessar = std::move(pimpl_->bufferAcumulado);
    pimpl_->bufferAcumulado.clear();

    // Rodar em Thread separada para não travar a UI
    // QFuture descartado intencionalmente — resultado processado via sinais Qt
    std::ignore = QtConcurrent::run([this, audioParaProcessar]() {
        if (pimpl_->vad->detectarVoz(audioParaProcessar)) {
            auto res = pimpl_->motor->transcrever(audioParaProcessar);
            if (res.has_value() && !res->texto.isEmpty()) {
                // Sinais de QObject são thread-safe quando conectados via QueuedConnection (padrão)
                emit novaTranscricao(res->texto, res->confianca);
            }
        }
    });
}

bool Foundation::iniciarSessao() {
    if (pimpl_->capturador->iniciar()) {
        pimpl_->ativa = true;
        emit statusAlterado("Gravando...");
        return true;
    }
    return false;
}

void Foundation::pararSessao() {
    pimpl_->capturador->parar();
    pimpl_->ativa = false;
    emit statusAlterado("Pronto");
}

bool Foundation::estaAtiva() const {
    return pimpl_->ativa;
}

CapturadorAudio* Foundation::capturador() const { return pimpl_->capturador.get(); }
ProcessadorComandos* Foundation::comandos() const { return pimpl_->comandos.get(); }
MotorWhisper* Foundation::motor() const { return pimpl_->motor.get(); }

QString Foundation::infoHardware() const {
    return pimpl_->detector.getNomeBackend();
}
