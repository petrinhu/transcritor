# Design Spec — ID-111: STT Multi-Threading (WhisperContextPool → MotorWhisper)

**Data:** 2026-04-22
**Autor:** Petrus Silva Costa
**Status:** Aprovado — aguardando implementação

---

## 1. Contexto e Motivação

`MotorWhisper` atual possui um único `whisper_context*` e chama `whisper_full()` sequencialmente.
`Foundation::processarAudio()` já despacha cada segmento via `QtConcurrent::run()`, mas todas as
lambdas compartilham o mesmo contexto — corrida de dados silenciosa.

`WhisperContextPool` (ID-110) fornece 1-4 contextos thread-safe via fila lock-free. ID-111 integra
o pool ao MotorWhisper para inferências genuinamente paralelas sem alterar Foundation nem
IMotorTranscricao.

**CPU-only:** `calcularCapacidade(vram_mb=0, modelo_mb)` retorna 1 → pool de 1 slot → comportamento
sequencial idêntico ao atual. CUDA streams são gerenciados internamente pelo whisper.cpp por contexto;
não há código CUDA manual.

---

## 2. Arquitetura

### 2.1 Camadas

```
Backend
  └── MotorWhisper (adapter — IMotorTranscricao)
        ├── IWhisperPool* pool_                        (não-owning)
        ├── unique_ptr<WhisperContextPool> ownedPool_  (dono quando auto-criado)
        └── whisper_full_params params_                (template; cópia local por chamada)
```

Nenhuma alteração em:
- `IMotorTranscricao` (port Foundation)
- `Foundation` / `foundation.cpp`
- `IWhisperPool` / `WhisperContextPool` (ID-110)

### 2.2 Arquivos a criar/modificar

| Operação | Arquivo |
|---|---|
| Modificar | `include/backend/motor_whisper.hpp` |
| Modificar | `src/backend/motor_whisper.cpp` |
| Modificar | `tests/test_motor_whisper.cpp` |
| Modificar | `TODO.md` (ID-111 → ✅) |

---

## 3. Interface: MotorWhisper — Construtores

```cpp
// Produção: pool criado internamente em carregarModelo()
MotorWhisper();

// Testes: pool injetado; carregarModelo() valida apenas path
explicit MotorWhisper(IWhisperPool* pool_injetado);
```

Padrão idêntico ao ID-90 (GerenciadorBanco + IDerivadorChave):
- `ownedPool_` existe somente quando MotorWhisper criou o pool
- `pool_` aponta para `ownedPool_.get()` ou para o pool injetado
- Um único caminho de código em `transcrever()`

---

## 4. Mudanças por Método

### 4.1 carregarModelo(path)

```
Antes: whisper_init_from_file(path) → 1 contexto em ctx_

Depois (construtor default):
  1. Valida path (QFile::exists) — retorna false se inválido
  2. modelo_mb = QFile(path).size() / (1024*1024)
  3. vram_mb = static_cast<int>(DetectorGPU().getVramDisponivel())
  4. ownedPool_ = make_unique<WhisperContextPool>(path, vram_mb, modelo_mb)
  5. pool_ = ownedPool_.get()
  6. Retorna pool_->saudavel()

Depois (construtor com injeção):
  - Valida path (QFile::exists) — retorna false se inválido
  - pool_ já está definido; não cria contextos
  - Retorna pool_->saudavel()
```

### 4.2 transcrever(amostras, idioma)

Thread-safe: cópias locais por chamada evitam corrida de dados.

```cpp
std::optional<ResultadoTranscricao> MotorWhisper::transcrever(
    const std::vector<float>& amostras, const QString& idioma)
{
    if (!modeloCarregado()) return std::nullopt;
    if (amostras.empty()) return ResultadoTranscricao{"", 1.0f};

    auto guard = pool_->acquire(/*timeout_ms=*/100);
    if (!guard) return std::nullopt;   // pool ocupado — Foundation descarta silenciosamente

    auto* ctx = static_cast<whisper_context*>(guard->ctxRaw());

    // Cópias locais — thread-safe (cada chamada tem sua própria stack)
    std::string localIdioma = idioma.toStdString();
    std::string localPrompt = pimpl_->promptBuffer_;
    auto localParams        = pimpl_->params_;
    localParams.language       = localIdioma.c_str();
    localParams.initial_prompt = localPrompt.empty() ? nullptr : localPrompt.c_str();

    if (whisper_full(ctx, localParams, amostras.data(),
                     static_cast<int>(amostras.size())) != 0) {
        guard->marcarDoente();
        return std::nullopt;
    }

    // Coleta resultados de ctx (thread-local via guard)
    // ... mesmo código de extração de segmentos atual ...
    return ResultadoTranscricao{textoCompleto, confiancaMedia};
}
```

### 4.3 modeloCarregado()

```cpp
bool MotorWhisper::modeloCarregado() const {
    return pool_ && pool_->saudavel();
}
```

### 4.4 descarregarModelo()

```cpp
void MotorWhisper::descarregarModelo() {
    pool_ = nullptr;
    ownedPool_.reset();   // WhisperContextPool::~dtor libera whisper_free por slot
    pimpl_->segmentos.clear();
}
```

**Precondição:** não chamar `descarregarModelo()` enquanto `transcrever()` pode estar em execução
(pré-condição já existia implicitamente antes — não é regressão).

---

## 5. DetectorGPU — Sem Alteração

`DetectorGPU` já expõe `getVramDisponivel() const → qint64` (retorna MB, 0 se CPU-only).
`carregarModelo()` usa diretamente:

```cpp
DetectorGPU detector;
int vram_mb    = static_cast<int>(detector.getVramDisponivel());
int modelo_mb  = static_cast<int>(QFile(path).size() / (1024 * 1024));
ownedPool_ = std::make_unique<WhisperContextPool>(
    path.toStdString(), vram_mb, modelo_mb);
```

Nenhuma alteração em `DetectorGPU`, `detector_gpu.hpp` ou `detector_gpu.cpp`.

---

## 6. Plano de Testes (TDD — sem modelo real)

6 testes em `tests/test_motor_whisper.cpp` usando construtor de injeção:

| # | Nome | Verifica |
|---|---|---|
| 1 | `tdd_modeloCarregadoComPoolInjetado` | `modeloCarregado()` true com pool saudável |
| 2 | `tdd_transcreverRetornaNulloptSemModelo` | sem pool → nullopt |
| 3 | `tdd_transcreverAcquireELibera` | após transcrever, `disponivel()` volta a 1 |
| 4 | `tdd_transcreverTimeoutRetornaNullopt` | pool esgotado + timeout curto → nullopt |
| 5 | `tdd_backendAtivoPreservado` | `backendAtivo()` funciona após refactor |
| 6 | `tdd_carregarModeloComArquivoInexistente` | path inválido → false, sem pool criado |

Todos usam `WhisperContextPool({nullptr})` — whisper_full() nunca é chamado.
Testes existentes do test_motor_whisper.cpp são preservados.

---

## 7. Sequência de Implementação

1. `DetectorGPU::vramDisponivelMb()` (RED → GREEN)
2. `MotorWhisper` — novo header (construtor + membros de pool)
3. Testes RED (6 novos)
4. `MotorWhisper` — implementação (carregarModelo, transcrever, modeloCarregado, descarregarModelo)
5. GREEN — todos os 6 testes passando
6. Build completo — garantir que testes existentes não regridem
7. TODO.md ID-111 → ✅

---

## 8. Decisões Registradas

| Decisão | Alternativa Rejeitada | Razão |
|---|---|---|
| Pool criado em carregarModelo() | Pool injetado pelo exterior (Foundation) | Foundation não muda; MotorWhisper auto-contido |
| IMotorTranscricao inalterada | Interface assíncrona | YAGNI; Foundation já usa QtConcurrent externamente |
| Cópias locais de params por chamada | Mutex em params_ | Lock-free é mais performático; cópia de struct pequena |
| CUDA streams automáticos (whisper.cpp) | Streams manuais com prioridade | Sem código CUDA manual; funciona em CPU-only sem mudança |
| CPU-only → pool de 1 slot | Pool desabilitado em CPU | calcularCapacidade(0, X)=1; comportamento transparente |
| marcarDoente() em whisper_full falha | Sempre liberar saudável | Contexto corrompido → pool recria antes de devolver |
