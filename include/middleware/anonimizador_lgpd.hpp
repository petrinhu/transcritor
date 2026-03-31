#ifndef ANONIMIZADOR_LGPD_HPP
#define ANONIMIZADOR_LGPD_HPP

#include <QString>
#include <QRegularExpression>
#include <QList>

/**
 * @class AnonimizadorLGPD
 * @brief Remove ou mascara dados sensíveis (PII) do texto transcrito
 * 
 * Camada: Middleware
 * Responsabilidade: Conformidade com LGPD (Remoção de nomes, IDs, contatos)
 */
class AnonimizadorLGPD {
public:
    AnonimizadorLGPD();
    ~AnonimizadorLGPD() = default;

    /**
     * @brief Anonimiza o texto removendo dados sensíveis
     * @param texto Texto original
     * @return Texto anonimizado com placeholders (ex: [NOME_OCULTO])
     */
    QString anonimizar(const QString& texto);

private:
    struct RegraAnonimizacao {
        QRegularExpression padrao;
        QString placeholder;
    };

    QList<RegraAnonimizacao> m_regras;
    void inicializarRegras();
};

#endif // ANONIMIZADOR_LGPD_HPP
