#pragma once
#include <QObject>
#include <QString>
#include <vector>
#include <cstdint>

/**
 * @brief Port: contrato de captura de áudio (ID-230).
 *
 * Camada: Foundation (porta de entrada para o Backend de Áudio)
 * Implementado por: CapturadorAudio
 *
 * É um QObject abstrato porque o contrato NOTIFICA o consumidor de forma
 * assíncrona via SINAIS Qt (amostras de PCM prontas, nível de volume, eventos de
 * ciclo de vida da captura) — ver ADR-0001. O Qt proíbe herança múltipla de
 * QObject, então a implementação concreta herda DESTA porta (em vez de herdar
 * QObject diretamente). Exige o .cpp âncora (dtor out-of-line = key function) para
 * a vtable/moc linkarem. Isto elimina o antigo workaround IQObjectAdapter +
 * dynamic_cast: os consumidores conectam direto via ponteiro-de-membro tipado.
 */
class IAudioCaptura : public QObject {
    Q_OBJECT
public:
    explicit IAudioCaptura(QObject* parent = nullptr) : QObject(parent) {}
    // Destrutor out-of-line (definido no .cpp) = key function: emite a vtable e
    // ancora o moc desta porta QObject.
    ~IAudioCaptura() override;

    virtual bool iniciar(const QString& dispositivo = {}) = 0;
    virtual void parar() = 0;
    [[nodiscard]] virtual bool estaCapturando() const = 0;
    virtual void pausar() = 0;
    virtual void retomar() = 0;

signals:
    /// Bloco de amostras PCM 16-bit mono prontas para o pipeline.
    void amostrasProntas(const std::vector<int16_t>& dados);
    /// Nível de volume normalizado (0.0 a 1.0) para feedback de UI.
    void nivelVolume(float nivel);
    /// Captura efetivamente iniciada.
    void capturaIniciada();
    /// Captura parada.
    void capturaParada();
    /// Erro de captura (mensagem para a UI; sem PII).
    void erro(const QString& mensagem);
    /// Dispositivo de áudio desconectado durante a captura (hotplug).
    void dispositivoDesconectado();
};
