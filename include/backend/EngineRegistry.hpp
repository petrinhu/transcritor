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
 *
 * Thread-safety (modelo freeze/imutabilidade pós-boot, ID-235):
 *   O registry tem duas fases estritas:
 *     1. Fase de registro (single-thread, no composition root): chama-se
 *        registrar() N vezes e, ao final, freeze().
 *     2. Fase de uso (pós-freeze): criar()/temEngine()/listarEngines() podem ser
 *        invocados de qualquer thread. Como entries_ nunca mais muda após
 *        freeze(), leituras concorrentes do vector sao seguras sem lock.
 *
 *   Invariante protegido: "entries_ e imutavel apos freeze()". registrar()
 *   pos-freeze e rejeitado (qCritical + no-op) e criar() pre-freeze retorna
 *   nullptr (qCritical) — fail-fast contra registro tardio (ex.: HotSwap/ID-136)
 *   que de outra forma seria uma data race silenciosa contra um leitor.
 */
class EngineRegistry : public IEngineFactory {
public:
    using FactoryFn = std::function<std::unique_ptr<IMotorTranscricao>()>;

    void registrar(const QString& key, EngineMetadata meta, FactoryFn fn);

    /**
     * @brief Congela o registry: nenhum registrar() e aceito depois desta chamada.
     *
     * Deve ser invocado no composition root apos o ultimo registrar() e antes
     * de qualquer criar(). Idempotente: chamar mais de uma vez nao tem efeito
     * adicional.
     */
    void freeze();

    std::unique_ptr<IMotorTranscricao> criar(const QString& key) override;
    bool temEngine(const QString& key) const override;
    std::vector<EngineMetadata> listarEngines() const override;

private:
    struct Entry {
        EngineMetadata meta;
        FactoryFn      fn;
    };
    std::vector<Entry> entries_;
    bool               frozen_ = false;
};
