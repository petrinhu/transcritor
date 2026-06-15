#pragma once

#include "foundation/ICriptografia.hpp"
#include "foundation/secure_memory.hpp" // ID-231: SecureString/SecureVec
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
    // ID-231: chave-mestra entra como SecureString por valor (o chamador transfere a
    // posse; auto-zerável). descriptografarTexto devolve SecureString (plaintext médico
    // que se zera sozinho na liberação) em vez de QString com cópias residuais no heap.
    void setChaveMestre(SecureString chave) override;
    [[nodiscard]] std::expected<QByteArray, ErroCripto>
    criptografarTexto(const QString& texto) override;
    [[nodiscard]] std::expected<SecureString, ErroCripto>
    descriptografarTexto(const QByteArray& dados) override;
    [[nodiscard]] std::expected<void, ErroCripto>
    criptografarArquivo(const QString& caminhoOrigem, const QString& caminhoDestino) override;
    [[nodiscard]] std::expected<QByteArray, ErroCripto>
    descriptografarArquivo(const QString& caminhoCriptografado) override;

private:
    // ID-231: deriva a chave AES (32 bytes) num SecureVec auto-zerável a partir do IKM
    // (SecureString). Tanto o IKM quanto a chave derivada são segredo — nenhum sobrevive
    // em RAM após a liberação do bloco.
    SecureVec<unsigned char> gerarChaveDerivada(const SecureString& raw);

    // ID-180: núcleo AES-256-GCM binário-puro. Opera em QByteArray opaco (bytes),
    // sem nenhuma travessia UTF-8 lossy. Os métodos de texto convertem QString↔UTF-8
    // na borda (texto legítimo); os de arquivo passam os bytes do disco direto aqui.
    [[nodiscard]] std::expected<QByteArray, ErroCripto> cifrarBytes(const QByteArray& plaintext);
    // ID-231: decifra para SecureString — o plaintext médico decifrado se zera sozinho
    // em toda liberação de heap (inclusive reallocs), sem OPENSSL_cleanse manual.
    [[nodiscard]] std::expected<SecureString, ErroCripto> decifrarBytes(const QByteArray& dados);

    // ID-231: chave AES de 256 bits em SecureVec — o destrutor do allocator zera o bloco
    // (substitui o OPENSSL_cleanse manual do ~Criptografia).
    SecureVec<unsigned char> chave_;
};
