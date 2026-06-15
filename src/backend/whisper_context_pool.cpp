#include "backend/whisper_context_pool.hpp"
#include "backend/motor_whisper.hpp" // OVERHEAD_INFERENCIA_MB (fonte única — ID-305/307)
#include "middleware/detector_gpu.hpp"
#include <algorithm>
#include <chrono>
#include <whisper.h>

// -- ContextGuard -----------------------------------------------------------

ContextGuard::ContextGuard(IWhisperPool* pool, int slot_idx, void* ctx)
    : pool_(pool), slot_idx_(slot_idx), ctx_(ctx) {}

ContextGuard::ContextGuard(ContextGuard&& other) noexcept
    : pool_(other.pool_), slot_idx_(other.slot_idx_), ctx_(other.ctx_), movido_(false),
      doente_(other.doente_) {
    other.movido_ = true;
}

ContextGuard& ContextGuard::operator=(ContextGuard&& other) noexcept {
    if (this != &other) {
        if (pool_ && !movido_)
            pool_->liberarSlot(slot_idx_, !doente_);
        pool_ = other.pool_;
        slot_idx_ = other.slot_idx_;
        ctx_ = other.ctx_;
        doente_ = other.doente_;
        movido_ = false;
        other.movido_ = true;
    }
    return *this;
}

ContextGuard::~ContextGuard() {
    if (pool_ && !movido_)
        pool_->liberarSlot(slot_idx_, !doente_);
}

void ContextGuard::marcarDoente() {
    doente_ = true;
}

// -- WhisperContextPool -----------------------------------------------------

int WhisperContextPool::calcularCapacidade(int vram_mb, int modelo_mb) {
    if (vram_mb <= 0 || modelo_mb <= 0)
        return 1;
    // ── Fix do SIGSEGV/OOM (ID-307) ──────────────────────────────────────────────
    // CADA slot do pool carrega uma cópia COMPLETA do modelo na VRAM E aloca os buffers
    // de inferência (kv-cache + compute buffers ≈ OVERHEAD_INFERENCIA_MB por contexto).
    // A fórmula antiga `(vram/modelo)*0.8` contava só o tamanho do modelo e IGNORAVA o
    // overhead por slot → na RTX 3050 (4096MB) com medium (1533MB) dava floor(2.13)=2
    // slots: 2×1533 (modelo) + 2×~1500 (inferência) ≈ 6GB num device de 4GB → OOM no
    // 2º contexto → SIGSEGV dentro do ggml-vulkan.
    //
    // Custo por slot = modelo_mb + cota conservadora de overhead. ID-313: a decisão
    // GPU-vs-CPU migrou para o overhead PROPORCIONAL (PerfilEngine); mas aqui, para
    // dimensionar a CAPACIDADE do pool (quantos contextos cabem), manter uma cota
    // FIXA por slot é a escolha conservadora — errar para mais nunca estoura a VRAM.
    // Por isso o uso (deprecado para decisões novas) é intencional e silenciado.
    QT_WARNING_PUSH
    QT_WARNING_DISABLE_DEPRECATED
    const int custo_por_slot = modelo_mb + MotorWhisper::OVERHEAD_INFERENCIA_MB;
    QT_WARNING_POP
    int n = vram_mb / custo_por_slot; // divisão inteira: nunca superestima
    return std::clamp(n, 1, 4);
}

WhisperContextPool::WhisperContextPool(const std::string& modelo_path, int vram_mb, int modelo_mb,
                                       bool forcar_cpu)
    : modelo_path_(modelo_path) {
    DetectorGPU detector;
    auto cparams = whisper_context_default_params();
    // forcar_cpu vence a detecção: usado no fallback de VRAM (modelo grande + GPU pequena)
    // e na opção "Usar na CPU" da UI. Sem GPU detectada → CPU de qualquer forma.
    cparams.use_gpu = forcar_cpu ? false : detector.temSuporteGpu();
    use_gpu_ = cparams.use_gpu;

    // Em CPU a inferência é serial-pesada e os contextos competem por núcleos/RAM;
    // não há ganho em múltiplos slots. 1 slot evita estourar RAM com cópias do modelo.
    int cap = use_gpu_ ? calcularCapacidade(vram_mb, modelo_mb) : 1;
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

WhisperContextPool::WhisperContextPool(const std::vector<whisper_context*>& contextos_injetados)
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
    for (auto& slot : slots_) {
        // Só libera contextos SAUDÁVEIS. Um slot doente (whisper_full falhou, p.ex. OOM)
        // pode ter buffers Vulkan/Metal corrompidos — whisper_free crasharia dentro de
        // whisper_kv_cache_free. Vazamos o contexto doente deliberadamente (o processo
        // está encerrando esse pool de qualquer forma); a alternativa é o SIGSEGV.
        if (slot.ctx && slot.saudavel) {
            whisper_free(slot.ctx);
            slot.ctx = nullptr;
        }
    }
}

std::optional<ContextGuard> WhisperContextPool::acquire(int timeout_ms) {
    int idx;
    bool got = fila_.wait_dequeue_timed(idx, std::chrono::microseconds(timeout_ms * 1000));
    // Acontece-antes garantido pelo moodycamel dequeue: slots_[idx] visível aqui.
    if (!got)
        return std::nullopt;
    --disponivel_;
    return ContextGuard(this, idx, static_cast<void*>(slots_[idx].ctx));
}

void WhisperContextPool::liberarSlot(int slot_idx, bool saudavel_flag) {
    if (!saudavel_flag) {
        // ── Fix do SIGSEGV (ID-305) ──────────────────────────────────────────────
        // Um slot é marcado doente quando whisper_full FALHA — tipicamente OOM de VRAM,
        // onde a kv-cache não coube. Nesse estado o whisper_context fica parcialmente
        // inicializado: buffers Vulkan/Metal podem ter handles inválidos. Duas armadilhas:
        //
        //  1. whisper_free() sobre esse contexto crasha dentro de whisper_kv_cache_free
        //     (era a origem do coredump: ~ContextGuard → liberarSlot → whisper_free).
        //  2. Recriar o contexto AQUI (whisper_init_from_file_with_params) numa GPU já no
        //     limite de memória dispara OUTRO OOM e crasha de novo.
        //
        // Decisão robusta: APOSENTAR o slot doente. Não recriamos sob pressão de memória,
        // e o whisper_free é deixado para o destrutor do pool — que só roda quando o
        // MotorWhisper descarrega o modelo (fora do caminho de OOM da inferência). Vazar
        // um contexto até o fim de vida do pool é infinitamente preferível a um SIGSEGV
        // que mata todos os requests in-flight do worker QtConcurrent.
        //
        // O slot NÃO é reenfileirado: capacidade() permanece, disponivel() cai. Se todos
        // os slots adoecerem, saudavel()==false e o MotorWhisper passa a retornar nullopt
        // ("transcrição falhou") em vez de tentar usar um contexto morto.
        slots_[slot_idx].saudavel = false;
        return;
    }
    fila_.enqueue(slot_idx);
    ++disponivel_;
}

int WhisperContextPool::capacidade() const {
    return static_cast<int>(slots_.size());
}
int WhisperContextPool::disponivel() const {
    return disponivel_.load();
}
bool WhisperContextPool::saudavel() const {
    return disponivel_.load() > 0;
}
