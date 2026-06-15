#pragma once

#include "foundation/secure_memory.hpp" // ID-231: SecureString (segredo auto-zerável)
#include <QByteArray>
#include <QString>
#include <expected>

/**
 * @brief Erros distinguíveis de criptografia AES-256-GCM (ID-118, ADR-0003).
 *
 * Fail-secure por tipo (lição ID-169): o TIPO do erro guia a reação do chamador,
 * não um texto livre. Substitui o sinal opaco "retorno vazio = falha" — que no
 * descriptografarTexto era AMBÍGUO (ID-238): "" tanto era plaintext vazio legítimo
 * quanto falha de autenticação GCM. Com std::expected, Ok("") (valor presente,
 * vazio) é distinto de unexpected(AutenticacaoFalhou) por construção.
 */
enum class ErroCripto {
    AutenticacaoFalhou,   ///< tag GCM inválida: dado adulterado, corrompido, ou chave errada
    ChaveInvalida,        ///< chave ausente/malformada (não derivada / tamanho incorreto)
    KdfFalhou,            ///< derivação de chave (HKDF) falhou — material de chave inutilizável
    EntropiaIndisponivel, ///< RAND_bytes falhou ao gerar IV/nonce — cifra abortada (nonce-reuse
                          ///< seria catastrófico)
    FormatoInvalido ///< dados < IV+TAG, ou I/O de arquivo falhou — sem blob cifrável/decifrável
};

/**
 * @brief Port: contrato de criptografia AES-256-GCM.
 *
 * Camada: Foundation (porta de segurança)
 * Implementado por: Criptografia
 * ISP: ≤5 métodos — criptografar/descriptografar texto e arquivo.
 *
 * Contrato de erro (ADR-0003): métodos falíveis retornam std::expected<T, ErroCripto>.
 * O valor de sucesso carrega o dado (inclusive vazio legítimo, ex.: plaintext "");
 * a falha carrega a CAUSA tipada. setChaveMestre é void: a derivação interna trata
 * suas próprias falhas (fail-secure), e a interface não expõe estado de chave parcial.
 *
 * Contrato de segredo (ID-231): a chave-mestra entra como SecureString POR VALOR
 * (o chamador transfere a posse; o buffer é zerado em toda liberação de heap, inclusive
 * reallocs). O plaintext decifrado SAI como SecureString — substitui o QString anterior,
 * cujo buffer COW podia deixar cópias residuais do dado médico no heap e exigia
 * OPENSSL_cleanse manual em cada caminho de retorno. Com SecureString a zeroização é
 * automática e fail-secure por construção. O ciphertext em disco/QByteArray NÃO muda
 * (só o tipo em memória do segredo).
 */
class ICriptografia {
public:
    virtual ~ICriptografia() = default;

    virtual void setChaveMestre(SecureString chave) = 0;
    [[nodiscard]] virtual std::expected<QByteArray, ErroCripto>
    criptografarTexto(const QString& texto) = 0;
    [[nodiscard]] virtual std::expected<SecureString, ErroCripto>
    descriptografarTexto(const QByteArray& dados) = 0;
    [[nodiscard]] virtual std::expected<void, ErroCripto>
    criptografarArquivo(const QString& origem, const QString& destino) = 0;
    [[nodiscard]] virtual std::expected<QByteArray, ErroCripto>
    descriptografarArquivo(const QString& caminho) = 0;
};
