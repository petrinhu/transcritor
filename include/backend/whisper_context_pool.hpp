#pragma once

#include "foundation/IWhisperPool.hpp"
#include <atomic>
#include <blockingconcurrentqueue.h>
#include <optional>
#include <string>
#include <vector>

struct whisper_context;

struct ContextSlot {
    whisper_context* ctx = nullptr;
    bool saudavel = true;
};

/**
 * @brief Adapter: pool RAII de whisper_context* com fila lock-free.
 *
 * Camada: Backend
 * Usa índices int na fila (não ponteiros) — evita problema ABA.
 * Slots alocados no construtor; recriação lazy em liberarSlot().
 */
class WhisperContextPool : public IWhisperPool {
public:
    // Produção — cria contextos reais via whisper_init_from_file.
    // forcar_cpu=true: cria os contextos com use_gpu=false (whisper roda na CPU),
    // independentemente de haver GPU. Necessário para o fallback de VRAM (modelo
    // grande em GPU pequena) e para a opção "Usar na CPU" da UI (ID-306).
    WhisperContextPool(const std::string& modelo_path, int vram_mb, int modelo_mb,
                       bool forcar_cpu = false);

    // Testes — aceita contextos pré-alocados (nullptr válido para testes sem modelo).
    // const ref (passedByValue): o ctor só copia os ponteiros para slots_, não move
    // nem armazena o vetor — não há ganho em receber por valor.
    explicit WhisperContextPool(const std::vector<whisper_context*>& contextos_injetados);

    ~WhisperContextPool() override;

    std::optional<ContextGuard> acquire(int timeout_ms = 100) override;
    void liberarSlot(int slot_idx, bool saudavel) override;
    int capacidade() const override;
    int disponivel() const override;
    bool saudavel() const override;

    // Calcula quantos contextos cabem na VRAM disponível (testável sem modelo)
    static int calcularCapacidade(int vram_mb, int modelo_mb);

private:
    std::string modelo_path_;
    bool use_gpu_ = false;
    std::vector<ContextSlot> slots_;
    moodycamel::BlockingConcurrentQueue<int> fila_;
    std::atomic<int> disponivel_{0};
};
