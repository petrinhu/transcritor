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

    // ID-180: núcleo AES-256-GCM binário-puro. Opera em QByteArray opaco (bytes),
    // sem nenhuma travessia UTF-8 lossy. Os métodos de texto convertem QString↔UTF-8
    // na borda (texto legítimo); os de arquivo passam os bytes do disco direto aqui.
    [[nodiscard]] std::expected<QByteArray, ErroCripto> cifrarBytes(const QByteArray& plaintext);
    [[nodiscard]] std::expected<QByteArray, ErroCripto> decifrarBytes(const QByteArray& dados);

    QByteArray chave_; // 256 bits
};

