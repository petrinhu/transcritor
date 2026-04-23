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

    QMap<QString, QString> buscarMapa(int sessaoId) override;
    void escreverAlias(int sessaoId,
                       const QString& falanteId,
                       const QString& nome) override;
    void invalidarSessao(int sessaoId) override;

    int tamanho() const;

private:
    void _inserir(int sessaoId, QMap<QString, QString> mapa);
    void _zerarEntrada(int sessaoId);

    static constexpr int kCapacidade = 20;

    IRepositorioAliasMap*                          repo_;
    std::unordered_map<int, QMap<QString,QString>> cache_;
    std::list<int>                                 ordem_;
    mutable std::mutex                             mutex_;
};
