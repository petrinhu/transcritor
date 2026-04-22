# WhisperContextPool (ID-110) — Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Criar um pool RAII de `whisper_context*` com fila lock-free que permite múltiplas inferências Whisper concorrentes sem contenção.

**Architecture:** `IWhisperPool` (port em foundation) define a interface; `WhisperContextPool` (adapter em backend) implementa com `moodycamel::BlockingConcurrentQueue<int>` de índices de slots. `ContextGuard` é RAII move-only definido junto ao port — usa `IWhisperPool*` para chamar `liberarSlot()` no destrutor, evitando dependência circular.

**Tech Stack:** C++23, moodycamel::concurrentqueue v1.0.4 (header-only, FetchContent), whisper.cpp (já no projeto), QtTest.

---

## Mapa de Arquivos

| Operação | Arquivo | Responsabilidade |
|----------|---------|-----------------|
| Criar | `include/foundation/IWhisperPool.hpp` | Port: interface pura + ContextGuard RAII |
| Criar | `include/backend/whisper_context_pool.hpp` | Adapter: declaração WhisperContextPool |
| Criar | `src/backend/whisper_context_pool.cpp` | Implementação completa (pool + guard) |
| Criar | `tests/test_whisper_context_pool.cpp` | 8 testes TDD sem modelo real |
| Modificar | `CMakeLists.txt` (raiz) | FetchContent moodycamel + include dir |
| Modificar | `CMakeLists.txt` (raiz) | SOURCES + HEADERS do transcritor_core |
| Modificar | `tests/CMakeLists.txt` | add_test_exec para o novo teste |
| Modificar | `TODO.md` | ID-110 → ✅ |

---

## Task 1: FetchContent moodycamel

**Files:**
- Modify: `CMakeLists.txt` (após bloco whisper FetchContent, linha ~75)

- [ ] **Step 1: Adicionar FetchContent após `FetchContent_MakeAvailable(whisper)`**

```cmake
# -- moodycamel::concurrentqueue (header-only, lock-free MPMC queue) -----------
FetchContent_Declare(
    moodycamel
    GIT_REPOSITORY https://github.com/cameron314/concurrentqueue.git
    GIT_TAG        v1.0.4
)
FetchContent_MakeAvailable(moodycamel)
# Header-only: adiciona diretório de include diretamente
include_directories(${moodycamel_SOURCE_DIR})
```

- [ ] **Step 2: Verificar que CMake configura sem erros**

```bash
cd /path/to/build && cmake .. 2>&1 | grep -E "moodycamel|error|Error" | head -20
```

Esperado: `-- moodycamel already populated` ou `Fetching moodycamel...`, sem erros.

- [ ] **Step 3: Commit CMake**

```bash
git add CMakeLists.txt
git commit -m "build: FetchContent moodycamel v1.0.4 (header-only lock-free queue)"
```

---

## Task 2: IWhisperPool.hpp — Port + ContextGuard

**Files:**
- Create: `include/foundation/IWhisperPool.hpp`

`ContextGuard` e `IWhisperPool` vivem no mesmo header. `ContextGuard` usa `IWhisperPool*`
(não o concreto) — evita dependência circular. `void*` para o ctx isola `whisper.h` da
camada foundation. Destrutor de `ContextGuard` chama `pool_->liberarSlot()`.

- [ ] **Step 1: Criar o header**

```cpp
// include/foundation/IWhisperPool.hpp
#ifndef IWHISPERPOOL_HPP
#define IWHISPERPOOL_HPP

#include <optional>

class IWhisperPool;

/**
 * @brief RAII handle para um slot do pool de contextos Whisper.
 * Construção exclusiva por IWhisperPool::acquire(). Move-only.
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
 * Camada: Foundation | ISP: 5 métodos (limite).
 */
class IWhisperPool {
public:
    virtual ~IWhisperPool() = default;

    virtual std::optional<ContextGuard> acquire(int timeout_ms = 100) = 0;
    virtual void liberarSlot(int slot_idx, bool saudavel) = 0;
    virtual int  capacidade()  const = 0;
    virtual int  disponivel()  const = 0;
    virtual bool saudavel()    const = 0;
};

#endif // IWHISPERPOOL_HPP
```

- [ ] **Step 2: Verificar compilação do header**

```bash
cd /path/to/build
echo '#include "foundation/IWhisperPool.hpp"' | g++ -std=c++23 -I../include -x c++ - -fsyntax-only 2>&1
```

Esperado: sem output (compilação silenciosa = ok).

---

## Task 3: whisper_context_pool.hpp — Adapter (declarações)

**Files:**
- Create: `include/backend/whisper_context_pool.hpp`

- [ ] **Step 1: Criar o header do adapter**

```cpp
// include/backend/whisper_context_pool.hpp
#ifndef WHISPER_CONTEXT_POOL_HPP
#define WHISPER_CONTEXT_POOL_HPP

#include "foundation/IWhisperPool.hpp"
#include <blockingconcurrentqueue.h>
#include <string>
#include <vector>
#include <atomic>

struct whisper_context;

struct ContextSlot {
    whisper_context* ctx = nullptr;
    bool saudavel = true;
};

class WhisperContextPool : public IWhisperPool {
public:
    WhisperContextPool(const std::string& modelo_path, int vram_mb, int modelo_mb);
    explicit WhisperContextPool(std::vector<whisper_context*> contextos_injetados);
    ~WhisperContextPool() override;

    std::optional<ContextGuard> acquire(int timeout_ms = 100) override;
    void liberarSlot(int slot_idx, bool saudavel) override;
    int  capacidade()  const override;
    int  disponivel()  const override;
    bool saudavel()    const override;

    static int calcularCapacidade(int vram_mb, int modelo_mb);

private:
    std::string modelo_path_;
    std::vector<ContextSlot> slots_;
    moodycamel::BlockingConcurrentQueue<int> fila_;
    std::atomic<int> disponivel_{0};
};

#endif // WHISPER_CONTEXT_POOL_HPP
```

---

## Task 4: Wire no CMakeLists.txt (SOURCES, HEADERS, tests)

**Files:**
- Modify: `CMakeLists.txt` (raiz) — SOURCES e HEADERS
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Adicionar src/backend/whisper_context_pool.cpp à lista SOURCES**

Na seção Backend:
```cmake
    src/backend/whisper_context_pool.cpp
```

- [ ] **Step 2: Adicionar headers à lista HEADERS**

Na seção `include/backend/`:
```cmake
    include/backend/whisper_context_pool.hpp
```

Na seção `include/foundation/`:
```cmake
    include/foundation/IWhisperPool.hpp
```

- [ ] **Step 3: Adicionar teste ao tests/CMakeLists.txt (antes de `enable_testing()`)**

```cmake
# WhisperContextPool: pool RAII de contextos Whisper (ID-110)
add_test_exec(tests_whisper_context_pool test_whisper_context_pool.cpp)
```

- [ ] **Step 4: Commit da estrutura do build**

```bash
git add CMakeLists.txt tests/CMakeLists.txt
git commit -m "build: wire whisper_context_pool into build system (ID-110)"
```

---

## Task 5: Testes RED — test_whisper_context_pool.cpp

**Files:**
- Create: `src/backend/whisper_context_pool.cpp` (stubs para compilar)
- Create: `tests/test_whisper_context_pool.cpp`

- [ ] **Step 1: Criar stubs em whisper_context_pool.cpp**

```cpp
// src/backend/whisper_context_pool.cpp  (stubs -- substituir na Task 6)
#include "backend/whisper_context_pool.hpp"

ContextGuard::ContextGuard(IWhisperPool*, int, void*) {}
ContextGuard::ContextGuard(ContextGuard&&) noexcept {}
ContextGuard& ContextGuard::operator=(ContextGuard&&) noexcept { return *this; }
ContextGuard::~ContextGuard() {}
void ContextGuard::marcarDoente() {}

WhisperContextPool::WhisperContextPool(const std::string&, int, int) {}
WhisperContextPool::WhisperContextPool(std::vector<whisper_context*>) {}
WhisperContextPool::~WhisperContextPool() {}
std::optional<ContextGuard> WhisperContextPool::acquire(int) { return std::nullopt; }
void WhisperContextPool::liberarSlot(int, bool) {}
int  WhisperContextPool::capacidade() const { return 0; }
int  WhisperContextPool::disponivel() const { return 0; }
bool WhisperContextPool::saudavel()   const { return false; }
int  WhisperContextPool::calcularCapacidade(int, int) { return 0; }
```

- [ ] **Step 2: Criar tests/test_whisper_context_pool.cpp**

```cpp
// tests/test_whisper_context_pool.cpp
#include <QtTest/QtTest>
#include "backend/whisper_context_pool.hpp"

class WhisperContextPoolTest : public QObject {
    Q_OBJECT

private slots:

    void tdd_capacidadeRefleteContextosInjetados() {
        WhisperContextPool pool({nullptr, nullptr});
        QCOMPARE(pool.capacidade(), 2);
    }

    void tdd_acquireRetornaGuardValido() {
        WhisperContextPool pool({nullptr});
        auto guard = pool.acquire(100);
        QVERIFY(guard.has_value());
    }

    void tdd_acquireEsgotaPool() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        QCOMPARE(pool.disponivel(), 0);
    }

    void tdd_releaseDevolveSlotsAoPool() {
        WhisperContextPool pool({nullptr});
        {
            auto guard = pool.acquire(100);
            QVERIFY(guard.has_value());
            QCOMPARE(pool.disponivel(), 0);
        }  // ContextGuard destruido aqui -- liberarSlot() chamado
        QCOMPARE(pool.disponivel(), 1);
    }

    void tdd_timeoutRetornaNullopt() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);  // esgota o unico slot
        QVERIFY(g1.has_value());
        auto g2 = pool.acquire(1);    // 1 ms -- deve expirar
        QVERIFY(!g2.has_value());
    }

    void tdd_marcarDoenteRecriaSemCrash() {
        WhisperContextPool pool({nullptr});
        {
            auto guard = pool.acquire(100);
            QVERIFY(guard.has_value());
            guard->marcarDoente();
        }  // liberarSlot(idx, false) -- seguro com ctx=nullptr
        QCOMPARE(pool.capacidade(), 1);
        auto g2 = pool.acquire(100);
        QVERIFY(g2.has_value());
    }

    void tdd_moveGuardNaoDoubleRelease() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        auto g2 = std::move(g1);          // g1 marcado como movido
        QVERIFY(g2.has_value());
        QCOMPARE(pool.disponivel(), 0);
        g2.reset();                       // optional reset -> ContextGuard dtor
        QCOMPARE(pool.disponivel(), 1);   // slot devolvido uma unica vez
    }

    void tdd_calcularCapacidadeVram() {
        // floor(6000/3000 * 0.8)=1  -> clamp(1,1,4)=1
        QCOMPARE(WhisperContextPool::calcularCapacidade(6000, 3000), 1);
        // floor(8000/3000 * 0.8)=2  -> clamp(2,1,4)=2
        QCOMPARE(WhisperContextPool::calcularCapacidade(8000, 3000), 2);
        // floor(1000/3000 * 0.8)=0  -> clamp(0,1,4)=1 (minimo)
        QCOMPARE(WhisperContextPool::calcularCapacidade(1000, 3000), 1);
        // floor(20000/3000 * 0.8)=5 -> clamp(5,1,4)=4 (maximo)
        QCOMPARE(WhisperContextPool::calcularCapacidade(20000, 3000), 4);
    }
};

QTEST_MAIN(WhisperContextPoolTest)
#include "test_whisper_context_pool.moc"
```

- [ ] **Step 3: Build e verificar RED**

```bash
cd /path/to/build
cmake --build . --target tests_whisper_context_pool 2>&1 | tail -20
./tests/tests_whisper_context_pool -v 2>&1
```

Esperado: compila sem erros. Em runtime, testes 1-8 FALHAM (stubs retornam valores errados). Se houver erros de compilação, corrigir antes de prosseguir.

---

## Task 6: Implementação GREEN — whisper_context_pool.cpp

**Files:**
- Modify: `src/backend/whisper_context_pool.cpp` (substituir stubs pela implementação real)

- [ ] **Step 1: Substituir conteúdo por implementação completa**

```cpp
// src/backend/whisper_context_pool.cpp
#include "backend/whisper_context_pool.hpp"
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
    if (modelo_mb <= 0) return 1;
    int n = static_cast<int>(
        std::floor((vram_mb / static_cast<double>(modelo_mb)) * 0.8));
    return std::clamp(n, 1, 4);
}

WhisperContextPool::WhisperContextPool(
    const std::string& modelo_path, int vram_mb, int modelo_mb)
    : modelo_path_(modelo_path)
{
    int cap = calcularCapacidade(vram_mb, modelo_mb);
    slots_.resize(cap);
    for (int i = 0; i < cap; ++i) {
        slots_[i].ctx = whisper_init_from_file(modelo_path_.c_str());
        slots_[i].saudavel = (slots_[i].ctx != nullptr);
        if (slots_[i].saudavel) {
            fila_.enqueue(i);
            ++disponivel_;
        }
    }
}

WhisperContextPool::WhisperContextPool(
    std::vector<whisper_context*> contextos_injetados)
{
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
    if (!got) return std::nullopt;
    --disponivel_;
    return ContextGuard(this, idx, static_cast<void*>(slots_[idx].ctx));
}

void WhisperContextPool::liberarSlot(int slot_idx, bool saudavel_flag) {
    if (!saudavel_flag) {
        whisper_free(slots_[slot_idx].ctx);  // trata nullptr com seguranca
        slots_[slot_idx].ctx = nullptr;
        if (!modelo_path_.empty())
            slots_[slot_idx].ctx =
                whisper_init_from_file(modelo_path_.c_str());
        slots_[slot_idx].saudavel = true;
    }
    ++disponivel_;
    fila_.enqueue(slot_idx);
}

int  WhisperContextPool::capacidade() const { return static_cast<int>(slots_.size()); }
int  WhisperContextPool::disponivel() const { return disponivel_.load(); }
bool WhisperContextPool::saudavel()   const { return disponivel_.load() > 0; }
```

- [ ] **Step 2: Build e executar testes (GREEN)**

```bash
cd /path/to/build
cmake --build . --target tests_whisper_context_pool 2>&1 | tail -10
./tests/tests_whisper_context_pool -v 2>&1
```

Saída esperada:
```
PASS   : WhisperContextPoolTest::tdd_capacidadeRefleteContextosInjetados()
PASS   : WhisperContextPoolTest::tdd_acquireRetornaGuardValido()
PASS   : WhisperContextPoolTest::tdd_acquireEsgotaPool()
PASS   : WhisperContextPoolTest::tdd_releaseDevolveSlotsAoPool()
PASS   : WhisperContextPoolTest::tdd_timeoutRetornaNullopt()
PASS   : WhisperContextPoolTest::tdd_marcarDoenteRecriaSemCrash()
PASS   : WhisperContextPoolTest::tdd_moveGuardNaoDoubleRelease()
PASS   : WhisperContextPoolTest::tdd_calcularCapacidadeVram()
Totals: 8 passed, 0 failed, 0 skipped
```

Se algum teste falhar, diagnosticar antes de prosseguir.

- [ ] **Step 3: Regressão — build completo**

```bash
cd /path/to/build && cmake --build . 2>&1 | grep -c "error:" ; echo "erros acima (0 = ok)"
```

Esperado: `0`.

---

## Task 7: Finalização — TODO.md + Commit

- [ ] **Step 1: Atualizar TODO.md**

Localize a linha ID-110 no TODO.md. Altere o Status para `✅` e o campo "Estado Auditado"
para `✅ SOLIDO` (ou a convenção atual da tabela).

- [ ] **Step 2: Commit final**

```bash
git add include/foundation/IWhisperPool.hpp \
        include/backend/whisper_context_pool.hpp \
        src/backend/whisper_context_pool.cpp \
        tests/test_whisper_context_pool.cpp \
        TODO.md
git commit -m "feat: ID-110 WhisperContextPool -- pool RAII de contextos Whisper

IWhisperPool port + WhisperContextPool adapter com BlockingConcurrentQueue.
ContextGuard RAII move-only com liberarSlot via interface.
8 testes passando sem modelo real; calcularCapacidade VRAM-based.

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Self-Review

**Spec coverage:** Todos os requisitos do spec têm task correspondente:
IWhisperPool (5 métodos ISP), ContextGuard move-only, BlockingConcurrentQueue de índices,
dois construtores, calcularCapacidade estático, acquire com timeout, liberarSlot com
recriação lazy, 8 testes sem modelo, FetchContent moodycamel v1.0.4.

**Consistência de tipos:** `ContextGuard` usa `IWhisperPool*` em todos os tasks.
`void*` para ctx na foundation; `whisper_context*` apenas no .cpp backend.
`disponivel_` é `std::atomic<int>`.

**Nenhum placeholder ou TBD.**
