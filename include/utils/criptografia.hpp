#ifndef CRIPTOGRAFIA_HPP
#define CRIPTOGRAFIA_HPP

#include <QString>
#include <QByteArray>
#include <vector>

/**
 * @brief Utilitário de Criptografia AES-256-GCM
 * 
 * Camada: Utils
 * Responsabilidade: Criptografar e descriptografar textos e arquivos (LGPD)
 * Segurança: AES-256 bits com Autenticação GCM
 */
class Criptografia {
public:
    Criptografia();
    ~Criptografia();

    /**
     * @brief Define a chave mestre para criptografia
     * @param chave String de texto (será feito hash SHA-256 internamente)
     */
    void setChaveMestre(const QString& chave);

    /**
     * @brief Criptografa uma string
     */
    QByteArray criptografarTexto(const QString& texto);

    /**
     * @brief Descriptografa um buffer para string
     */
    QString descriptografarTexto(const QByteArray& dados);

    /**
     * @brief Criptografa um arquivo inteiro em disco
     */
    bool criptografarArquivo(const QString& caminhoOrigem, const QString& caminhoDestino);

    /**
     * @brief Descriptografa um arquivo para um buffer temporário
     */
    QByteArray descriptografarArquivo(const QString& caminhoCriptografado);

private:
    QByteArray gerarChaveDerivada(const QString& raw);
    
    QByteArray chave_; // 256 bits
};

#endif // CRIPTOGRAFIA_HPP
