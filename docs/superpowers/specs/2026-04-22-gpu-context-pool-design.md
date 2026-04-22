# Design Spec — ID-110: WhisperContextPool (GPU Context Pool)

**Data:** 2026-04-22
**Autores:** Petrus Silva Costa
**Status:** Aprovado — aguardando implementação

---

## 1. Contexto e Motivação

O `MotorWhisper` atual cria um único `whisper_context*` e processa áudio sequencialmente.
O bottleneck é a inferência na GPU: enquanto um segmento é transcrito, o pipeline inteiro aguarda.

**Problema:** com GPU de 6-8 GB e modelo large-v3 (~3 GB), há VRAM disponível para 1-2 contextos extras.
Usar essa VRAM permite overlap de inferências e reduz latência percebida.

**Solução:** `WhisperContextPool` — pool RAII com fila lock-free de índices de slots.

---

## 2. Arquitetura

### 2.1 Camadas e DIP

```
Foundation
  └── IWhisperPool (port — interface pura)
        └── WhisperContextPool (adapter — implementação concreta)
              ├── ContextGuard (RAII handle, move-only)
              ├── ContextSlot (struct: whisper_context* + bool saudavel)
              └── moodycamel::BlockingConcurrentQueue<int> (índices dos slots)
```

- `IWhisperPool` vive em `include/foundation/` — pertence à camada Foundation
- `WhisperContextPool` vive em `include/backend/` e `src/backend/` — adaptador de infra
- Foundation recebe `IWhisperPool*` (injeção de dependência), nunca cria o pool

### 2.2 Arquivos a criar/modificar

| Operação | Arquivo |
|----------|---------|
| Criar | `include/foundation/IWhisperPool.hpp` |
| Criar | `include/backend/whisper_context_pool.hpp` |
| Criar | `src/backend/whisper_context_pool.cpp` |
| Criar | `tests/test_whisper_context_pool.cpp` |
| Modificar | `CMakeLists.txt` (FetchContent moodycamel) |
| Modificar | `tests/CMakeLists.txt` (add_test_exec) |
| Modificar | `TODO.md` (ID-110 → ✅) |

---

## 3. Interface: IWhisperPool (Port)

```cpp
// include/foundation/IWhisperPool.hpp
#pragma once
#include <optional>
#include <cstdint>

class ContextGuard;  // forward declaration

class IWhisperPool {
public:
    virtual ~IWhisperPool() = default;

    // Retorna guard RAII ou nullopt se timeout
    virtual std::optional<ContextGuard> acquire(int timeout_ms = 100) = 0;

    // Número de slots no pool
    virtual int capacidade() const = 0;

    // Quantos slots estão livres no momento
    virtual int disponivel() const = 0;

    // true se pelo menos 1 slot está saudável
    virtual bool saudavel() const = 0;
};
```

**Decisão:** 4 métodos (ISP ≤ 5). `ContextGuard` é forward-declared na interface para não incluir whisper.h.

---

## 4. ContextGuard — RAII Handle (move-only)

```cpp
struct ContextSlot {
    whisper_context* ctx = nullptr;
    bool saudavel = true;
};

class ContextGuard {
public:
    // Construção apenas pelo pool
    ContextGuard(WhisperContextPool* pool, int slot_idx);

    // move-only: cópia proibida
    ContextGuard(ContextGuard&&) noexcept;
    ContextGuard& operator=(ContextGuard&&) noexcept;
    ContextGuard(const ContextGuard&) = delete;
    ContextGuard& operator=(const ContextGuard&) = delete;

    // Acesso ao contexto bruto
    whisper_context* ctx() const;

    // Marca slot como doente — destrutor vai recriar
    void marcarDoente();

    // Devolve slot ao pool; se doente, recria whisper_context* antes de devolver
    ~ContextGuard();

private:
    WhisperContextPool* pool_;
    int slot_idx_;
    bool movido_ = false;  // evita double-release após move
};
```

**Por que índices, não ponteiros?**
Usar `int` na fila (índice do slot) evita o problema ABA presente com ponteiros em filas lock-free.
O objeto `ContextSlot` real fica em `std::vector<ContextSlot>` imutável após construção do pool.

---

## 5. WhisperContextPool — Adapter

### 5.1 Construção

```
VRAM disponível → capacidade = clamp(floor(vram_mb / modelo_mb * 0.8), 1, 4)
```

- Razão 0.8: margem de segurança contra OOM durante pico de inferência
- Clamp mínimo 1: sempre funciona mesmo sem GPU (CPU-only)
- Clamp máximo 4: evita contenção excessiva de threads

**Dois construtores (para testabilidade):**
```
// Produção — cria contextos reais via whisper_init_from_file
WhisperContextPool(const std::string& modelo_path, int vram_mb, int modelo_mb);

// Testes — aceita contextos pré-alocados (pode ser {nullptr} para testes sem modelo)
WhisperContextPool(std::vector<whisper_context*> contextos_injetados);
```

### 5.2 Acquire com timeout

```
acquire(timeout_ms) → std::optional<ContextGuard>
  ├── BlockingConcurrentQueue::wait_dequeue_timed(idx, timeout_ms * 1000µs)
  ├── sucesso → retorna ContextGuard(this, idx)
  └── timeout → retorna std::nullopt
```

O chamador verifica `optional` antes de usar — sem exceptions, sem UB.

### 5.3 Destrutor do ContextGuard

```
~ContextGuard():
  if (saudavel):
    queue.enqueue(slot_idx_)      // devolve índice para fila
  else:
    whisper_free(slots[slot_idx_].ctx)
    slots[slot_idx_].ctx = whisper_init_from_file(modelo_path_)
    slots[slot_idx_].saudavel = true
    queue.enqueue(slot_idx_)      // devolve mesmo após recriação
```

Recriação lazy no destrutor: o thread de infra recria o contexto antes de liberar o slot —
nenhum outro consumidor recebe um slot inválido.

---

## 6. Integração com CMake

```cmake
# CMakeLists.txt raiz — FetchContent moodycamel
include(FetchContent)
FetchContent_Declare(
    moodycamel
    GIT_REPOSITORY https://github.com/cameron314/concurrentqueue.git
    GIT_TAG        v1.0.4
)
FetchContent_MakeAvailable(moodycamel)

# Linkar em transcritor_core
target_link_libraries(transcritor_core PRIVATE moodycamel)
```

`moodycamel::concurrentqueue` é header-only — `FetchContent_MakeAvailable` apenas baixa os headers.
Nenhuma compilação extra.

---

## 7. Plano de Testes (TDD — sem modelo real)

8 testes em `tests/test_whisper_context_pool.cpp` usando construtor de injeção:

| # | Nome | Verifica |
|---|------|----------|
| 1 | `tdd_capacidadeRefleteContextosInjetados` | `capacidade()` retorna N de contextos injetados |
| 2 | `tdd_acquireRetornaGuardValido` | `acquire(100)` com 1 slot → guard não-nulo |
| 3 | `tdd_acquireEsgotaPool` | adquirir todos os slots esgota o pool |
| 4 | `tdd_releaseDevolveSlotsAoPool` | destruir guard → `disponivel()` volta a 1 |
| 5 | `tdd_timeoutRetornaNullopt` | pool esgotado + `acquire(1ms)` → `std::nullopt` |
| 6 | `tdd_marcarDoenteRecriaSemCrash` | `marcarDoente()` + devolução não lança exceção |
| 7 | `tdd_moveGuardNaoDoubleRelease` | mover guard não devolve slot duas vezes |
| 8 | `tdd_calcularCapacidadeVram` | função estática: `calcularCapacidade(6000, 3000)` == 1 |

Todos usam `std::vector<whisper_context*>{nullptr}` como contexto injetado —
o pool não chama funções whisper em nenhum teste.

---

## 8. Sequência de Implementação

1. FetchContent moodycamel no CMakeLists.txt raiz
2. `IWhisperPool.hpp` (interface pura)
3. `whisper_context_pool.hpp` (declarações)
4. Testes RED — compilar, ver falhar
5. `whisper_context_pool.cpp` (implementação mínima)
6. GREEN — todos os 8 testes passando
7. REFACTOR — verificar thread-safety da recriação
8. Atualizar TODO.md ID-110 → ✅

---

## 9. Decisões Registradas

| Decisão | Alternativa Rejeitada | Razão |
|---------|-----------------------|-------|
| Índices int na fila | Ponteiros | Evita problema ABA em filas lock-free |
| Recriação no destrutor | Pool de gestão separado | RAII self-contained, sem fio solto |
| Clamp máximo 4 | Sem limite | Contenção alta com >4 threads |
| Timeout 100ms padrão | Blocking infinito | Permite o chamador reagir a timeout |
| Construtor de injeção | MockPool | Testa implementação real sem modelo |
| IWhisperPool em foundation/ | foundation/interfaces/ | Consistente com outros ports do projeto |
