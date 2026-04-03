#ifndef ICRIPTOGRAFIA_HPP
#define ICRIPTOGRAFIA_HPP

#include <QString>
#include <QByteArray>

/**
 * @brief Port: contrato de criptografia AES-256-GCM.
 *
 * Camada: Foundation (porta de segurança)
 * Implementado por: Criptografia
 * ISP: ≤5 métodos — criptografar/descriptografar texto e arquivo.
 */
class ICriptografia {
public:
    virtual ~ICriptografia() = default;

    virtual void setChaveMestre(const QString& chave) = 0;
    virtual QByteArray criptografarTexto(const QString& texto) = 0;
    virtual QString descriptografarTexto(const QByteArray& dados) = 0;
    virtual bool criptografarArquivo(const QString& origem, const QString& destino) = 0;
    virtual QByteArray descriptografarArquivo(const QString& caminho) = 0;
};

#endif // ICRIPTOGRAFIA_HPP
