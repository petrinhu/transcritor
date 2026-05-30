#pragma once

#include "backend/audio_raii.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IQObjectAdapter.hpp"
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
 * @brief Adapter: implementação concreta de IAudioCaptura via Qt6 Multimedia
 *
 * Camada: Backend
 * Responsabilidade: Capturar áudio do microfone em 16kHz mono Int16
 * Depende de: IAudioCaptura (port definido em Foundation)
 *
 * Herança múltipla: QObject (sinais Qt) + IAudioCaptura (port) + IQObjectAdapter (mixin Qt).
 * asQObject() retorna this para permitir connect() via ponteiro de interface.
 */
class CapturadorAudio : public QObject, public IAudioCaptura, public IQObjectAdapter {
    Q_OBJECT

public:
    using audio_data_t = std::vector<int16_t>;

    explicit CapturadorAudio(QObject* parent = nullptr);
    ~CapturadorAudio() override;

    // Non-copyable
    CapturadorAudio(const CapturadorAudio&) = delete;
    CapturadorAudio& operator=(const CapturadorAudio&) = delete;

    // IAudioCaptura
    bool iniciar(const QString& dispositivo = QString()) override;
    void parar() override;
    [[nodiscard]] bool estaCapturando() const override;
    void pausar() override;
    void retomar() override;

    // IQObjectAdapter
    QObject* asQObject() override { return this; }

    void limpar();
    [[nodiscard]] static QStringList listaDispositivos();
    [[nodiscard]] QString dispositivoAtual() const;
    static constexpr int taxaAmostragem() { return 16000; }

signals:
    void amostrasProntas(const CapturadorAudio::audio_data_t& dados);
    void nivelVolume(float nivel); // Nível entre 0.0 e 1.0
    void capturaIniciada();
    void capturaParada();
    void erro(const QString& mensagem);
    void dispositivoDesconectado();

private slots:
    void processarTimeout();

private:
    void inicializarAudio(const QString& nomeDispositivo);
    std::pair<QByteArray, bool> lerAudio(char* buf, size_t maxSize);
    static QAudioFormat formatoAudio();

    QTimer timer_;
    std::unique_ptr<QAudioSource> fonteAudio_;
    std::unique_ptr<AudioRAII> sessaoAudio_; // Gerenciador RAII para a sessão de captura
    
    QIODevice* dispositivoAudio_ = nullptr;
    QByteArray bufferLeitura_;
    std::atomic<bool> capturando_{false};
    std::atomic<bool> pausado_{false};
    std::atomic<bool> parado_{false};
    bool primeiroBloco_ = true;
    bool fimStream_ = false;
    QAudioDevice dispositivoAtual_;
    QMediaDevices* mediaDevices_ = nullptr; // hotplug: audioInputsChanged
    QMetaObject::Connection hotplugConn_;   // ID-252: connect lazy (só durante captura)
};
