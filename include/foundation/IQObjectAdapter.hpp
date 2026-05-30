#pragma once
#include <QObject>

/**
 * @brief Mixin para expor QObject* de uma classe que implementa interface pura.
 *
 * Camada: Foundation
 * Uso: CapturadorAudio implementa IAudioCaptura + IQObjectAdapter.
 * Callers que precisam conectar sinais fazem dynamic_cast<IQObjectAdapter*>(ptr).
 */
class IQObjectAdapter {
public:
    virtual ~IQObjectAdapter() = default;
    virtual QObject* asQObject() = 0;
};
