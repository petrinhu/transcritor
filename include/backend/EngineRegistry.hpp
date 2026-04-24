#pragma once
#include "foundation/IEngineFactory.hpp"
#include <functional>
#include <vector>

/**
 * @class EngineRegistry
 * @brief Adapter concreto: registro e factory de engines STT.
 *
 * Camada: Backend
 * Implementa: IEngineFactory
 * Thread-safety: todos os registrar() devem ocorrer antes de qualquer criar().
 *                Garantido pela sequencia de construcao em JanelaPrincipal.
 */
class EngineRegistry : public IEngineFactory {
public:
    using FactoryFn = std::function<std::unique_ptr<IMotorTranscricao>()>;

    void registrar(const QString& key, EngineMetadata meta, FactoryFn fn);

    std::unique_ptr<IMotorTranscricao> criar(const QString& key) override;
    bool temEngine(const QString& key) const override;
    std::vector<EngineMetadata> listarEngines() const override;

private:
    struct Entry {
        EngineMetadata meta;
        FactoryFn      fn;
    };
    std::vector<Entry> entries_;
};
