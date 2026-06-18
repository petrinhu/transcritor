#include "backend/capturador_audio.hpp"
#include "foundation/audio_constants.hpp"
#include <QAudioDevice>
#include <QDebug>
#include <QPointer>
#include <QThread>
#include <algorithm>
#include <limits>

// ID-311: logging diagnóstico do pipeline de áudio, atrás de TRANSCRITOR_DEBUG_AUDIO.
// Prova se há áudio real entrando e em que nível. Não polui produção (off por default).
namespace {
bool debugAudioAtivo() {
    static const bool ativo = qEnvironmentVariableIsSet("TRANSCRITOR_DEBUG_AUDIO");
    return ativo;
}
} // namespace

CapturadorAudio::CapturadorAudio(QObject* parent)
    : IAudioCaptura(parent) // ID-230: a porta é o QObject base
      ,
      timer_(this) {
    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, &CapturadorAudio::processarTimeout);

    // ID-252: NÃO conectar QMediaDevices::audioInputsChanged aqui. O connectNotify
    // do QMediaDevices dispara audioDevices() — enumeração bloqueante (pipewire) que
    // pode travar o construtor. O hotplug só importa durante captura, então o connect
    // é feito em iniciar() e desfeito em parar() (lazy). mediaDevices_ é criado lazy lá.
    qDebug() << "CapturadorAudio: Criado";
}

CapturadorAudio::~CapturadorAudio() {
    parar();
    qDebug() << "CapturadorAudio: Destruído";
}

bool CapturadorAudio::iniciar(const QString& dispositivo) {
    if (capturando_) {
        qWarning() << "CapturadorAudio: Já está capturando";
        return false;
    }

    try {
        inicializarAudio(dispositivo);
    } catch (const std::exception& e) {
        qCritical() << "CapturadorAudio: Falha ao inicializar:" << e.what();
        emit erro(QString::fromUtf8(e.what()));
        return false;
    }

    // Inicia sessão RAII
    sessaoAudio_ = std::make_unique<AudioRAII>(fonteAudio_.get());
    dispositivoAudio_ = sessaoAudio_->dispositivo();

    if (!sessaoAudio_->valido()) {
        qCritical() << "CapturadorAudio: Falha ao iniciar fonte de áudio";
        emit erro("Falha ao iniciar fonte de áudio");
        sessaoAudio_.reset();
        fonteAudio_.reset();
        return false;
    }

    // Marca início do stream
    primeiroBloco_ = true;
    fimStream_ = false;
    bufferLeitura_.clear();

    timer_.start();
    capturando_ = true;
    pausado_ = false;
    parado_ = false;

    // ID-252: registrar hotplug agora (lazy) — só durante captura, que é quando
    // a detecção de desconexão importa. A enumeração bloqueante de QMediaDevices
    // fica fora do construtor.
    if (!mediaDevices_)
        mediaDevices_ = new QMediaDevices(this);
    hotplugConn_ = connect(mediaDevices_, &QMediaDevices::audioInputsChanged, this, [this]() {
        if (!capturando_ || dispositivoAtual_.isNull())
            return;
        const auto inputs = QMediaDevices::audioInputs();
        const bool found = std::any_of(inputs.begin(), inputs.end(), [this](const QAudioDevice& d) {
            return d.description() == dispositivoAtual_.description();
        });
        if (!found)
            emit dispositivoDesconectado();
    });

    qDebug() << "CapturadorAudio: Captura iniciada com sucesso";
    emit capturaIniciada();

    return true;
}

void CapturadorAudio::parar() {
    if (parado_ && !capturando_) {
        return;
    }

    qDebug() << "CapturadorAudio: Parando captura";

    timer_.stop();

    if (dispositivoAudio_) {
        dispositivoAudio_->close();
        dispositivoAudio_ = nullptr;
    }

    // O sessaoAudio_ ao ser resetado chamará stop() na fonteAudio_ (RAII)
    sessaoAudio_.reset();

    // Reset da fonte
    fonteAudio_.reset();

    capturando_ = false;
    pausado_ = false;
    parado_ = true;

    // ID-252: desfaz o hotplug ao parar — não monitorar áudio fora de captura.
    QObject::disconnect(hotplugConn_);

    emit capturaParada();
    qDebug() << "CapturadorAudio: Captura parada";
}

void CapturadorAudio::pausar() {
    if (!capturando_ || pausado_) {
        return;
    }

    pausado_ = true;
    qDebug() << "CapturadorAudio: Pausado";
}

void CapturadorAudio::retomar() {
    if (!capturando_ || !pausado_) {
        return;
    }

    pausado_ = false;
    qDebug() << "CapturadorAudio: Retomando";
}

void CapturadorAudio::limpar() {
    if (!dispositivoAudio_) {
        return;
    }

    // Descarta dados no buffer
    char buff[4096];
    while (dispositivoAudio_->read(buff, sizeof(buff)) > 0) {
        continue;
    }

    primeiroBloco_ = true;
    qDebug() << "CapturadorAudio: Buffer limpo";
}

QStringList CapturadorAudio::listaDispositivosDoSistema() {
    QStringList lista;
    auto formato = formatoAudio();

    for (const auto& device : QMediaDevices::audioInputs()) {
        if (device.isFormatSupported(formato)) {
            lista.push_back(device.description());
        }
    }

    return lista;
}

QStringList CapturadorAudio::listaDispositivos() const {
    // ID-184: override da porta IDispositivosAudio — delega ao enumerador estático
    // (fonte única da verdade).
    return listaDispositivosDoSistema();
}

QString CapturadorAudio::dispositivoAtual() const {
    if (!dispositivoAtual_.isNull()) {
        return dispositivoAtual_.description();
    }
    return QString();
}

void CapturadorAudio::processarTimeout() {
    if (!capturando_ || pausado_ || !dispositivoAudio_) {
        return;
    }

    if (fimStream_) {
        emit capturaParada();
        return;
    }

    // Verifica erro
    if (fonteAudio_ && fonteAudio_->error() != QAudio::NoError) {
        qWarning() << "CapturadorAudio: Erro no dispositivo de áudio:" << fonteAudio_->error();

        if (fonteAudio_->error() == QAudio::FatalError) {
            emit dispositivoDesconectado();
            // ID-195: QPointer garante no-op se o objeto for destruído antes do timer.
            QTimer::singleShot(1000, [guard = QPointer<CapturadorAudio>(this)]() {
                if (!guard)
                    return;
                if (guard->estaCapturando()) {
                    const QString nome = guard->dispositivoAtual();
                    guard->parar();
                    guard->iniciar(nome);
                }
            });
        }
        return;
    }

    // Lê dados
    char buff[8192];
    auto [dados, eof] = lerAudio(buff, sizeof(buff));

    if (dados.isEmpty()) {
        return;
    }

    // Converte QByteArray para vector<int16_t> e calcula nível RMS
    const int16_t* samples = reinterpret_cast<const int16_t*>(dados.constData());
    size_t numSamples = dados.size() / sizeof(int16_t);

    audio_data_t amostras;
    amostras.reserve(numSamples);

    double somaQuadrados = 0;
    for (size_t i = 0; i < numSamples; ++i) {
        amostras.push_back(samples[i]);
        double amostraNormalizada = samples[i] / 32768.0;
        somaQuadrados += amostraNormalizada * amostraNormalizada;
    }

    float rms = 0.0f;
    if (numSamples > 0) {
        rms = std::sqrt(static_cast<float>(somaQuadrados / static_cast<double>(numSamples)));
    }

    // ID-311: por callback (~100ms), nº de amostras emitidas + RMS do bloco. Prova se
    // há áudio REAL entrando (numSamples>0) e seu nível (rms). Se numSamples==0 sempre:
    // dispositivo default sem captura (monitor/saída). Se rms≈0: silêncio/mudo.
    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] Capturador callback: amostras=" << numSamples
                          << "rms=" << rms;
    }

    emit nivelVolume(qBound(0.0f, rms * 5.0f, 1.0f)); // Multiplica por 5 para melhor visualização
    emit amostrasProntas(amostras);

    if (eof) {
        fimStream_ = true;
    }
}

void CapturadorAudio::inicializarAudio(const QString& nomeDispositivo) {
    auto formato = formatoAudio();
    QAudioDevice dispositivo;

    if (nomeDispositivo.isEmpty()) {
        dispositivo = QMediaDevices::defaultAudioInput();
        if (dispositivo.isNull()) {
            throw std::runtime_error("Nenhum dispositivo de entrada de áudio disponível");
        }
    } else {
        for (const auto& dev : QMediaDevices::audioInputs()) {
            if (dev.description() == nomeDispositivo) {
                dispositivo = dev;
                break;
            }
        }

        if (dispositivo.isNull()) {
            throw std::runtime_error("Dispositivo de áudio não encontrado: " +
                                     nomeDispositivo.toStdString());
        }
    }

    if (!dispositivo.isFormatSupported(formato)) {
        formato = dispositivo.preferredFormat();
        formato.setSampleRate(audio::kSampleRate);
        formato.setChannelCount(1);
        formato.setSampleFormat(QAudioFormat::Int16);

        if (!dispositivo.isFormatSupported(formato)) {
            throw std::runtime_error(
                "Dispositivo não suporta o formato de áudio requerido (16kHz, Mono, Int16)");
        }
    }

    dispositivoAtual_ = dispositivo;
    fonteAudio_ = std::make_unique<QAudioSource>(dispositivo, formato, this);

    // ID-311: prova qual dispositivo abriu e em que formato o QAudioSource negociou.
    // Se sampleRate != 16000 ou canais != 1, as amostras chegam em layout errado
    // (whisper exige 16 kHz mono) — sem resample explícito, o pipeline vira lixo.
    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] Capturador: dispositivo aberto ="
                          << dispositivo.description() << "| default ="
                          << (dispositivo.description() ==
                              QMediaDevices::defaultAudioInput().description())
                          << "| formato negociado: sampleRate=" << formato.sampleRate()
                          << "Hz canais=" << formato.channelCount()
                          << "sampleFormat=" << static_cast<int>(formato.sampleFormat());
    }
}

std::pair<QByteArray, bool> CapturadorAudio::lerAudio(char* buf, size_t maxSize) {
    if (!dispositivoAudio_) {
        return {{}, true};
    }

    qint64 bytesLidos = dispositivoAudio_->read(buf, static_cast<qint64>(maxSize));
    QByteArray dados;

    if (bytesLidos > 0) {
        dados = QByteArray(buf, bytesLidos);
    }

    bool eof = fimStream_ && dispositivoAudio_->bytesAvailable() == 0;
    return {dados, eof};
}

QAudioFormat CapturadorAudio::formatoAudio() {
    QAudioFormat formato;
    formato.setSampleRate(audio::kSampleRate);
    formato.setChannelCount(1);
    formato.setSampleFormat(QAudioFormat::Int16);
    return formato;
}

bool CapturadorAudio::estaCapturando() const {
    return capturando_;
}
