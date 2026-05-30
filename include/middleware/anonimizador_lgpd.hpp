#pragma once

#include <QString>
#include <QRegularExpression>
#include <QList>

/**
 * @class MascaradorPII
 * @brief Remove ou mascara dados sensíveis (PII) do texto transcrito
 *
 * @note Implementa masking por regex (pseudonimização reversível). A saída SEGUE SENDO
 *       dado pessoal sob LGPD art.5 I — não confundir com anonimização (art.5 III).
 *       Uso correto: reduzir exposição PII em logs/backup, não como anonimização legal.
 *
 * Camada: Middleware
 * Responsabilidade: Conformidade com LGPD (Remoção de nomes, IDs, contatos)
 */
class MascaradorPII {
public:
    MascaradorPII();
    ~MascaradorPII() = default;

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

