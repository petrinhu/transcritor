# ID-130: IEngineFactory + EngineRegistry — Design Spec

**Data:** 2026-04-24
**Status:** Aprovado
**Dependências:** ID-00 (IMotorTranscricao), ID-01 (CMake), ID-08 (MotorWhisper)
**Desbloqueia:** ID-131 (FasterWhisper), ID-132 (Vosk), ID-133 (Parakeet), ID-134 (Qwen3ASR), ID-135 (Recomendador Wizard), ID-136 (HotSwap)

---

## Contexto

Foundation atualmente instancia `MotorWhisper` hardcoded em `inicializar()`. Com o multi-engine STT (decisão do usuário 2026-04-24), é necessário um mecanismo de seleção de engine em runtime sem acoplar Foundation a concretos.

---

## Decisões Arquiteturais

| Questão | Decisão | Razão |
|:---|:---|:---|
| Foundation recebe `IEngineFactory*` ou chama registry direto? | **Injeta via setter (DIP)** | Foundation deve depender apenas de abstrações; setter é consistente com `setRepositorioSegmentos` já existente |
| Engines se registram estaticamente ou via chamada explícita? | **Registro explícito em JanelaPrincipal** | Evita undefined behavior de static init order; grafo de dependências explícito |
| Interface: quantos métodos? | **3 métodos** | `criar` + `temEngine` + `listarEngines` — satisfaz ISP (≤5); Wizard usa `listarEngines` sem cast |

---

## Componentes

### `EngineMetadata` — struct valor puro

```cpp
// include/foundation/EngineMetadata.hpp
struct EngineMetadata {
    QString       key;         // "whisper", "faster-whisper", "vosk"
    QString       nomeDisplay; // "Whisper.cpp", "Faster-Whisper", "Vosk"
    QStringList   idiomas;     // {"pt-BR","en",...} — vazio = todos os idiomas
    int           vramMinMB;   // 0 = CPU-only
    QString       descricao;   // texto humano para Wizard recomendador
};
```

Não herda de QObject. `operator==` via `= default` (C++20). `Q_DECLARE_METATYPE` para uso em sinais Qt cross-thread se necessário.

### `IEngineFactory` — port (3 métodos)

```cpp
// include/foundation/IEngineFactory.hpp
class IEngineFactory {
public:
    virtual ~IEngineFactory() = default;
    virtual std::unique_ptr<IMotorTranscricao> criar(const QString& key) = 0;
    virtual bool temEngine(const QString& key) const = 0;
    virtual std::vector<EngineMetadata> listarEngines() const = 0;
};
```

### `EngineRegistry` — adapter concreto

```cpp
// include/backend/EngineRegistry.hpp
class EngineRegistry : public IEngineFactory {
public:
    using FactoryFn = std::function<std::unique_ptr<IMotorTranscricao>()>;

    void registrar(const QString& key, EngineMetadata meta, FactoryFn fn);

    // IEngineFactory
    std::unique_ptr<IMotorTranscricao> criar(const QString& key) override;
    bool temEngine(const QString& key) const override;
    std::vector<EngineMetadata> listarEngines() const override;

private:
    struct Entry { EngineMetadata meta; FactoryFn fn; };
    std::vector<Entry> entries_;
};
```

`criar()` retorna `nullptr` se key não registrada (sem throw). Caller verifica com `temEngine()` antes ou checa o retorno.

---

## Integração com Foundation

**Novo membro em `Foundation::Impl`:**
```cpp
IEngineFactory* engineFactory_ = nullptr;  // raw non-owning, ownership em JanelaPrincipal
```

**Novo setter público:**
```cpp
void Foundation::setEngineFactory(IEngineFactory* factory);
```

**`Foundation::inicializar()` — production path:**
```cpp
if (!pimpl_->motor) {
    if (pimpl_->engineFactory_) {
        QString key = QSettings{}.value(SK::kAiEngine, "whisper").toString();
        if (pimpl_->engineFactory_->temEngine(key)) {
            pimpl_->motor = pimpl_->engineFactory_->criar(key);
        } else {
            qWarning() << "Foundation: engine não registrado:" << key;
        }
    }
    // fallback: comportamento legado se factory não configurada
    if (!pimpl_->motor)
        pimpl_->motor = std::make_unique<MotorWhisper>();
}
```

O fallback preserva comportamento atual quando factory não está configurada — zero regressão em todos os testes existentes.

---

## Integração com JanelaPrincipal

```cpp
// JanelaPrincipal::JanelaPrincipal() — após criar Foundation:
pimpl_->engineRegistry = std::make_unique<EngineRegistry>();
pimpl_->engineRegistry->registrar(
    "whisper",
    EngineMetadata{"whisper", "Whisper.cpp", {"pt-BR","en","es","de","fr","it","ja","zh"},
                   2048, "Motor STT padrão — GPU via Vulkan, suporte a todos os idiomas Whisper"},
    [] { return std::make_unique<MotorWhisper>(); }
);
pimpl_->foundation->setEngineFactory(pimpl_->engineRegistry.get());
pimpl_->foundation->inicializar();
```

`Impl` de JanelaPrincipal ganha: `std::unique_ptr<EngineRegistry> engineRegistry;`

---

## Nova chave QSettings

```cpp
// include/utils/settings_keys.hpp
inline constexpr const char* kAiEngine = "ai/engine";  // default: "whisper"
```

Nenhum Wizard grava esta chave ainda (ID-135 fará isso). O default `"whisper"` garante comportamento idêntico ao atual.

---

## Error Handling

| Situação | Comportamento |
|:---|:---|
| Key não registrada | `temEngine()` → `false`; `inicializar()` loga warning + fallback MotorWhisper |
| `criar()` com key inexistente | retorna `nullptr`; `inicializar()` detecta e usa fallback |
| Exceção no ctor do engine | capturada pelo `try/catch` já existente em `inicializar()` |
| `setEngineFactory` não chamado | `engineFactory_` permanece `nullptr`; fallback hardcoded mantém comportamento atual |

---

## Testes (`tests/test_engine_registry.cpp`)

```
tdd_registrarECriar              — criar() após registrar retorna instância não-nula
tdd_temEngine_true               — temEngine() → true para engine registrado
tdd_temEngine_false              — temEngine() → false para engine ausente
tdd_listarEngines_metadata       — listarEngines() retorna metadata correta
tdd_criarKeyInexistente          — criar("inexistente") → nullptr, sem throw
tdd_registrarMultiplos           — 3 engines registrados, listar retorna 3
atdd_foundationUsaFactory        — Foundation + MockEngineFactory spy: verifica
                                   que criar() é chamado com key do SK::kAiEngine
```

`MockEngineFactory : public IEngineFactory` com spy em `tests/test_engine_registry.cpp`.

---

## Arquivos

### Novos
- `include/foundation/EngineMetadata.hpp`
- `include/foundation/IEngineFactory.hpp`
- `include/backend/EngineRegistry.hpp`
- `src/backend/engine_registry.cpp`
- `tests/test_engine_registry.cpp`

### Modificados
- `include/foundation/foundation.hpp` — `setEngineFactory()` + include
- `src/foundation/foundation.cpp` — `engineFactory_` em Impl, uso em `inicializar()`
- `include/utils/settings_keys.hpp` — `kAiEngine`
- `include/frontend/janela_principal.hpp` — `engineRegistry` em Impl
- `src/frontend/janela_principal.cpp` — registro do whisper + setEngineFactory
- `CMakeLists.txt` — `engine_registry.cpp` em SOURCES; nova suite de testes

---

## Invariantes

- `EngineRegistry` não é thread-safe — todos os `registrar()` devem ocorrer antes de qualquer `criar()` (garantido pela sequência de construção em JanelaPrincipal)
- `criar()` retorna `nullptr` em vez de lançar — caller é responsável por checar
- Ownership: JanelaPrincipal owna `EngineRegistry`; Foundation tem raw non-owning pointer — lifetime garantido porque JanelaPrincipal owna ambos
