#pragma once

#include <QByteArray>
#include <QString>

/**
 * @class IDerivadorChave
 * @brief Port de derivação de chave criptográfica (ID-90).
 *
 * Responsabilidade única: derivar uma chave simétrica (KEK) de 32 bytes
 * a partir de uma senha e um salt, usando algoritmo parametrizável.
 *
 * Camada: Foundation (port — sem dependência de infraestrutura)
 *
 * CONTRACT.md §8.3 — Argon2id Mandate (KDF-07):
 *   IDerivadorChave é o único ponto de entrada para operações KDF no projeto.
 *   Toda operação de derivação de chave baseada em senha DEVE usar esta interface.
 *
 * ISP: 1 método — interface mínima, não viola limite ≤5.
 * DIP: GerenciadorBanco depende desta abstração, não de Argon2id diretamente.
 *
 * Implementações:
 *   - DerivadorArgon2id (src/backend/) — produção (OpenSSL 3.2+ EVP_KDF)
 *   - Mocks em testes — injeção via construtor de GerenciadorBanco
 */
class IDerivadorChave {
public:
    virtual ~IDerivadorChave() = default;

    /**
     * @brief Deriva uma chave simétrica de 32 bytes a partir de senha + salt.
     *
     * @param senha Senha do usuário (UTF-8, comprimento arbitrário)
     * @param salt  Salt aleatório (mínimo 16 bytes recomendado)
     *
     * @return QByteArray de exatamente 32 bytes, ou vazio em caso de falha crítica.
     *
     * Contratos:
     *   - Determinístico: mesma senha + mesmo salt → mesma chave
     *   - Unicidade: senha diferente OU salt diferente → chave diferente (com alta probabilidade)
     *   - Tamanho: retorno sempre 32 bytes ou vazio (nunca tamanho diferente)
     */
    virtual QByteArray derivarChave(const QString& senha, const QByteArray& salt) const = 0;
};
