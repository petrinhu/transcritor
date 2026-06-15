#pragma once

#include "foundation/erros_db.hpp"
#include <QString>
#include <QStringList>
#include <expected>

/**
 * @brief Port: contrato de persistência de sessões (SQLite criptografado).
 *
 * Camada: Foundation (porta de persistência)
 * Implementado por: GerenciadorBanco
 * ISP: ≤5 métodos — ciclo de vida de sessões.
 *
 * Contrato de erro (ADR-0003, ID-118): métodos falíveis retornam
 * std::expected<T, ErroDb>, não bool opaco. O TIPO do erro guia a reação do
 * chamador (SenhaIncorreta → re-pedir; SenhaVazia → exigir senha; NaoEncontrado
 * → sessão sumiu). listarSessoes retorna a lista no valor de sucesso: vazio é
 * Ok({}) (banco sem sessões), distinto de unexpected (falha de leitura).
 *
 * Nota: Interface definida em ID 00 para respeitar DIP desde o início.
 */
class IRepositorioSessao {
public:
    virtual ~IRepositorioSessao() = default;

    [[nodiscard]] virtual std::expected<void, ErroDb> abrirBanco(const QString& caminho,
                                                                 const QString& senha) = 0;
    [[nodiscard]] virtual std::expected<void, ErroDb>
    salvarSessao(const QString& nomeSessao, const QString& nomeMedico = {}) = 0;
    [[nodiscard]] virtual std::expected<void, ErroDb> carregarSessao(int id) = 0;
    [[nodiscard]] virtual std::expected<QStringList, ErroDb> listarSessoes() const = 0;
    [[nodiscard]] virtual std::expected<void, ErroDb> deletarSessao(int id) = 0;
};
