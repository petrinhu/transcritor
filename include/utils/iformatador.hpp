#ifndef IFORMATADOR_HPP
#define IFORMATADOR_HPP

#include <QString>
#include <vector>
#include <tuple>

/**
 * @brief Interface Base para Módulos de Formatação
 * 
 * Segue DIP (Dependency Inversion Principle) e OCP (Open/Closed Principle)
 */
class IFormatador {
public:
    virtual ~IFormatador() = default;

    /**
     * @brief Estrutura de segmento para formatação
     */
    struct Segmento {
        int64_t timestampMs;
        QString falante;
        QString texto;
    };

    /**
     * @brief Formata a transcrição completa
     * @param segmentos Lista de segmentos da transcrição
     * @param titulo Título opcional do documento
     * @return Conteúdo formatado na linguagem alvo (MD, SRT, etc.)
     */
    virtual QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo = QString()) = 0;

    /**
     * @brief Retorna a extensão de arquivo recomendada
     */
    virtual QString extensao() const = 0;

    /**
     * @brief Retorna o nome amigável do formato
     */
    virtual QString nome() const = 0;
};

#endif // IFORMATADOR_HPP
