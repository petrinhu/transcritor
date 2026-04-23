# Design Spec — ID-114: AliasMap LRU Cache Integration

**Data:** 2026-04-23
**Autor:** Petrus Silva Costa
**Status:** Aprovado — aguardando implementação

---

## 1. Contexto e Motivação

`GerenciadorBanco` expõe três métodos de alias:
- `salvarAlias(sessaoId, falanteId, nome)`
- `atualizarAlias(sessaoId, falanteId, nome)`
- `carregarAliasMap(sessaoId)` → `QMap<QString,QString>`

Cada chamada a `carregarAliasMap` abre uma query SQLite e decifra todos os aliases da sessão com AES-256-GCM via DEK. Em cenários de uso típicos (UI atualizando em tempo real durante transcrição), essa operação pode ser chamada repetidamente para a mesma sessão ativa.

`AliasMapLRUCache` (ID-114) interpõe um cache LRU de 20 slots entre a UI e o banco, eliminando leituras redundantes e decriptações desnecessárias — sem alterar `GerenciadorBanco`, `Foundation` ou as interfaces de transcrição.

**Granularidade:** um slot = um `QMap<QString,QString>` completo de uma sessão (não aliases individuais). Padrão natural: a UI sempre carrega todos os aliases de uma sessão de uma vez.

---

## 2. Arquitetura

### 2.1 Camadas

```
Foundation layer:
  IAliasMapCache          (port — 3 métodos, ISP)
  IRepositorioAliasMap    (port — 3 métodos, ISP)

Middleware layer:
  AliasMapLRUCache        (adapter — implementa IAliasMapCache)
    - cache_: unordered_map<int, QMap<QString,QString>>   O(1) lookup
    - ordem_: list<int>                                   LRU ordering
    - repo_:  IRepositorioAliasMap*                       non-owning
    - mutex_: std::mutex                                  thread-safe
    - static constexpr int kCapacidade = 20

Backend layer:
  GerenciadorBanco : ..., public IRepositorioAliasMap    (sem nova lógica)

Frontend layer:
  ListaFalantes, JanelaPrincipal
    - IAliasMapCache*  (injetado — IDs 27-29 fazem o wiring)
```

`Foundation` é **inalterada** — emite `falante_id` via `SegmentoTranscricao`; a resolução de aliases é responsabilidade da camada UI.

### 2.2 Fluxo de Leitura

**Hit (O(1)):**
```
buscarMapa(42) → cache_[42] existe → move 42 para frente de ordem_ → retorna QMap
```

**Miss:**
```
buscarMapa(42) → cache_[42] ausente → repo_->carregarAliasMap(42) → insere em cache_
  → se cache_.size() > 20: _zerarEntrada(ordem_.back()); cache_.erase(back); ordem_.pop_back()
  → ordem_.push_front(42) → retorna QMap
```

### 2.3 Fluxo de Escrita (Write-Through)

```
escreverAlias(42, "PACIENTE_1", "Maria")
  → se cache_[42].contains("PACIENTE_1"): repo_->atualizarAlias(42, "PACIENTE_1", "Maria")
  → caso contrário:                       repo_->salvarAlias(42, "PACIENTE_1", "Maria")
  → cache_[42]["PACIENTE_1"] = "Maria"   [atualiza em memória]
  → move 42 para frente de ordem_        [sessão ativa = recente]
```

Se sessão 42 não estava no cache antes da escrita: assume novo alias → chama `salvarAlias`.
A sessão é inserida no cache com apenas o par escrito (sem carregar o restante do banco).

---

## 3. Interfaces

### 3.1 IAliasMapCache

```cpp
// include/foundation/IAliasMapCache.hpp
class IAliasMapCache {
public:
    virtual ~IAliasMapCache() = default;

    // Retorna mapa completo da sessão. Load-on-demand se ausente do cache.
    virtual QMap<QString,QString> buscarMapa(int sessaoId) = 0;

    // Write-through: persiste no repo E atualiza o cache.
    virtual void escreverAlias(int sessaoId,
                               const QString& falanteId,
                               const QString& nome) = 0;

    // Remove sessão do cache; próximo buscarMapa recarrega do repo.
    virtual void invalidarSessao(int sessaoId) = 0;
};
```

### 3.2 IRepositorioAliasMap

```cpp
// include/foundation/IRepositorioAliasMap.hpp
class IRepositorioAliasMap {
public:
    virtual ~IRepositorioAliasMap() = default;

    virtual QMap<QString,QString> carregarAliasMap(int sessaoId) = 0;
    virtual void salvarAlias(int sessaoId,
                             const QString& falanteId,
                             const QString& nome) = 0;
    virtual void atualizarAlias(int sessaoId,
                                const QString& falanteId,
                                const QString& nome) = 0;
};
```

### 3.3 GerenciadorBanco — Adição de Herança

```cpp
// include/backend/gerenciador_banco.hpp
class GerenciadorBanco : public IRepositorioSessao,
                         public IRepositorioAliasMap {   // ← adicionar
    // salvarAlias, atualizarAlias, carregarAliasMap já implementados
};
```

Nenhuma nova lógica em `gerenciador_banco.cpp`.

---

## 4. Implementação: AliasMapLRUCache

### 4.1 Header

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

class AliasMapLRUCache : public IAliasMapCache {
public:
    explicit AliasMapLRUCache(IRepositorioAliasMap* repo);
    ~AliasMapLRUCache() override;

    QMap<QString,QString> buscarMapa(int sessaoId) override;
    void escreverAlias(int sessaoId,
                       const QString& falanteId,
                       const QString& nome) override;
    void invalidarSessao(int sessaoId) override;

    int tamanho() const;  // para testes

private:
    void _inserir(int sessaoId, QMap<QString,QString> mapa);  // requer lock
    void _zerarEntrada(int sessaoId);                          // PII: zero antes de destruir

    static constexpr int kCapacidade = 20;

    IRepositorioAliasMap*                          repo_;
    std::unordered_map<int, QMap<QString,QString>> cache_;
    std::list<int>                                 ordem_;
    mutable std::mutex                             mutex_;
};
```

### 4.2 Pontos críticos de implementação

**`_zerarEntrada(sessaoId)`** — LGPD/PII:
```cpp
void AliasMapLRUCache::_zerarEntrada(int sessaoId) {
    auto it = cache_.find(sessaoId);
    if (it == cache_.end()) return;
    // PII: zeroing best-effort antes de destruir display_names
    for (auto& nome : it->second)
        nome.fill(QChar(0));
    cache_.erase(it);
    ordem_.remove(sessaoId);  // O(n) — aceitável para n≤20
}
```

**Destrutor** — garante zeroing de todos os slots (sem modificar cache_ durante iteração):
```cpp
AliasMapLRUCache::~AliasMapLRUCache() {
    std::lock_guard lock(mutex_);
    // PII: zeroing best-effort em cada display_name antes de destruir
    for (auto& [id, mapa] : cache_)
        for (auto& nome : mapa)
            nome.fill(QChar(0));
    cache_.clear();
    ordem_.clear();
}
```

**`_inserir`** — evicção LRU com zeroing:
```cpp
void AliasMapLRUCache::_inserir(int sessaoId, QMap<QString,QString> mapa) {
    if (static_cast<int>(cache_.size()) >= kCapacidade) {
        int evict = ordem_.back();
        _zerarEntrada(evict);   // PII zeroing obrigatório
    }
    cache_[sessaoId] = std::move(mapa);
    ordem_.push_front(sessaoId);
}
```

---

## 5. LGPD e Mitigações PII

`display_name` é PII sob LGPD art. 5. O cache mantém até 20 sessões em texto claro na RAM — inevitável para exibição, mas controlado:

| Mitigação | Onde |
|---|---|
| Zeroing best-effort na evicção | `_zerarEntrada()` chamado em toda remoção |
| Zeroing no destrutor | `~AliasMapLRUCache()` zera todos os slots |
| Sem logging de valores | Apenas `sessaoId` e contagens nos logs |
| Escopo mínimo | Cache vive na camada UI; Foundation não vê aliases |
| Invalidação explícita | `invalidarSessao()` zera imediatamente quando alias muda |

**Modelo de ameaça:** a aplicação já mantém texto completo de transcrição médica em RAM (`SegmentoTranscricao.texto`). `display_name` é dado de menor sensibilidade. O risco incremental do cache é a duração maior em RAM — mitigado pelo zeroing e pelo limite de 20 slots.

---

## 6. Plano de Testes (TDD — sem banco real)

`FakeRepositorioAlias` em `tests/test_alias_map_lru_cache.cpp`:
- `std::map<int, QMap<QString,QString>> dados_`
- `int carregarCount = 0` — conta chamadas a `carregarAliasMap`

| # | Nome | Verifica |
|---|---|---|
| 1 | `tdd_missCarregaDoRepositorio` | miss → `carregarCount == 1`; retorna mapa correto |
| 2 | `tdd_hitNaoChamaBanco` | segundo acesso → `carregarCount` permanece 1 |
| 3 | `tdd_escreverAliasGravaNoRepo` | `escreverAlias` → `fake.dados_[id]` contém o par |
| 4 | `tdd_escreverAliasAtualizaCache` | após escrita, `buscarMapa` retorna novo valor sem chamar repo |
| 5 | `tdd_invalidarForcaRecarga` | `invalidarSessao(id)` → próximo `buscarMapa` → `carregarCount == 2` |
| 6 | `tdd_evicaoLRUQuandoCapacidadeExcedida` | 21ª sessão → sessão 0 evictada; `buscarMapa(0)` → `carregarCount` sobe |
| 7 | `tdd_acessoRecentePreventeEvicao` | re-acessar sessão 0 antes de inserir 21ª → sessão 1 evictada, não 0 |

---

## 7. Sequência de Implementação

1. `IRepositorioAliasMap` — header (RED conceitual)
2. `IAliasMapCache` — header
3. `GerenciadorBanco` — adiciona herança `IRepositorioAliasMap`
4. `FakeRepositorioAlias` + 7 testes RED
5. `AliasMapLRUCache` — header + implementação (GREEN)
6. CMakeLists.txt — SOURCES + test target
7. Build completo — garantir que testes existentes não regridem
8. `TODO.md` ID-114 → ✅

---

## 8. Arquivos a Criar/Modificar

| Operação | Arquivo |
|---|---|
| Criar | `include/foundation/IAliasMapCache.hpp` |
| Criar | `include/foundation/IRepositorioAliasMap.hpp` |
| Criar | `include/middleware/alias_map_lru_cache.hpp` |
| Criar | `src/middleware/alias_map_lru_cache.cpp` |
| Criar | `tests/test_alias_map_lru_cache.cpp` |
| Modificar | `include/backend/gerenciador_banco.hpp` |
| Modificar | `CMakeLists.txt` |
| Modificar | `tests/CMakeLists.txt` |
| Modificar | `TODO.md` |

---

## 9. Decisões Registradas

| Decisão | Alternativa Rejeitada | Razão |
|---|---|---|
| Granularidade: sessão completa | Entrada individual (sessaoId, falanteId) | Padrão de acesso: UI sempre carrega sessão inteira; API existente `carregarAliasMap` compatível |
| Write-through via IAliasMapCache | Read-only + invalidação manual | Impossível esquecer invalidação; UI tem único ponto de entrada para aliases |
| `IRepositorioAliasMap` separado | Injetar `GerenciadorBanco*` diretamente | Testes leves sem SQLite; padrão ID-90/ID-111 |
| Zeroing best-effort em evicção | Sem zeroing | LGPD: PII deve ter lifetime mínimo em RAM; `str.fill(QChar(0))` é proteção prática |
| Cache na camada UI (IDs 27-29) | Cache em Foundation | Foundation emite `falante_id`; aliases são concern de apresentação |
| `ordem_.remove()` O(n) no zeroing | Estrutura mais complexa | n ≤ 20 sempre; O(n) para n=20 é desprezível |
