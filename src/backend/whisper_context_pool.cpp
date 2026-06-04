#include "backend/whisper_context_pool.hpp"
#include "middleware/detector_gpu.hpp"
#include <whisper.h>
#include <algorithm>
#include <cmath>
#include <chrono>

// -- ContextGuard -----------------------------------------------------------

ContextGuard::ContextGuard(IWhisperPool* pool, int slot_idx, void* ctx)
    : pool_(pool), slot_idx_(slot_idx), ctx_(ctx) {}

ContextGuard::ContextGuard(ContextGuard&& other) noexcept
    : pool_(other.pool_)
    , slot_idx_(other.slot_idx_)
    , ctx_(other.ctx_)
    , movido_(false)
    , doente_(other.doente_)
{
    other.movido_ = true;
}

ContextGuard& ContextGuard::operator=(ContextGuard&& other) noexcept {
    if (this != &other) {
        if (pool_ && !movido_)
            pool_->liberarSlot(slot_idx_, !doente_);
        pool_     = other.pool_;
        slot_idx_ = other.slot_idx_;
        ctx_      = other.ctx_;
        doente_   = other.doente_;
        movido_   = false;
        other.movido_ = true;
    }
    return *this;
}

ContextGuard::~ContextGuard() {
    if (pool_ && !movido_)
        pool_->liberarSlot(slot_idx_, !doente_);
}

void ContextGuard::marcarDoente() { doente_ = true; }

// -- WhisperContextPool -----------------------------------------------------

int WhisperContextPool::calcularCapacidade(int vram_mb, int modelo_mb) {
    if (vram_mb <= 0 || modelo_mb <= 0) return 1;
    int n = static_cast<int>(
        std::floor((vram_mb / static_cast<double>(modelo_mb)) * 0.8));
    return std::clamp(n, 1, 4);
}

WhisperContextPool::WhisperContextPool(
    const std::string& modelo_path, int vram_mb, int modelo_mb)
    : modelo_path_(modelo_path)
{
    DetectorGPU detector;
    auto cparams = whisper_context_default_params();
    cparams.use_gpu = detector.temSuporteGpu();
    use_gpu_ = cparams.use_gpu;

    int cap = calcularCapacidade(vram_mb, modelo_mb);
    slots_.resize(cap);
    for (int i = 0; i < cap; ++i) {
        slots_[i].ctx = whisper_init_from_file_with_params(modelo_path_.c_str(), cparams);
        slots_[i].saudavel = (slots_[i].ctx != nullptr);
        if (slots_[i].saudavel) {
            fila_.enqueue(i);
            ++disponivel_;
        }
    }
}

WhisperContextPool::WhisperContextPool(
    const std::vector<whisper_context*>& contextos_injetados)
// modelo_path_ vazio: liberarSlot nao tentara recriar contextos injetados.
{
    use_gpu_ = false;
    slots_.resize(contextos_injetados.size());
    for (int i = 0; i < static_cast<int>(contextos_injetados.size()); ++i) {
        slots_[i].ctx = contextos_injetados[i];
        slots_[i].saudavel = true;
        fila_.enqueue(i);
        ++disponivel_;
    }
}

WhisperContextPool::~WhisperContextPool() {
    for (auto& slot : slots_)
        if (slot.ctx) {
            whisper_free(slot.ctx);
            slot.ctx = nullptr;
        }
}

std::optional<ContextGuard> WhisperContextPool::acquire(int timeout_ms) {
    int idx;
    bool got = fila_.wait_dequeue_timed(
        idx, std::chrono::microseconds(timeout_ms * 1000));
    // Acontece-antes garantido pelo moodycamel dequeue: slots_[idx] visível aqui.
    if (!got) return std::nullopt;
    --disponivel_;
    return ContextGuard(this, idx, static_cast<void*>(slots_[idx].ctx));
}

void WhisperContextPool::liberarSlot(int slot_idx, bool saudavel_flag) {
    if (!saudavel_flag) {
        if (slots_[slot_idx].ctx)
            whisper_free(slots_[slot_idx].ctx);
        slots_[slot_idx].ctx = nullptr;
        if (!modelo_path_.empty()) {
            auto cparams = whisper_context_default_params();
            cparams.use_gpu = use_gpu_;
            slots_[slot_idx].ctx =
                whisper_init_from_file_with_params(modelo_path_.c_str(), cparams);
        }
        slots_[slot_idx].saudavel = (slots_[slot_idx].ctx != nullptr);
    }
    if (slots_[slot_idx].saudavel) {
        fila_.enqueue(slot_idx);
        ++disponivel_;
    }
}

int  WhisperContextPool::capacidade() const { return static_cast<int>(slots_.size()); }
int  WhisperContextPool::disponivel() const { return disponivel_.load(); }
bool WhisperContextPool::saudavel()   const { return disponivel_.load() > 0; }
