#ifndef IREPOSITORIO_ALIAS_MAP_HPP
#define IREPOSITORIO_ALIAS_MAP_HPP

#include <QMap>
#include <QString>

class IRepositorioAliasMap {
public:
    virtual ~IRepositorioAliasMap() = default;

    virtual QMap<QString, QString> carregarAliasMap(int sessaoId) = 0;
    // Retorna false em caso de falha de DB. AliasMapLRUCache usa esse valor
    // para evitar cachear dados que nao foram persistidos (write-through safety).
    virtual bool salvarAlias(int sessaoId,
                             const QString& falanteId,
                             const QString& displayName) = 0;
    virtual bool atualizarAlias(int sessaoId,
                                const QString& falanteId,
                                const QString& novoNome) = 0;
};

#endif // IREPOSITORIO_ALIAS_MAP_HPP
