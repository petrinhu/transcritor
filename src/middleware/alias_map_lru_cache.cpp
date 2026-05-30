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
    // Miss: carrega do repositorio e insere no cache.
    // ID-118: leitura falhou (banco fechado/corrompido) → NÃO cachear; devolve mapa
    // vazio efêmero (sem poluir o cache com dado inválido). Próxima busca tenta de novo.
    auto r = repo_->carregarAliasMap(sessaoId);
    if (!r) return {};
    _inserir(sessaoId, std::move(*r));
    return cache_.at(sessaoId);
}

void AliasMapLRUCache::escreverAlias(int sessaoId,
                                      const QString& falanteId,
                                      const QString& nome) {
    std::lock_guard<std::mutex> lock(mutex_);
    // Decide salvar vs atualizar baseado na presenca no cache
    bool existeNoCache = cache_.count(sessaoId) &&
                         cache_.at(sessaoId).contains(falanteId);
    // ID-118: write-through safety — só cacheia se o repositorio confirmou persistência.
    auto r = existeNoCache
        ? repo_->atualizarAlias(sessaoId, falanteId, nome)
        : repo_->salvarAlias(sessaoId, falanteId, nome);
    if (!r) return;  // erro de DB: nao cacheia dado nao persistido

    if (cache_.count(sessaoId)) {
        // Sessao ja no cache: atualiza entrada e move para frente
        cache_[sessaoId][falanteId] = nome;
        ordem_.remove(sessaoId);
        ordem_.push_front(sessaoId);
    } else {
        // Sessao ausente: insere com apenas este par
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
