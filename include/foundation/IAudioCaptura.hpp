#ifndef IAUDIOCAPTURA_HPP
#define IAUDIOCAPTURA_HPP

#include <QString>
#include <QObject>

/**
 * @brief Port: contrato de captura de áudio.
 *
 * Camada: Foundation (porta de entrada para Backend de Áudio)
 * Implementado por: CapturadorAudio
 *
 * Nota Qt: asQObject() é necessário para que Foundation conecte sinais Qt
 * sem precisar conhecer o tipo concreto. Padrão "Qt interface adapter".
 */
class IAudioCaptura {
public:
    virtual ~IAudioCaptura() = default;

    virtual bool iniciar(const QString& dispositivo = {}) = 0;
    virtual void parar() = 0;
    virtual bool estaCapturando() const = 0;
    virtual void pausar() = 0;
    virtual void retomar() = 0;

    /** Retorna this como QObject* para permitir connect() com ponteiro de interface. */
    virtual QObject* asQObject() = 0;
};

#endif // IAUDIOCAPTURA_HPP
