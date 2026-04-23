#ifndef IREPOSITORIO_ALIAS_MAP_HPP
#define IREPOSITORIO_ALIAS_MAP_HPP

#include <QMap>
#include <QString>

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
