#ifndef CRIPTOGRAFIA_HPP
#define CRIPTOGRAFIA_HPP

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
    QByteArray criptografarTexto(const QString& texto) override;
    QString descriptografarTexto(const QByteArray& dados) override;
    bool criptografarArquivo(const QString& caminhoOrigem, const QString& caminhoDestino) override;
    QByteArray descriptografarArquivo(const QString& caminhoCriptografado) override;

private:
    QByteArray gerarChaveDerivada(const QString& raw);

    QByteArray chave_; // 256 bits
};

#endif // CRIPTOGRAFIA_HPP
