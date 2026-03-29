#include "backend/capturador_audio.hpp"
#include <QAudioDevice>
#include <QDebug>
#include <QThread>
#include <limits>

CapturadorAudio::CapturadorAudio(QObject* parent)
    : QObject(parent)
    , timer_(this) {
    
    qDebug() << "CapturadorAudio: Criado";
    
    // Timer para ler dados a cada 100ms
    timer_.setInterval(100);
    connect(&timer_, &QTimer::timeout, this, &CapturadorAudio::processarTimeout);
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

    // Inicia leitura
    dispositivoAudio_ = fonteAudio_->start();
    
    if (!dispositivoAudio_) {
        qCritical() << "CapturadorAudio: Falha ao iniciar fonte de áudio";
        emit erro("Falha ao iniciar fonte de áudio");
        delete fonteAudio_;
        fonteAudio_ = nullptr;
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
    
    qDebug() << "CapturadorAudio: Captura iniciada com sucesso";
    emit capturaIniciada();
    
    return true;
}

void CapturadorAudio::parar() {
    if (parado_) {
        return;
    }

    qDebug() << "CapturadorAudio: Parando captura";
    
    timer_.stop();
    
    if (dispositivoAudio_) {
        dispositivoAudio_->close();
        dispositivoAudio_ = nullptr;
    }
    
    if (fonteAudio_) {
        fonteAudio_->stop();
        delete fonteAudio_;
        fonteAudio_ = nullptr;
    }
    
    capturando_ = false;
    pausado_ = false;
    parado_ = true;
    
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
    char buff[std::numeric_limits<short>::max()];
    while (dispositivoAudio_->read(buff, std::numeric_limits<short>::max()) > 0) {
        continue;
    }
    
    primeiroBloco_ = true;
    qDebug() << "CapturadorAudio: Buffer limpo";
}

QStringList CapturadorAudio::listaDispositivos() {
    QStringList lista;
    
    auto formato = formatoAudio();
    qDebug() << "Dispositivos de entrada de áudio disponíveis:";
    
    for (const auto& device : QMediaDevices::audioInputs()) {
        if (device.isFormatSupported(formato)) {
            qDebug() << "  -" << device.description();
            lista.push_back(device.description());
        }
    }
    
    if (lista.isEmpty()) {
        qWarning() << "CapturadorAudio: Nenhum dispositivo de entrada suportado";
    }
    
    return lista;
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
            // Tenta reconectar após 1 segundo
            reconexaoTimer_.singleShot(1000, this, [this]() {
                if (capturando_) {
                    auto nome = dispositivoAtual_.description();
                    parar();
                    iniciar(nome);
                }
            });
        }
        return;
    }
    
    // Lê dados
    char buff[std::numeric_limits<short>::max()];
    auto [dados, eof] = lerAudio(buff, std::numeric_limits<short>::max());
    
    if (dados.isEmpty()) {
        return;
    }
    
    // Converte QByteArray para vector<int16_t>
    const int16_t* samples = reinterpret_cast<const int16_t*>(dados.constData());
    size_t numSamples = dados.size() / sizeof(int16_t);
    
    audio_data_t amostras;
    amostras.reserve(numSamples);
    for (size_t i = 0; i < numSamples; ++i) {
        amostras.push_back(samples[i]);
    }
    
    emit amostrasProntas(amostras);
    
    if (eof) {
        fimStream_ = true;
    }
}

void CapturadorAudio::inicializarAudio(const QString& nomeDispositivo) {
    auto formato = formatoAudio();
    
    QAudioDevice dispositivo;
    QString nome;
    
    if (nomeDispositivo.isEmpty()) {
        // Usa dispositivo padrão
        dispositivo = QMediaDevices::defaultAudioInput();
        if (dispositivo.isNull()) {
            throw std::runtime_error("Nenhum dispositivo de entrada de áudio disponível");
        }
        nome = "padrão";
    } else {
        // Procura dispositivo pelo nome
        for (const auto& dev : QMediaDevices::audioInputs()) {
            if (dev.description() == nomeDispositivo) {
                dispositivo = dev;
                nome = nomeDispositivo;
                break;
            }
        }
        
        if (dispositivo.isNull()) {
            throw std::runtime_error("Dispositivo de áudio não encontrado: " + nomeDispositivo.toStdString());
        }
    }
    
    if (!dispositivo.isFormatSupported(formato)) {
        qWarning() << "CapturadorAudio: Formato não suportado, tentando encontrar formato próximo";
        
        // Tenta encontrar formato próximo
        auto formatoProximo = dispositivo.preferredFormat();
        formatoProximo.setSampleRate(16000);
        formatoProximo.setChannelCount(1);
        formatoProximo.setSampleFormat(QAudioFormat::Int16);
        
        if (!dispositivo.isFormatSupported(formatoProximo)) {
            throw std::runtime_error("Dispositivo não suporta o formato de áudio requerido");
        }
        
        dispositivoAtual_ = dispositivo;
        fonteAudio_ = std::make_unique<QAudioSource>(dispositivo, formatoProximo, this);
    } else {
        dispositivoAtual_ = dispositivo;
        fonteAudio_ = std::make_unique<QAudioSource>(dispositivo, formato, this);
    }
    
    qDebug() << "CapturadorAudio: Usando dispositivo:" << nome
             << "(preferred:" << dispositivo.description() << ")";
}

std::pair<QByteArray, bool> CapturadorAudio::lerAudio(char* buf, size_t maxSize) {
    QByteArray dados;
    bool eof = false;
    
    if (!dispositivoAudio_) {
        return {dados, true};
    }
    
    // Verifica se há dados disponíveis
    bool dadosDisponiveis = !fimStream_ || dispositivoAudio_->bytesAvailable() > 0;
    
    if (!dadosDisponiveis) {
        eof = fimStream_;
        return {dados, eof};
    }
    
    // Lê dados
    qint64 bytesLidos = dispositivoAudio_->read(buf, maxSize);
    
    if (bytesLidos > 0) {
        dados = QByteArray::fromRawData(buf, bytesLidos);
    }
    
    eof = fimStream_ && dispositivoAudio_->bytesAvailable() == 0;
    
    return {dados, eof};
}

QAudioFormat CapturadorAudio::formatoAudio() {
    QAudioFormat formato;
    formato.setSampleRate(16000);
    formato.setChannelCount(1);
    formato.setSampleFormat(QAudioFormat::Int16);
    return formato;
}
