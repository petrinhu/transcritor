# ID-130: IEngineFactory + EngineRegistry Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Implementar `IEngineFactory` + `EngineRegistry` para seleção de engine STT em runtime, desacoplando Foundation de concretos.

**Architecture:** `IEngineFactory` (3 métodos) é injetada em Foundation via `setEngineFactory()`. `EngineRegistry` implementa `IEngineFactory` e mantém um vetor de entries `{EngineMetadata, FactoryFn}`. JanelaPrincipal owna o registry, registra engines explicitamente e passa ponteiro não-owning para Foundation antes de `inicializar()`.

**Tech Stack:** C++23, Qt6, QtTest, Ninja/CMake

**Spec:** `docs/superpowers/specs/2026-04-24-engine-factory-registry-design.md`

---

## File Map

| Arquivo | Ação | Responsabilidade |
|:---|:---|:---|
| `include/foundation/EngineMetadata.hpp` | **Criar** | Struct valor puro com metadata de engine |
| `include/foundation/IEngineFactory.hpp` | **Criar** | Port: 3 métodos (criar, temEngine, listarEngines) |
| `include/backend/EngineRegistry.hpp` | **Criar** | Adapter concreto que implementa IEngineFactory |
| `src/backend/engine_registry.cpp` | **Criar** | Implementação de EngineRegistry |
| `tests/test_engine_registry.cpp` | **Criar** | 7 testes TDD + 1 ATDD de integração com Foundation |
| `include/utils/settings_keys.hpp` | **Modificar** | + `SK::kAiEngine` |
| `include/foundation/foundation.hpp` | **Modificar** | + `setEngineFactory()` + include de IEngineFactory |
| `src/foundation/foundation.cpp` | **Modificar** | + `engineFactory_` em Impl + uso em `inicializar()` |
| `src/frontend/janela_principal.cpp` | **Modificar** | + `engineRegistry` em Impl + registro de whisper + setEngineFactory |
| `CMakeLists.txt` | **Modificar** | + `engine_registry.cpp` em SOURCES |
| `tests/CMakeLists.txt` | **Modificar** | + nova suite `tests_engine_registry` |

---

## Task 1: EngineMetadata + IEngineFactory + SK::kAiEngine

**Files:**
- Create: `include/foundation/EngineMetadata.hpp`
- Create: `include/foundation/IEngineFactory.hpp`
- Modify: `include/utils/settings_keys.hpp`

- [ ] **Step 1.1: Criar EngineMetadata.hpp**

```cpp
// include/foundation/EngineMetadata.hpp
#pragma once
#include <QString>
#include <QStringList>

struct EngineMetadata {
    QString     key;
    QString     nomeDisplay;
    QStringList idiomas;       // vazio = suporta todos os idiomas
    int         vramMinMB = 0; // 0 = CPU-only, sem requisito de GPU
    QString     descricao;

    bool operator==(const EngineMetadata&) const = default;
};
```

- [ ] **Step 1.2: Criar IEngineFactory.hpp**

```cpp
// include/foundation/IEngineFactory.hpp
#pragma once
#include "foundation/EngineMetadata.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include <memory>
#include <vector>

/**
 * @brief Port: contrato de criação de engines STT.
 *
 * Camada: Foundation
 * Implementado por: EngineRegistry
 * ISP: 3 métodos — criar, verificar, listar.
 */
class IEngineFactory {
public:
    virtual ~IEngineFactory() = default;

    virtual std::unique_ptr<IMotorTranscricao> criar(const QString& key) = 0;
    virtual bool temEngine(const QString& key) const = 0;
    virtual std::vector<EngineMetadata> listarEngines() const = 0;
};
```

- [ ] **Step 1.3: Adicionar SK::kAiEngine em settings_keys.hpp**

Em `include/utils/settings_keys.hpp`, após `kAiModeloEcapa`, adicionar:

```cpp
inline constexpr const char* kAiEngine = "ai/engine";  // default: "whisper"
```

- [ ] **Step 1.4: Build de verificação**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ninja -j4 2>&1 | tail -5
```

Esperado: zero erros, todos targets linkados.

- [ ] **Step 1.5: Commit**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor
git add include/foundation/EngineMetadata.hpp \
        include/foundation/IEngineFactory.hpp \
        include/utils/settings_keys.hpp
git commit -m "feat(ID-130): EngineMetadata + IEngineFactory port + SK::kAiEngine"
```

---

## Task 2: EngineRegistry (TDD)

**Files:**
- Create: `include/backend/EngineRegistry.hpp`
- Create: `src/backend/engine_registry.cpp`
- Create: `tests/test_engine_registry.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 2.1: Adicionar engine_registry.cpp ao CMakeLists.txt principal**

Em `CMakeLists.txt`, dentro do bloco `set(SOURCES`, após `src/backend/whisper_context_pool.cpp`:

```cmake
    src/backend/engine_registry.cpp
```

- [ ] **Step 2.2: Adicionar target de teste ao tests/CMakeLists.txt**

Em `tests/CMakeLists.txt`, após a última linha `add_test_exec(tests_lista_falantes ...)`:

```cmake
add_test_exec(tests_engine_registry test_engine_registry.cpp)
```

(`add_test_exec` é a macro helper já definida no arquivo — aceita nome do target e arquivo fonte.)

- [ ] **Step 2.3: Criar arquivo de teste**

```cpp
// tests/test_engine_registry.cpp
#include <QtTest/QtTest>
#include <QCoreApplication>
#include <optional>

#include "backend/EngineRegistry.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/foundation.hpp"
#include "utils/settings_keys.hpp"

class MockMotorSTT : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>&, const QString&) override { return std::nullopt; }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "MockSTT"; }
};

class TestEngineRegistry : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_engine_registry");
    }

    void tdd_registrarECriar() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock","MockSTT",{},0,""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        auto motor = reg.criar("mock");
        QVERIFY2(motor != nullptr, "criar() deve retornar instancia nao-nula apos registrar");
        QCOMPARE(motor->backendAtivo(), QString("MockSTT"));
    }

    void tdd_temEngine_true() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock","MockSTT",{},0,""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        QVERIFY2(reg.temEngine("mock"), "temEngine deve retornar true para engine registrado");
    }

    void tdd_temEngine_false() {
        EngineRegistry reg;
        QVERIFY2(!reg.temEngine("ausente"), "temEngine deve retornar false para engine nao registrado");
    }

    void tdd_criarKeyInexistente() {
        EngineRegistry reg;
        auto motor = reg.criar("inexistente");
        QVERIFY2(motor == nullptr, "criar() com key inexistente deve retornar nullptr sem throw");
    }

    void tdd_listarEngines_metadata() {
        EngineRegistry reg;
        EngineMetadata meta{"mock", "MockSTT", {"pt-BR", "en"}, 1024, "Descricao mock"};
        reg.registrar("mock", meta, [] { return std::make_unique<MockMotorSTT>(); });

        auto lista = reg.listarEngines();
        QCOMPARE(static_cast<int>(lista.size()), 1);
        QCOMPARE(lista[0].key,         QString("mock"));
        QCOMPARE(lista[0].nomeDisplay, QString("MockSTT"));
        QCOMPARE(lista[0].vramMinMB,   1024);
        QVERIFY(lista[0].idiomas.contains("pt-BR"));
    }

    void tdd_registrarMultiplos() {
        EngineRegistry reg;
        reg.registrar("e1", EngineMetadata{"e1","E1",{},0,""}, [] { return std::make_unique<MockMotorSTT>(); });
        reg.registrar("e2", EngineMetadata{"e2","E2",{},0,""}, [] { return std::make_unique<MockMotorSTT>(); });
        reg.registrar("e3", EngineMetadata{"e3","E3",{},0,""}, [] { return std::make_unique<MockMotorSTT>(); });
        QCOMPARE(static_cast<int>(reg.listarEngines().size()), 3);
        QVERIFY(reg.temEngine("e1") && reg.temEngine("e2") && reg.temEngine("e3"));
    }

    void tdd_criarInstanciasFrescas() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock","MockSTT",{},0,""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        auto a = reg.criar("mock");
        auto b = reg.criar("mock");
        QVERIFY2(a.get() != b.get(), "criar() deve retornar instancias distintas a cada chamada");
    }

    void atdd_foundationUsaFactory() {
        class MockFactory : public IEngineFactory {
        public:
            QString ultimaKey;
            bool criarChamado = false;

            std::unique_ptr<IMotorTranscricao> criar(const QString& key) override {
                ultimaKey    = key;
                criarChamado = true;
                return std::make_unique<MockMotorSTT>();
            }
            bool temEngine(const QString& key) const override { return key == "test-engine"; }
            std::vector<EngineMetadata> listarEngines() const override { return {}; }
        };

        QSettings s;
        s.setValue(SK::kAiEngine, "test-engine");

        MockFactory factory;
        Foundation  foundation;
        foundation.setEngineFactory(&factory);
        foundation.inicializar();

        QVERIFY2(factory.criarChamado,
                 "Foundation::inicializar() deve chamar factory->criar() quando factory configurada");
        QCOMPARE(factory.ultimaKey, QString("test-engine"));

        s.remove(SK::kAiEngine);
    }
};

QTEST_MAIN(TestEngineRegistry)
#include "test_engine_registry.moc"
```

- [ ] **Step 2.4: Verificar falha de compilação (EngineRegistry ainda não existe)**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ninja tests/tests_engine_registry 2>&1 | grep "error:" | head -3
```

Esperado: erros sobre `EngineRegistry` não encontrado — confirma TDD (red).

- [ ] **Step 2.5: Criar EngineRegistry.hpp**

```cpp
// include/backend/EngineRegistry.hpp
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
 * Thread-safety: todos os registrar() devem ocorrer antes de qualquer criar().
 *                Garantido pela sequencia de construcao em JanelaPrincipal.
 */
class EngineRegistry : public IEngineFactory {
public:
    using FactoryFn = std::function<std::unique_ptr<IMotorTranscricao>()>;

    void registrar(const QString& key, EngineMetadata meta, FactoryFn fn);

    std::unique_ptr<IMotorTranscricao> criar(const QString& key) override;
    bool temEngine(const QString& key) const override;
    std::vector<EngineMetadata> listarEngines() const override;

private:
    struct Entry {
        EngineMetadata meta;
        FactoryFn      fn;
    };
    std::vector<Entry> entries_;
};
```

- [ ] **Step 2.6: Criar engine_registry.cpp**

```cpp
// src/backend/engine_registry.cpp
#include "backend/EngineRegistry.hpp"
#include <algorithm>

void EngineRegistry::registrar(const QString& key, EngineMetadata meta, FactoryFn fn) {
    meta.key = key;
    entries_.push_back({std::move(meta), std::move(fn)});
}

std::unique_ptr<IMotorTranscricao> EngineRegistry::criar(const QString& key) {
    auto it = std::find_if(entries_.begin(), entries_.end(),
        [&key](const Entry& e) { return e.meta.key == key; });
    if (it == entries_.end()) return nullptr;
    return it->fn();
}

bool EngineRegistry::temEngine(const QString& key) const {
    return std::any_of(entries_.begin(), entries_.end(),
        [&key](const Entry& e) { return e.meta.key == key; });
}

std::vector<EngineMetadata> EngineRegistry::listarEngines() const {
    std::vector<EngineMetadata> result;
    result.reserve(entries_.size());
    for (const auto& e : entries_)
        result.push_back(e.meta);
    return result;
}
```

- [ ] **Step 2.7: Rodar testes do registry (green)**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ninja -j4 2>&1 | tail -3
ctest -R tests_engine_registry --output-on-failure 2>&1 | tail -5
```

Esperado: 7 de 8 passando (atdd_foundationUsaFactory falhará até Task 3).

- [ ] **Step 2.8: Commit**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor
git add include/backend/EngineRegistry.hpp \
        src/backend/engine_registry.cpp \
        tests/test_engine_registry.cpp \
        CMakeLists.txt \
        tests/CMakeLists.txt
git commit -m "feat(ID-130): EngineRegistry + 8 testes TDD/ATDD (1 red — aguarda Foundation)"
```

---

## Task 3: Foundation Integration

**Files:**
- Modify: `include/foundation/foundation.hpp`
- Modify: `src/foundation/foundation.cpp`

- [ ] **Step 3.1: Adicionar include e setEngineFactory em foundation.hpp**

Em `include/foundation/foundation.hpp`, após `#include "foundation/IAliasMapCache.hpp"`:

```cpp
#include "foundation/IEngineFactory.hpp"
```

Na seção pública de acessores, após `IAudioCaptura* capturador() const;`:

```cpp
IGerenciadorModelos* gerenciadorModelos() const;
void setEngineFactory(IEngineFactory* factory);
```

- [ ] **Step 3.2: Adicionar engineFactory_ ao Impl em foundation.cpp**

Na struct `Foundation::Impl` (linha ~38 de `src/foundation/foundation.cpp`), após `bool ativa = false;`:

```cpp
IEngineFactory* engineFactory_ = nullptr;  // raw non-owning; ownership em JanelaPrincipal
```

- [ ] **Step 3.3: Implementar Foundation::setEngineFactory()**

Em `src/foundation/foundation.cpp`, após `Foundation::gerenciadorModelos()`:

```cpp
void Foundation::setEngineFactory(IEngineFactory* factory) {
    pimpl_->engineFactory_ = factory;
}
```

- [ ] **Step 3.4: Modificar Foundation::inicializar() para usar a factory**

Localizar em `src/foundation/foundation.cpp`:

```cpp
        if (!pimpl_->motor) {
            pimpl_->motor = std::make_unique<MotorWhisper>();
        }
```

Substituir por:

```cpp
        if (!pimpl_->motor) {
            if (pimpl_->engineFactory_) {
                QString key = QSettings{}.value(SK::kAiEngine, "whisper").toString();
                if (pimpl_->engineFactory_->temEngine(key)) {
                    pimpl_->motor = pimpl_->engineFactory_->criar(key);
                } else {
                    qWarning() << "Foundation: engine nao registrado:" << key
                               << "usando MotorWhisper como fallback";
                }
            }
            if (!pimpl_->motor)
                pimpl_->motor = std::make_unique<MotorWhisper>();
        }
```

- [ ] **Step 3.5: Rodar suite completa — todos os 23 testes devem passar**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ninja -j4 2>&1 | tail -3
ctest --output-on-failure -j4 2>&1 | tail -5
```

Esperado: `100% tests passed, 0 tests failed out of 23`

- [ ] **Step 3.6: Commit**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor
git add include/foundation/foundation.hpp src/foundation/foundation.cpp
git commit -m "feat(ID-130): Foundation::setEngineFactory + uso em inicializar()"
```

---

## Task 4: JanelaPrincipal Wiring

**Files:**
- Modify: `src/frontend/janela_principal.cpp`

- [ ] **Step 4.1: Adicionar includes em janela_principal.cpp**

No topo de `src/frontend/janela_principal.cpp`, após `#include "foundation/IQObjectAdapter.hpp"`:

```cpp
#include "backend/EngineRegistry.hpp"
```

Verificar se `#include "backend/motor_whisper.hpp"` já está presente; se não, adicionar também.

- [ ] **Step 4.2: Adicionar engineRegistry ao Impl struct**

No `struct JanelaPrincipal::Impl` (linha ~97), após `std::unique_ptr<Foundation> foundation;`:

```cpp
std::unique_ptr<EngineRegistry> engineRegistry;
```

- [ ] **Step 4.3: Registrar whisper e chamar setEngineFactory no construtor**

Em `JanelaPrincipal::JanelaPrincipal()`, imediatamente APÓS:
```cpp
pimpl_->foundation = std::make_unique<Foundation>(this);
```
e ANTES de:
```cpp
pimpl_->foundation->inicializar();
```

Inserir:

```cpp
pimpl_->engineRegistry = std::make_unique<EngineRegistry>();
pimpl_->engineRegistry->registrar(
    "whisper",
    EngineMetadata{
        "whisper",
        "Whisper.cpp",
        {"pt-BR", "en", "es", "de", "fr", "it", "ja", "zh"},
        2048,
        "Motor STT padrao — GPU via Vulkan, suporte a todos os idiomas Whisper"
    },
    [] { return std::make_unique<MotorWhisper>(); }
);
pimpl_->foundation->setEngineFactory(pimpl_->engineRegistry.get());
```

- [ ] **Step 4.4: Build e suite completa**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ninja -j4 2>&1 | tail -3
ctest --output-on-failure -j4 2>&1 | tail -5
```

Esperado: build limpo, `100% tests passed, 0 tests failed out of 23`

- [ ] **Step 4.5: Commit final**

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor
git add src/frontend/janela_principal.cpp
git commit -m "feat(ID-130): JanelaPrincipal registra MotorWhisper via EngineRegistry

Wiring completo: EngineRegistry owna JanelaPrincipal,
Foundation recebe IEngineFactory* nao-owning via setEngineFactory().
Base arquitetural para IDs 131-136.

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Verificacao Final

```bash
cd /home/petrus/IDrive/Documentos/projetos_dev/transcritor/build
ctest --output-on-failure -j4 2>&1 | tail -8
ldd transcritor | grep -i python || echo "OK: zero dependencia Python"
```

Esperado:
```
100% tests passed, 0 tests failed out of 23
OK: zero dependencia Python
```
