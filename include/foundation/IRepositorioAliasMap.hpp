#pragma once

#include <QMap>
#include <QString>
#include <expected>
#include "foundation/erros_db.hpp"

/**
 * @brief Port: contrato de persistência do AliasMap (falante_id → display_name).
 *
 * Camada: Foundation (porta de persistência)
 * Implementado por: GerenciadorBanco
 *
 * Contrato de erro (ADR-0003, ID-118): métodos falíveis retornam
 * std::expected<T, ErroDb>. salvarAlias/atualizarAlias devolvem
 * std::expected<void, ErroDb> — AliasMapLRUCache usa !has_value() para NÃO cachear
 * dado que não foi persistido (write-through safety). carregarAliasMap devolve o
 * mapa no valor de sucesso: vazio é Ok({}) (sessão sem aliases), não erro de leitura.
 */
class IRepositorioAliasMap {
public:
    virtual ~IRepositorioAliasMap() = default;

    [[nodiscard]] virtual std::expected<QMap<QString, QString>, ErroDb>
        carregarAliasMap(int sessaoId) = 0;
    [[nodiscard]] virtual std::expected<void, ErroDb>
        salvarAlias(int sessaoId, const QString& falanteId,
                    const QString& displayName) = 0;
    [[nodiscard]] virtual std::expected<void, ErroDb>
        atualizarAlias(int sessaoId, const QString& falanteId,
                       const QString& novoNome) = 0;
};
