#pragma once

#include "backend/audio_raii.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/IDispositivosAudio.hpp"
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
 * ID-230: herda da porta IAudioCaptura (QObject abstrato com sinais, ADR-0001) em
 * vez de QObject direto — os sinais vêm da porta. Eliminado o antigo IQObjectAdapter:
 * consumidores conectam via ponteiro-de-membro tipado da porta.
 *
 * ID-184: também implementa IDispositivosAudio (interface PURA, sem QObject — não há
 * conflito de herança dupla de QObject) para que a AudioPage do SetupWizard enumere
 * microfones via porta, em vez do estático concreto.
 */
class CapturadorAudio : public IAudioCaptura, public IDispositivosAudio {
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

    void limpar();

    /// Enumeração estática (fonte da verdade) dos microfones compatíveis do SO.
    /// ID-184: renomeado de listaDispositivos() para liberar esse nome ao override
    /// de instância da porta IDispositivosAudio (C++ proíbe membro static e
    /// não-static homônimos). Mantido estático: não exige instância nem captura ativa.
    [[nodiscard]] static QStringList listaDispositivosDoSistema();

    /// IDispositivosAudio: delega ao enumerador estático (ID-184). Permite à AudioPage
    /// consultar via porta, sem depender do tipo concreto CapturadorAudio.
    [[nodiscard]] QStringList listaDispositivos() const override;

    [[nodiscard]] QString dispositivoAtual() const;
    static constexpr int taxaAmostragem() { return 16000; }

    // Sinais (amostrasProntas/nivelVolume/capturaIniciada/capturaParada/erro/
    // dispositivoDesconectado) são herdados da porta IAudioCaptura (ID-230).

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
