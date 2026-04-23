# AliasMap LRU Cache (ID-114) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Interpor `AliasMapLRUCache` entre UI e `GerenciadorBanco` para servir `QMap<QString,QString>` de aliases por sessão a partir de RAM (O(1) hit) em vez de repetir queries SQLite + decriptações AES-256-GCM.

**Architecture:** Write-through cache de 20 slots granularidade-sessão: leitura com lazy-load, escrita persiste no banco E atualiza cache atomicamente, zeroing LGPD obrigatório na evicção e destruição. Dois novos ports Foundation (`IAliasMapCache`, `IRepositorioAliasMap`), um adapter middleware (`AliasMapLRUCache`), herança adicionada a `GerenciadorBanco`. Foundation, UI e `gerenciador_banco.cpp` são inalterados.

**Tech Stack:** C++23, Qt6 (QMap/QString), std::unordered_map + std::list (LRU O(1)), std::mutex, QtTest (testes sem banco real).

---

## Mapa de Arquivos

| Arquivo | Operação | Responsabilidade |
|---|---|---|
| `include/foundation/IRepositorioAliasMap.hpp` | Criar | Port DB: 3 métodos (carregarAliasMap, salvarAlias, atualizarAlias) |
| `include/foundation/IAliasMapCache.hpp` | Criar | Port cache: 3 métodos (buscarMapa, escreverAlias, invalidarSessao) |
| `include/middleware/alias_map_lru_cache.hpp` | Criar | Header do adapter LRU |
| `src/middleware/alias_map_lru_cache.cpp` | Criar | Implementação LRU com zeroing LGPD |
| `include/backend/gerenciador_banco.hpp` | Modificar | Adicionar `: public IRepositorioAliasMap` + `override` nos 3 métodos + include |
| `tests/test_alias_map_lru_cache.cpp` | Criar | 7 testes TDD com FakeRepositorioAlias em memória |
| `CMakeLists.txt` | Modificar | Adicionar source + headers novos |
| `tests/CMakeLists.txt` | Modificar | Adicionar target `tests_alias_map_lru_cache` |
| `TODO.md` | Modificar | ID-114 para concluido |

---

## Task 1: Ports IAliasMapCache e IRepositorioAliasMap + Herança GerenciadorBanco

**Files:**
- Create: `include/foundation/IRepositorioAliasMap.hpp`
- Create: `include/foundation/IAliasMapCache.hpp`
- Modify: `include/backend/gerenciador_banco.hpp`

- [ ] **Step 1: Criar IRepositorioAliasMap.hpp**

```cpp
// include/foundation/IRepositorioAliasMap.hpp
#ifndef IREPOSITORIO_ALIAS_MAP_HPP
#define IREPOSITORIO_ALIAS_MAP_HPP

#include <QMap>
#include <QString>

/**
 * @brief Port: operacoes de persistencia do AliasMap (falante_id -> display_name).
 *
 * Camada: Foundation | ISP: 3 metodos.
 * Implementado por: GerenciadorBanco (backend).
 * Usado por: AliasMapLRUCache (middleware) para leitura/escrita transparente.
 */
class IRepositorioAliasMap {
public:
    virtual ~IRepositorioAliasMap() = default;

    virtual QMap<QString, QString> carregarAliasMap(int sessaoId) = 0;
    virtual bool salvarAlias(int sessaoId,
                             const QString& falanteId,
                             const QString& displayName) = 0;
    virtual bool atualizarAlias(int sessaoId,
                                const QString& falanteId,
                                const QString& novoNome) = 0;
};

#endif // IREPOSITORIO_ALIAS_MAP_HPP
```

- [ ] **Step 2: Criar IAliasMapCache.hpp**

```cpp
// include/foundation/IAliasMapCache.hpp
#ifndef IALIAS_MAP_CACHE_HPP
#define IALIAS_MAP_CACHE_HPP

#include <QMap>
#include <QString>

/**
 * @brief Port: cache de aliases falante_id -> display_name por sessao.
 *
 * Camada: Foundation | ISP: 3 metodos.
 * Implementado por: AliasMapLRUCache (middleware).
 * Consumido por: UI (ListaFalantes, JanelaPrincipal) -- injetado em IDs 27-29.
 *
 * Write-through: escreverAlias persiste no repo E atualiza cache.
 * LGPD: display_name e PII -- implementacao deve zerar na evicao e destruicao.
 */
class IAliasMapCache {
public:
    virtual ~IAliasMapCache() = default;

    // Retorna mapa completo da sessao. Load-on-demand se ausente do cache.
    virtual QMap<QString, QString> buscarMapa(int sessaoId) = 0;

    // Write-through: persiste no repositorio E atualiza o cache.
    virtual void escreverAlias(int sessaoId,
                               const QString& falanteId,
                               const QString& nome) = 0;

    // Remove sessao do cache (zeroing LGPD). Proximo buscarMapa recarrega do repo.
    virtual void invalidarSessao(int sessaoId) = 0;
};

#endif // IALIAS_MAP_CACHE_HPP
```

- [ ] **Step 3: Modificar gerenciador_banco.hpp -- adicionar heranca e include**

Adicionar apos `#include "foundation/IDerivadorChave.hpp"`:
```cpp
#include "foundation/IRepositorioAliasMap.hpp"
```

Alterar declaracao da classe de:
```cpp
class GerenciadorBanco : public QObject, public IRepositorioSessao, public IRepositorioSegmentos {
```
Para:
```cpp
class GerenciadorBanco : public QObject,
                         public IRepositorioSessao,
                         public IRepositorioSegmentos,
                         public IRepositorioAliasMap {
```

Adicionar `override` nos 3 metodos AliasMap existentes (secao `// -- AliasMap (ID-16)`):
```cpp
bool                    salvarAlias(int sessaoId, const QString& falanteId,
                                    const QString& displayName) override;
bool                    atualizarAlias(int sessaoId, const QString& falanteId,
                                       const QString& novoNome) override;
QMap<QString, QString>  carregarAliasMap(int sessaoId) override;
```

- [ ] **Step 4: Verificar compilacao**

```bash
cmake --build build --parallel 2>&1 | tail -10
```

Esperado: build limpo, zero erros, zero warnings novos.

- [ ] **Step 5: Commit**

```bash
git add include/foundation/IRepositorioAliasMap.hpp \
        include/foundation/IAliasMapCache.hpp \
        include/backend/gerenciador_banco.hpp
git commit -m "feat(ID-114): ports IAliasMapCache + IRepositorioAliasMap; GerenciadorBanco herda IRepositorioAliasMap

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 2: Stub de AliasMapLRUCache + Testes RED + CMakeLists

**Files:**
- Create: `include/middleware/alias_map_lru_cache.hpp`
- Create: `src/middleware/alias_map_lru_cache.cpp` (stub)
- Create: `tests/test_alias_map_lru_cache.cpp`
- Modify: `CMakeLists.txt`
- Modify: `tests/CMakeLists.txt`

- [ ] **Step 1: Criar header alias_map_lru_cache.hpp**

```cpp
// include/middleware/alias_map_lru_cache.hpp
#pragma once
#include "foundation/IAliasMapCache.hpp"
#include "foundation/IRepositorioAliasMap.hpp"
#include <QMap>
#include <QString>
#include <list>
#include <mutex>
#include <unordered_map>

/**
 * @brief Cache LRU de 20 slots para aliases falante_id -> display_name por sessao.
 *
 * Camada: Middleware | Implementa: IAliasMapCache
 * Write-through: escreverAlias persiste no IRepositorioAliasMap antes de cachear.
 * LGPD: _zerarEntrada() zera display_names (PII) antes de qualquer remocao.
 */
class AliasMapLRUCache : public IAliasMapCache {
public:
    explicit AliasMapLRUCache(IRepositorioAliasMap* repo);
    ~AliasMapLRUCache() override;

    QMap<QString, QString> buscarMapa(int sessaoId) override;
    void escreverAlias(int sessaoId,
                       const QString& falanteId,
                       const QString& nome) override;
    void invalidarSessao(int sessaoId) override;

    int tamanho() const;  // numero de sessoes no cache (para testes)

private:
    // Insere sessao no cache, evictando LRU se necessario. Requer lock.
    void _inserir(int sessaoId, QMap<QString, QString> mapa);
    // Zera PII e remove sessao do cache + lista. Requer lock.
    void _zerarEntrada(int sessaoId);

    static constexpr int kCapacidade = 20;

    IRepositorioAliasMap*                          repo_;
    std::unordered_map<int, QMap<QString,QString>> cache_;
    std::list<int>                                 ordem_;   // front = mais recente
    mutable std::mutex                             mutex_;
};
```

- [ ] **Step 2: Criar alias_map_lru_cache.cpp stub**

```cpp
// src/middleware/alias_map_lru_cache.cpp  -- STUB (substituir na Task 3)
#include "middleware/alias_map_lru_cache.hpp"

AliasMapLRUCache::AliasMapLRUCache(IRepositorioAliasMap* repo) : repo_(repo) {}
AliasMapLRUCache::~AliasMapLRUCache() {}
QMap<QString, QString> AliasMapLRUCache::buscarMapa(int /*s*/) { return {}; }
void AliasMapLRUCache::escreverAlias(int /*s*/, const QString&, const QString&) {}
void AliasMapLRUCache::invalidarSessao(int /*s*/) {}
int AliasMapLRUCache::tamanho() const { return 0; }
void AliasMapLRUCache::_inserir(int, QMap<QString,QString>) {}
void AliasMapLRUCache::_zerarEntrada(int) {}
```

- [ ] **Step 3: Criar tests/test_alias_map_lru_cache.cpp com FakeRepositorioAlias e 7 testes**

```cpp
// tests/test_alias_map_lru_cache.cpp
#include <QtTest/QtTest>
#include <QMap>
#include <QString>
#include <map>
#include "foundation/IRepositorioAliasMap.hpp"
#include "middleware/alias_map_lru_cache.hpp"

// Fake sem SQLite: armazena aliases em memoria e conta chamadas ao repositorio.
struct FakeRepositorioAlias : public IRepositorioAliasMap {
    std::map<int, QMap<QString,QString>> dados;
    int carregarCount  = 0;
    int salvarCount    = 0;
    int atualizarCount = 0;

    QMap<QString,QString> carregarAliasMap(int sessaoId) override {
        ++carregarCount;
        auto it = dados.find(sessaoId);
        return (it != dados.end()) ? it->second : QMap<QString,QString>{};
    }
    bool salvarAlias(int sessaoId, const QString& falanteId,
                     const QString& nome) override {
        ++salvarCount;
        dados[sessaoId][falanteId] = nome;
        return true;
    }
    bool atualizarAlias(int sessaoId, const QString& falanteId,
                        const QString& nome) override {
        ++atualizarCount;
        dados[sessaoId][falanteId] = nome;
        return true;
    }
};

class AliasMapLRUCacheTest : public QObject {
    Q_OBJECT

private slots:

    void tdd_missCarregaDoRepositorio() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"MEDICO", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        QMap<QString,QString> mapa = cache.buscarMapa(1);

        QCOMPARE(fake.carregarCount, 1);
        QCOMPARE(mapa["MEDICO"], QString("Dr. Silva"));
    }

    void tdd_hitNaoChamaBanco() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"MEDICO", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        cache.buscarMapa(1);  // miss -> carrega
        cache.buscarMapa(1);  // hit -> nao chama banco

        QCOMPARE(fake.carregarCount, 1);
    }

    void tdd_escreverAliasGravaNoRepo() {
        FakeRepositorioAlias fake;
        AliasMapLRUCache cache(&fake);

        cache.escreverAlias(1, "PACIENTE_1", "Maria");

        QCOMPARE(fake.salvarCount, 1);
        QCOMPARE(fake.dados[1]["PACIENTE_1"], QString("Maria"));
    }

    void tdd_escreverAliasAtualizaCache() {
        FakeRepositorioAlias fake;
        AliasMapLRUCache cache(&fake);

        cache.escreverAlias(1, "MEDICO", "Dr. Costa");

        // buscarMapa deve servir do cache -- nao deve chamar carregarAliasMap
        QMap<QString,QString> mapa = cache.buscarMapa(1);
        QCOMPARE(fake.carregarCount, 0);
        QCOMPARE(mapa["MEDICO"], QString("Dr. Costa"));
    }

    void tdd_invalidarForcaRecarga() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"MEDICO", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        cache.buscarMapa(1);       // miss -> carrega (carregarCount = 1)
        cache.invalidarSessao(1);  // remove do cache
        cache.buscarMapa(1);       // miss novamente -> carrega (carregarCount = 2)

        QCOMPARE(fake.carregarCount, 2);
    }

    void tdd_evicaoLRUQuandoCapacidadeExcedida() {
        FakeRepositorioAlias fake;
        for (int i = 0; i <= 20; ++i)
            fake.dados[i] = {{"FALANTE", QString::number(i)}};
        AliasMapLRUCache cache(&fake);

        // Carrega sessoes 0..19 em ordem: sessao 0 fica como LRU (back da lista)
        for (int i = 0; i < 20; ++i)
            cache.buscarMapa(i);
        QCOMPARE(cache.tamanho(), 20);
        QCOMPARE(fake.carregarCount, 20);

        // Acessa sessao 20 -> capacidade excedida -> evicta sessao 0
        cache.buscarMapa(20);
        QCOMPARE(cache.tamanho(), 20);

        // Sessao 0 foi evictada: proximo acesso deve chamar repositorio
        int countAntes = fake.carregarCount;
        cache.buscarMapa(0);
        QCOMPARE(fake.carregarCount, countAntes + 1);
    }

    void tdd_acessoRecentePreventeEvicao() {
        FakeRepositorioAlias fake;
        for (int i = 0; i <= 20; ++i)
            fake.dados[i] = {{"FALANTE", QString::number(i)}};
        AliasMapLRUCache cache(&fake);

        // Carrega sessoes 0..19: sessao 0 fica como LRU (back)
        for (int i = 0; i < 20; ++i)
            cache.buscarMapa(i);

        // Re-acessa sessao 0 -> move para frente -> sessao 1 vira nova LRU
        cache.buscarMapa(0);

        // Acessa sessao 20 -> evicta sessao 1 (nova LRU), nao sessao 0
        cache.buscarMapa(20);

        // Sessao 1 foi evictada -> vai ao repo
        int countAntes = fake.carregarCount;
        cache.buscarMapa(1);
        QCOMPARE(fake.carregarCount, countAntes + 1);

        // Sessao 0 ainda esta no cache -> NAO vai ao repo
        int countAntes2 = fake.carregarCount;
        cache.buscarMapa(0);
        QCOMPARE(fake.carregarCount, countAntes2);
    }
};

QTEST_MAIN(AliasMapLRUCacheTest)
#include "test_alias_map_lru_cache.moc"
```

- [ ] **Step 4: Modificar CMakeLists.txt**

No bloco `set(SOURCES ...)`, secao `# Middleware`, adicionar apos a ultima linha de middleware:
```cmake
    src/middleware/alias_map_lru_cache.cpp
```

No bloco `set(HEADERS ...)`, adicionar:
```cmake
    include/foundation/IAliasMapCache.hpp
    include/foundation/IRepositorioAliasMap.hpp
    include/middleware/alias_map_lru_cache.hpp
```

- [ ] **Step 5: Modificar tests/CMakeLists.txt**

Apos a linha `add_test_exec(tests_whisper_context_pool test_whisper_context_pool.cpp)`, adicionar:
```cmake
# AliasMapLRUCache: cache LRU 20-slot write-through com zeroing LGPD (ID-114)
add_test_exec(tests_alias_map_lru_cache test_alias_map_lru_cache.cpp)
```

- [ ] **Step 6: Build e verificar compilacao**

```bash
cmake --build build --parallel 2>&1 | tail -10
```

Esperado: build limpo, zero erros.

- [ ] **Step 7: Rodar testes e verificar que FALHAM (RED)**

```bash
cd build && ctest --output-on-failure -R tests_alias_map_lru_cache
```

Esperado: 7 FAIL. Os stubs retornam `{}` e `0`.

- [ ] **Step 8: Commit**

```bash
cd ..
git add include/middleware/alias_map_lru_cache.hpp \
        src/middleware/alias_map_lru_cache.cpp \
        tests/test_alias_map_lru_cache.cpp \
        CMakeLists.txt \
        tests/CMakeLists.txt
git commit -m "test(ID-114): 7 testes RED AliasMapLRUCache + stub compilavel

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 3: Implementacao AliasMapLRUCache (GREEN)

**Files:**
- Modify: `src/middleware/alias_map_lru_cache.cpp` (implementacao completa)

- [ ] **Step 1: Substituir stub pela implementacao completa**

Substituir todo `src/middleware/alias_map_lru_cache.cpp` por:

```cpp
#include "middleware/alias_map_lru_cache.hpp"

AliasMapLRUCache::AliasMapLRUCache(IRepositorioAliasMap* repo)
    : repo_(repo) {}

AliasMapLRUCache::~AliasMapLRUCache() {
    std::lock_guard<std::mutex> lock(mutex_);
    // PII: zeroing best-effort em todos os display_names antes de destruir
    for (auto& [id, mapa] : cache_)
        for (auto& nome : mapa)
            nome.fill(QChar(0));
    cache_.clear();
    ordem_.clear();
}

QMap<QString, QString> AliasMapLRUCache::buscarMapa(int sessaoId) {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = cache_.find(sessaoId);
    if (it != cache_.end()) {
        // Hit: move sessao para frente (mais recente)
        ordem_.remove(sessaoId);
        ordem_.push_front(sessaoId);
        return it->second;
    }
    // Miss: carrega do repositorio e insere no cache
    QMap<QString,QString> mapa = repo_->carregarAliasMap(sessaoId);
    _inserir(sessaoId, std::move(mapa));
    return cache_.at(sessaoId);
}

void AliasMapLRUCache::escreverAlias(int sessaoId,
                                      const QString& falanteId,
                                      const QString& nome) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Decide salvar vs atualizar baseado na presenca no cache
    bool existeNoCache = cache_.count(sessaoId) &&
                         cache_.at(sessaoId).contains(falanteId);
    bool ok = existeNoCache
        ? repo_->atualizarAlias(sessaoId, falanteId, nome)
        : repo_->salvarAlias(sessaoId, falanteId, nome);
    if (!ok) return;  // erro de DB: nao cacheia dado nao persistido

    if (cache_.count(sessaoId)) {
        // Sessao ja no cache: atualiza entrada e move para frente
        cache_[sessaoId][falanteId] = nome;
        ordem_.remove(sessaoId);
        ordem_.push_front(sessaoId);
    } else {
        // Sessao ausente: insere com apenas este par (sem carregar o restante)
        QMap<QString,QString> mapa;
        mapa[falanteId] = nome;
        _inserir(sessaoId, std::move(mapa));
    }
}

void AliasMapLRUCache::invalidarSessao(int sessaoId) {
    std::lock_guard<std::mutex> lock(mutex_);
    _zerarEntrada(sessaoId);
}

int AliasMapLRUCache::tamanho() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return static_cast<int>(cache_.size());
}

void AliasMapLRUCache::_inserir(int sessaoId, QMap<QString, QString> mapa) {
    // Evicta o slot menos recentemente usado se estiver na capacidade maxima
    if (static_cast<int>(cache_.size()) >= kCapacidade) {
        int evict = ordem_.back();
        _zerarEntrada(evict);   // PII: zeroing obrigatorio antes de remover
    }
    cache_[sessaoId] = std::move(mapa);
    ordem_.push_front(sessaoId);
}

void AliasMapLRUCache::_zerarEntrada(int sessaoId) {
    auto it = cache_.find(sessaoId);
    if (it == cache_.end()) return;
    // PII: zeroing best-effort dos display_names antes de liberar memoria
    for (auto& nome : it->second)
        nome.fill(QChar(0));
    cache_.erase(it);
    ordem_.remove(sessaoId);   // O(n), n <= 20 -- aceitavel
}
```

- [ ] **Step 2: Rodar os 7 testes e verificar GREEN**

```bash
cmake --build build --parallel 2>&1 | tail -5
cd build && ctest --output-on-failure -R tests_alias_map_lru_cache
```

Esperado: todos os 7 testes `Passed`.

- [ ] **Step 3: Commit**

```bash
cd ..
git add src/middleware/alias_map_lru_cache.cpp
git commit -m "feat(ID-114): AliasMapLRUCache -- LRU 20 slots write-through, LGPD zeroing

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```

---

## Task 4: Build Completo + Regressao + TODO

**Files:**
- Modify: `TODO.md`

- [ ] **Step 1: Build completo e todos os testes**

```bash
cmake --build build --parallel 2>&1 | tail -10
cd build && ctest --output-on-failure 2>&1 | tail -20
```

Esperado: build limpo, todos os testes existentes passando, `tests_alias_map_lru_cache` com 7 `Passed`.

- [ ] **Step 2: Atualizar TODO.md ID-114**

Localizar linha com `| **114** |` e substituir pelo conteudo abaixo (mantendo o mesmo formato de colunas):

Status muda de `| ❌ |` para `| ✅ |` e o comentario final muda de `Design complete (blocks ID-26,27,28,29)` para `IAliasMapCache + IRepositorioAliasMap ports; AliasMapLRUCache LRU-20 write-through; LGPD zeroing na evicao e dtor; 7 TDD tests verdes; wiring UI em IDs 27-29`.

- [ ] **Step 3: Commit final**

```bash
git add TODO.md
git commit -m "feat(ID-114): marca concluido -- AliasMapLRUCache completo, 7 testes verdes

Co-Authored-By: Claude Sonnet 4.6 <noreply@anthropic.com>"
```
