#include "middleware/alias_map_lru_cache.hpp"

AliasMapLRUCache::AliasMapLRUCache(IRepositorioAliasMap* repo) : repo_(repo) {}
AliasMapLRUCache::~AliasMapLRUCache() {}
QMap<QString, QString> AliasMapLRUCache::buscarMapa(int /*s*/) { return {}; }
void AliasMapLRUCache::escreverAlias(int /*s*/, const QString&, const QString&) {}
void AliasMapLRUCache::invalidarSessao(int /*s*/) {}
int AliasMapLRUCache::tamanho() const { return 0; }
void AliasMapLRUCache::_inserir(int, QMap<QString,QString>) {}
void AliasMapLRUCache::_zerarEntrada(int) {}
