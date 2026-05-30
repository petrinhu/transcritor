#pragma once

#include "foundation/ICriptografia.hpp"
#include <vector>

/**
 * @brief Adapter: implementação concreta de ICriptografia via OpenSSL AES-256-GCM
 *
 * Camada: Utils
 * Responsabilidade: Criptografar e descriptografar textos e arquivos (LGPD)
 * Depende de: ICriptografia (port definido em Foundation)
 */
class Criptografia : public ICriptografia {
public:
    Criptografia();
    ~Criptografia() override;

    // ICriptografia
    void setChaveMestre(const QString& chave) override;
    [[nodiscard]] std::expected<QByteArray, ErroCripto> criptografarTexto(const QString& texto) override;
    [[nodiscard]] std::expected<QString, ErroCripto> descriptografarTexto(const QByteArray& dados) override;
    [[nodiscard]] std::expected<void, ErroCripto> criptografarArquivo(const QString& caminhoOrigem, const QString& caminhoDestino) override;
    [[nodiscard]] std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString& caminhoCriptografado) override;

private:
    QByteArray gerarChaveDerivada(const QString& raw);

    QByteArray chave_; // 256 bits
};

