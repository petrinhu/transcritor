/**
 * @file derivador_argon2id.cpp
 * @brief Implementação de DerivadorArgon2id — KDF Argon2id via OpenSSL 3.2+ (ID-90)
 *
 * Lógica extraída de GerenciadorBanco::derivarKek() (DIP — SRP).
 * GerenciadorBanco agora depende de IDerivadorChave, não do OpenSSL KDF diretamente.
 *
 * CONTRACT.md §8.3 — Argon2id Mandate
 */

#include "backend/derivador_argon2id.hpp"

#include <openssl/evp.h>
#include <openssl/kdf.h>
#include <openssl/params.h>
#include <openssl/core_names.h>

#include <QDebug>

QByteArray DerivadorArgon2id::derivarChave(const QString& senha,
                                            const QByteArray& salt) const {
    QByteArray kek(32, 0);
    QByteArray senhaBytes = senha.toUtf8();

    EVP_KDF* kdf = EVP_KDF_fetch(nullptr, "ARGON2ID", nullptr);
    if (!kdf) {
        qCritical() << "DerivadorArgon2id: EVP_KDF_fetch(ARGON2ID) falhou — OpenSSL < 3.2?";
        return {};
    }

    EVP_KDF_CTX* ctx = EVP_KDF_CTX_new(kdf);
    EVP_KDF_free(kdf);
    if (!ctx) {
        qCritical() << "DerivadorArgon2id: EVP_KDF_CTX_new falhou";
        return {};
    }

    uint32_t mCost = M_COST;
    uint32_t tCost = T_COST;
    uint32_t pCost = P_COST;

    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_PASSWORD,
            const_cast<char*>(senhaBytes.constData()),
            static_cast<size_t>(senhaBytes.size())),
        OSSL_PARAM_construct_octet_string(
            OSSL_KDF_PARAM_SALT,
            const_cast<unsigned char*>(
                reinterpret_cast<const unsigned char*>(salt.constData())),
            static_cast<size_t>(salt.size())),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_MEMCOST, &mCost),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ITER,            &tCost),
        OSSL_PARAM_construct_uint32(OSSL_KDF_PARAM_ARGON2_LANES,    &pCost),
        OSSL_PARAM_construct_end()
    };

    const int ret = EVP_KDF_derive(
        ctx, reinterpret_cast<unsigned char*>(kek.data()), 32, params);
    EVP_KDF_CTX_free(ctx);

    if (ret != 1) {
        qCritical() << "DerivadorArgon2id: EVP_KDF_derive falhou";
        return {};
    }

    return kek;
}
