#ifndef IALIAS_MAP_CACHE_HPP
#define IALIAS_MAP_CACHE_HPP

#include <QMap>
#include <QString>

class IAliasMapCache {
public:
    virtual ~IAliasMapCache() = default;

    virtual QMap<QString, QString> buscarMapa(int sessaoId) = 0;

    virtual void escreverAlias(int sessaoId,
                               const QString& falanteId,
                               const QString& nome) = 0;

    virtual void invalidarSessao(int sessaoId) = 0;
};

#endif // IALIAS_MAP_CACHE_HPP
