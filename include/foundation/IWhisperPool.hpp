#ifndef IWHISPERPOOL_HPP
#define IWHISPERPOOL_HPP

#include <optional>

class IWhisperPool;

/**
 * @brief RAII handle para um slot do pool de contextos Whisper.
 *
 * Construção exclusiva por IWhisperPool::acquire(). Move-only.
 * Destrutor devolve slot via pool_->liberarSlot().
 */
class ContextGuard {
public:
    ContextGuard() = default;
    ContextGuard(IWhisperPool* pool, int slot_idx, void* ctx);

    ContextGuard(ContextGuard&&) noexcept;
    ContextGuard& operator=(ContextGuard&&) noexcept;
    ContextGuard(const ContextGuard&) = delete;
    ContextGuard& operator=(const ContextGuard&) = delete;

    ~ContextGuard();

    void* ctxRaw() const { return ctx_; }
    // Não thread-safe: deve ser chamado apenas pela thread proprietária do guard.
    void marcarDoente();

private:
    IWhisperPool* pool_ = nullptr;
    int slot_idx_       = -1;
    void* ctx_          = nullptr;
    bool movido_        = false;
    bool doente_        = false;
};

/**
 * @brief Port: contrato do pool de contextos Whisper.
 *
 * Camada: Foundation | ISP: 5 métodos (limite).
 * Implementado por: WhisperContextPool (backend).
 */
class IWhisperPool {
public:
    virtual ~IWhisperPool() = default;

    // Tenta adquirir um slot. Retorna nullopt se timeout_ms expirar sem slot disponível.
    virtual std::optional<ContextGuard> acquire(int timeout_ms = 100) = 0;
    virtual void liberarSlot(int slot_idx, bool saudavel) = 0;
    virtual int  capacidade()  const = 0;
    virtual int  disponivel()  const = 0;
    virtual bool saudavel()    const = 0;
};

#endif // IWHISPERPOOL_HPP
