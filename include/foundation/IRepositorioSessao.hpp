#ifndef IREPOSITORIOSESSAO_HPP
#define IREPOSITORIOSESSAO_HPP

#include <QString>
#include <QStringList>

/**
 * @brief Port: contrato de persistência de sessões (SQLite criptografado).
 *
 * Camada: Foundation (porta de persistência)
 * Implementado por: GerenciadorBanco (ID 07 — pendente)
 * ISP: ≤5 métodos — ciclo de vida de sessões.
 *
 * Nota: Interface definida em ID 00 para respeitar DIP desde o início.
 * A implementação concreta será desenvolvida no ID 07.
 */
class IRepositorioSessao {
public:
    virtual ~IRepositorioSessao() = default;

    virtual bool abrirBanco(const QString& caminho, const QString& senha) = 0;
    virtual bool salvarSessao(const QString& nomeSessao,
                              const QString& nomeMedico = {}) = 0;
    virtual bool carregarSessao(int id) = 0;
    virtual QStringList listarSessoes() const = 0;
    virtual bool deletarSessao(int id) = 0;
};

#endif // IREPOSITORIOSESSAO_HPP
