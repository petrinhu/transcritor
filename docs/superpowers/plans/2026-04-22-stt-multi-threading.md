# STT Multi-Threading Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Integrar `WhisperContextPool` ao `MotorWhisper` para inferências STT paralelas (1–4 contextos conforme VRAM), sem alterar `IMotorTranscricao` nem `Foundation`.

**Architecture:** `MotorWhisper` passa a ter `IWhisperPool* pool_` (non-owning) e `unique_ptr<WhisperContextPool> ownedPool_` (dono quando auto-criado em `carregarModelo()`). `transcrever()` usa `pool_->acquire()` — thread-safe, sem mutex global. Cada `QtConcurrent::run()` de Foundation roda em slot exclusivo.

**Tech Stack:** C++23, whisper.cpp, moodycamel::BlockingConcurrentQueue (ID-110), Qt6, QtTest.

---

## Mapa de Arquivos

| Operação | Arquivo | Responsabilidade |
|---|---|---|
| Modificar | `include/backend/motor_whisper.hpp` | Novo construtor de injeção + include IWhisperPool |
| Modificar | `src/backend/motor_whisper.cpp` | Refactor de Impl, 5 métodos + mutex para segmentos |
| Modificar | `tests/test_motor_whisper.cpp` | 5 novos testes TDD (pool injection) |
| Modificar | `TODO.md` | ID-111 → ✅ |

**Não alterar:** `IMotorTranscricao.hpp`, `foundation.cpp`, `IWhisperPool.hpp`, `whisper_context_pool.*`, `detector_gpu.*`

---

## Task 1: Atualizar header — construtor de injeção

**Files:**
- Modify: `include/backend/motor_whisper.hpp`

- [ ] **Step 1: Ler o header atual**

```bash
cat include/backend/motor_whisper.hpp
```

- [ ] **Step 2: Adicionar include e construtor de injeção**

Substituir o conteúdo de `include/backend/motor_whisper.hpp` por:

```cpp
#ifndef MOTOR_WHISPER_HPP
#define MOTOR_WHISPER_HPP

#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IWhisperPool.hpp"
#include <vector>
#include <memory>
#include <optional>

/**
 * @brief Adapter: implementação concreta de IMotorTranscricao via whisper.cpp
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT usando whisper.cpp
 * Depende de: IMotorTranscricao (port definido em Foundation)
 */
class MotorWhisper : public IMotorTranscricao {
public:
    MotorWhisper();
    // Construtor de injeção para testes: pool pré-criado, carregarModelo() valida path.
    explicit MotorWhisper(IWhisperPool* pool_injetado);
    ~MotorWhisper() override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>& amostras,
        const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    // Métodos extras do adapter (não expostos pela interface)
    void descarregarModelo();
    std::optional<QString> transcreverArquivo(
        const QString& caminhoArquivo,
        const QString& idioma = "pt");
    std::vector<std::pair<int64_t, QString>> obterSegmentos() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};

#endif // MOTOR_WHISPER_HPP
```

- [ ] **Step 3: Verificar que compila (ainda sem implementação)**

```bash
cd build && cmake --build . --target transcritor_core 2>&1 | tail -20
```

Esperado: erro de linker sobre `MotorWhisper(IWhisperPool*)` não definido — normal, implementação vem na Task 3.
Se houver erros de compilação de *header* (não linker), corrija antes de avançar.

- [ ] **Step 4: Commit**

```bash
git add include/backend/motor_whisper.hpp
git commit -m "feat(motor_whisper): adiciona construtor de injeção IWhisperPool"
```

---

## Task 2: Escrever testes RED

**Files:**
- Modify: `tests/test_motor_whisper.cpp`

Os 5 novos testes usam `WhisperContextPool({nullptr})` — nenhum modelo real necessário.
`whisper_full()` NUNCA é chamado nos testes novos (ou áudio é vazio, ou pool está esgotado).

- [ ] **Step 1: Adicionar include do pool ao topo do arquivo**

No início de `tests/test_motor_whisper.cpp`, após `#include "backend/motor_whisper.hpp"`, adicionar:

```cpp
#include "backend/whisper_context_pool.hpp"
```

- [ ] **Step 2: Adicionar os 5 novos testes dentro da classe `TestMotorWhisper`**

Inserir após o teste `tdd_promptVazioResetaSemCrash` (último teste existente), antes do `};` de fechamento:

```cpp
    // ─── Pool Integration (ID-111) ────────────────────────────────────────────

    // Pool injetado saudável → modeloCarregado() true
    void tdd_modeloCarregadoComPoolInjetado() {
        WhisperContextPool pool({nullptr});   // 1 slot, saudável
        MotorWhisper motor(&pool);
        QVERIFY(motor.modeloCarregado());
    }

    // Áudio vazio com pool: acquire + retorno antecipado → slot devolvido
    void tdd_transcreverAudioVazioComPoolDevolveSLot() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QCOMPARE(pool.disponivel(), 1);

        auto res = motor.transcrever({});     // vazio → acquire + early return
        QVERIFY(res.has_value());
        QCOMPARE(res->texto, QString(""));
        QCOMPARE(pool.disponivel(), 1);       // slot devolvido pelo guard
    }

    // Pool esgotado → acquire expira → transcrever retorna nullopt
    void tdd_transcreverTimeoutRetornaNullopt() {
        WhisperContextPool pool({nullptr});   // 1 slot
        MotorWhisper motor(&pool);
        {
            auto guardExterno = pool.acquire(100);  // segura o único slot
            QVERIFY(guardExterno.has_value());
            QCOMPARE(pool.disponivel(), 0);

            // transcrever tentará acquire por 100ms; pool vazio → nullopt
            auto res = motor.transcrever({1.0f});
            QVERIFY(!res.has_value());
        } // guardExterno liberado aqui
        QCOMPARE(pool.disponivel(), 1);
    }

    // backendAtivo() continua válido após refactor com pool injetado
    void tdd_backendAtivoComPoolInjetado() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QString backend = motor.backendAtivo();
        bool valido = backend.contains("CPU") || backend.contains("CUDA")
                   || backend.contains("Vulkan") || backend.contains("Metal");
        QVERIFY2(valido, qPrintable("Backend inválido: " + backend));
    }

    // descarregarModelo() com pool injetado não deleta o pool (não é dono)
    void tdd_descarregarComPoolInjetadoNaoCrasha() {
        WhisperContextPool pool({nullptr});
        {
            MotorWhisper motor(&pool);
            motor.descarregarModelo();
            QVERIFY(!motor.modeloCarregado());
        } // motor destruído — pool NÃO deve ser liberado aqui
        QCOMPARE(pool.disponivel(), 1); // pool intacto
    }
```

- [ ] **Step 3: Compilar e rodar para ver RED**

```bash
cd build && cmake --build . --target tests_whisper 2>&1 | tail -10
./bin/tests_whisper 2>&1 | tail -20
```

Esperado: falhas em `tdd_modeloCarregadoComPoolInjetado` e os demais novos testes.
Os testes antigos (`testeEstadoInicial`, etc.) devem continuar passando.

- [ ] **Step 4: Commit**

```bash
git add tests/test_motor_whisper.cpp
git commit -m "test(motor_whisper): testes RED para pool integration ID-111"
```

---

## Task 3: Implementar MotorWhisper com pool (GREEN)

**Files:**
- Modify: `src/backend/motor_whisper.cpp`

Esta é a tarefa principal. Substitui o conteúdo completo do arquivo.

- [ ] **Step 1: Substituir src/backend/motor_whisper.cpp**

```cpp
#include "backend/motor_whisper.hpp"
#include "backend/whisper_context_pool.hpp"
#include "middleware/detector_gpu.hpp"
#include <QDebug>
#include <QFile>
#include <vector>
#include <string>
#include <mutex>
#include "whisper.h"

// ── Impl (pimpl) ─────────────────────────────────────────────────────────────

struct MotorWhisper::Impl {
    IWhisperPool*                          pool      = nullptr;  // non-owning
    std::unique_ptr<WhisperContextPool>    ownedPool;            // dono quando auto-criado
    whisper_full_params                    params_;              // template; copiado por chamada
    std::string                            promptBuffer_;        // template; copiado por chamada
    std::vector<std::pair<int64_t,QString>> segmentos;
    std::mutex                             segmentos_mutex;
    QString                                backend = "CPU";

    Impl() {
        params_ = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        params_.print_progress   = false;
        params_.print_special    = false;
        params_.print_realtime   = false;
        params_.print_timestamps = true;
        params_.translate        = false;
        params_.no_context       = true;
        params_.single_segment   = false;
        params_.max_tokens       = 0;
        params_.audio_ctx        = 0;

        DetectorGPU detector;
        backend = detector.getNomeBackend();
    }
};

// ── Construtores ──────────────────────────────────────────────────────────────

MotorWhisper::MotorWhisper()
    : pimpl_(std::make_unique<Impl>()) {}

MotorWhisper::MotorWhisper(IWhisperPool* pool_injetado)
    : pimpl_(std::make_unique<Impl>())
{
    pimpl_->pool = pool_injetado;
}

MotorWhisper::~MotorWhisper() = default;

// ── carregarModelo ────────────────────────────────────────────────────────────

bool MotorWhisper::carregarModelo(const QString& caminhoModelo) {
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qCritical() << "MotorWhisper: Caminho do modelo inválido:" << caminhoModelo;
        return false;
    }

    // Construtor de injeção: pool já definido; apenas validamos path
    if (pimpl_->pool)
        return pimpl_->pool->saudavel();

    // Construtor default: cria o pool agora com base na VRAM disponível
    descarregarModelo();

    DetectorGPU detector;
    const int vram_mb   = static_cast<int>(detector.getVramDisponivel());
    const int modelo_mb = static_cast<int>(QFile(caminhoModelo).size() / (1024 * 1024));

    pimpl_->ownedPool = std::make_unique<WhisperContextPool>(
        caminhoModelo.toStdString(), vram_mb, modelo_mb);
    pimpl_->pool = pimpl_->ownedPool.get();

    const bool ok = pimpl_->pool->saudavel();
    if (ok)
        qDebug() << "MotorWhisper: Pool criado —"
                 << pimpl_->pool->capacidade() << "slots. Backend:" << backendAtivo();
    else
        qCritical() << "MotorWhisper: Falha ao criar pool de contextos Whisper";
    return ok;
}

// ── descarregarModelo ─────────────────────────────────────────────────────────

void MotorWhisper::descarregarModelo() {
    pimpl_->pool = nullptr;
    pimpl_->ownedPool.reset();          // WhisperContextPool::~dtor faz whisper_free por slot
    std::lock_guard lock(pimpl_->segmentos_mutex);
    pimpl_->segmentos.clear();
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorWhisper::modeloCarregado() const {
    return pimpl_->pool && pimpl_->pool->saudavel();
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<MotorWhisper::ResultadoTranscricao> MotorWhisper::transcrever(
    const std::vector<float>& amostras,
    const QString& idioma)
{
    if (!modeloCarregado()) {
        qWarning() << "MotorWhisper: transcrever chamado sem modelo carregado";
        return std::nullopt;
    }

    // Adquire slot do pool — bloqueante até timeout_ms
    auto guard = pimpl_->pool->acquire(/*timeout_ms=*/100);
    if (!guard) {
        qWarning() << "MotorWhisper: timeout ao adquirir slot do pool";
        return std::nullopt;
    }

    // Retorno rápido para áudio vazio (guard liberado pelo destrutor ao retornar)
    if (amostras.empty())
        return ResultadoTranscricao{"", 1.0f};

    auto* ctx = static_cast<whisper_context*>(guard->ctxRaw());

    // Cópias locais — thread-safe: cada chamada tem sua própria stack
    std::string localIdioma  = idioma.toStdString();
    std::string localPrompt  = pimpl_->promptBuffer_;
    auto        localParams  = pimpl_->params_;
    localParams.language       = localIdioma.c_str();
    localParams.initial_prompt = localPrompt.empty() ? nullptr : localPrompt.c_str();

    if (whisper_full(ctx, localParams, amostras.data(),
                     static_cast<int>(amostras.size())) != 0) {
        guard->marcarDoente();
        qCritical() << "MotorWhisper: Falha na inferência whisper_full";
        return std::nullopt;
    }

    // Coleta resultados do contexto local ao slot
    std::vector<std::pair<int64_t, QString>> segmentosLocais;
    QString textoCompleto;
    float   somaProbabilidade      = 0.0f;
    int     totalSegmentosComTexto = 0;

    const int n_segmentos = whisper_full_n_segments(ctx);
    for (int i = 0; i < n_segmentos; ++i) {
        const char* texto = whisper_full_get_segment_text(ctx, i);

        float probAcumulada = 0.0f;
        const int n_tokens = whisper_full_n_tokens(ctx, i);
        for (int j = 0; j < n_tokens; ++j)
            probAcumulada += whisper_full_get_token_p(ctx, i, j);
        const float prob = (n_tokens > 0)
            ? (probAcumulada / static_cast<float>(n_tokens)) : 0.0f;

        const int64_t t0  = whisper_full_get_segment_t0(ctx, i) * 10;
        QString       seg = QString::fromUtf8(texto).trimmed();
        segmentosLocais.emplace_back(t0, seg);

        if (!seg.isEmpty()) {
            if (!textoCompleto.isEmpty()) textoCompleto += " ";
            textoCompleto     += seg;
            somaProbabilidade += prob;
            ++totalSegmentosComTexto;
        }
    }

    const float confiancaMedia = (totalSegmentosComTexto > 0)
        ? (somaProbabilidade / static_cast<float>(totalSegmentosComTexto))
        : 1.0f;

    {
        std::lock_guard lock(pimpl_->segmentos_mutex);
        pimpl_->segmentos = std::move(segmentosLocais);
    }

    return ResultadoTranscricao{textoCompleto, confiancaMedia};
}

// ── obterSegmentos ────────────────────────────────────────────────────────────

std::vector<std::pair<int64_t, QString>> MotorWhisper::obterSegmentos() const {
    std::lock_guard lock(pimpl_->segmentos_mutex);
    return pimpl_->segmentos;
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorWhisper::backendAtivo() const {
    return pimpl_->backend;
}

// ── definirPromptInicial ──────────────────────────────────────────────────────

void MotorWhisper::definirPromptInicial(const QString& prompt) {
    if (prompt.isEmpty())
        pimpl_->promptBuffer_.clear();
    else
        pimpl_->promptBuffer_ = prompt.toStdString();
    qDebug() << "MotorWhisper: Prompt inicial configurado.";
}
```

- [ ] **Step 2: Compilar transcritor_core**

```bash
cd build && cmake --build . --target transcritor_core 2>&1 | tail -20
```

Esperado: compilação sem erros. Se houver erro de include (moodycamel não encontrado),
verificar que `${moodycamel_SOURCE_DIR}` está em `include_directories` no CMakeLists.txt raiz.

- [ ] **Step 3: Rodar todos os testes do MotorWhisper**

```bash
cd build && cmake --build . --target tests_whisper 2>&1 | tail -5
./bin/tests_whisper 2>&1
```

Esperado:
```
PASS   : TestMotorWhisper::testeEstadoInicial()
PASS   : TestMotorWhisper::testeSegmentosIniciaisVazios()
...
PASS   : TestMotorWhisper::tdd_modeloCarregadoComPoolInjetado()
PASS   : TestMotorWhisper::tdd_transcreverAudioVazioComPoolDevolveSLot()
PASS   : TestMotorWhisper::tdd_transcreverTimeoutRetornaNullopt()
PASS   : TestMotorWhisper::tdd_backendAtivoComPoolInjetado()
PASS   : TestMotorWhisper::tdd_descarregarComPoolInjetadoNaoCrasha()
Totals: 24 passed, 0 failed, 0 skipped
```

Se `tdd_transcreverTimeoutRetornaNullopt` falhar com "esperava nullopt mas retornou valor":
verificar que o guard externo é criado ANTES de chamar `motor.transcrever()`.

- [ ] **Step 4: Rodar suite completa para detectar regressões**

```bash
cd build && ctest --output-on-failure 2>&1 | tail -30
```

Esperado: todos os testes existentes continuam passando.

- [ ] **Step 5: Commit**

```bash
git add src/backend/motor_whisper.cpp
git commit -m "feat(motor_whisper): integra WhisperContextPool — STT multi-threading ID-111"
```

---

## Task 4: Finalizar — TODO.md e verificação final

**Files:**
- Modify: `TODO.md`

- [ ] **Step 1: Atualizar TODO.md — ID-111 → ✅**

No `TODO.md`, localizar a linha do ID-111 e atualizar:
- Coluna Status: `❌` → `✅`
- Coluna Estado Auditado: `Design complete (ID-112 blocks)` → `✅ SÓLIDO`

- [ ] **Step 2: Build completo final**

```bash
cd build && cmake --build . 2>&1 | tail -10
```

Esperado: zero erros de compilação.

- [ ] **Step 3: Rodar tests_whisper e tests_whisper_context_pool juntos**

```bash
cd build && ./bin/tests_whisper && ./bin/tests_whisper_context_pool
```

Esperado: ambos com `0 failed`.

- [ ] **Step 4: Commit final**

```bash
git add TODO.md
git commit -m "chore: ID-111 concluído — STT Multi-Threading via WhisperContextPool"
```

---

## Notas de Implementação

**Por que `segmentos_mutex`?**
`obterSegmentos()` e `transcrever()` podem ser chamados de threads diferentes (Foundation usa
`QtConcurrent`). O mutex protege a escrita em `pimpl_->segmentos` ao fim de cada inferência.
`whisper_full` em si é seguro pois opera num `whisper_context*` exclusivo do slot.

**Por que cópias locais em `transcrever()`?**
`pimpl_->params_` e `pimpl_->promptBuffer_` são shared state. Sem cópias locais, duas chamadas
simultâneas escreveriam em `params_.language` ao mesmo tempo — corrida de dados silenciosa.
Copiar um `whisper_full_params` (struct de ~200 bytes) é O(1) e elimina o problema.

**Timeout de 100ms:**
Se todos os slots estiverem ocupados e o timeout expirar, `transcrever()` retorna `nullopt`.
`Foundation::processarAudio()` já trata `nullopt` silenciosamente (`if (res.has_value() && ...)`).
Em CPU-only, há sempre 1 slot disponível — sem competição.

**`transcreverArquivo()`:**
Declarado no header mas não implementado neste PR — comportamento inalterado (não afeta ID-111).
