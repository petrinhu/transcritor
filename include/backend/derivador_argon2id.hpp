#pragma once

#include "foundation/IDerivadorChave.hpp"

/**
 * @class DerivadorArgon2id
 * @brief Adapter de derivação de chave usando Argon2id via OpenSSL 3.2+ EVP_KDF (ID-90).
 *
 * Implementa IDerivadorChave usando o algoritmo Argon2id — memory-hard, resistente
 * a ataques de GPU/ASIC por exigir 64MB RAM por derivação.
 *
 * Parâmetros seguem mínimo OWASP 2023 para Argon2id:
 *   m = 65536 (64 MB RAM)
 *   t = 3     (3 iterações)
 *   p = 4     (4 threads paralelas)
 *
 * Camada: Backend (infraestrutura — depende de OpenSSL)
 *
 * CONTRACT.md §8.3 KDF-01..06:
 *   - MUST use Argon2id para derivação baseada em senha
 *   - Output MUST be exactly 32 bytes (256-bit KEK)
 *   - Salt MUST be random (>= 16 bytes)
 *
 * DIP: GerenciadorBanco depende de IDerivadorChave, não diretamente desta classe.
 */
class DerivadorArgon2id final : public IDerivadorChave {
public:
    // Parâmetros Argon2id (OWASP minimum 2023)
    static constexpr uint32_t M_COST = 65536;  // 64 MB RAM — resistência GPU
    static constexpr uint32_t T_COST = 3;      // 3 iterações
    static constexpr uint32_t P_COST = 4;      // 4 threads paralelas

    /**
     * @brief Deriva 32 bytes de chave usando Argon2id (OpenSSL 3.2+ EVP_KDF).
     *
     * @param senha Senha do usuário (UTF-8)
     * @param salt  Salt aleatório (mínimo 16 bytes)
     * @return QByteArray de 32 bytes, ou vazio se OpenSSL retornar erro.
     */
    QByteArray derivarChave(const QString& senha, const QByteArray& salt) const override;
};
