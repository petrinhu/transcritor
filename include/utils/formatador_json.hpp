#ifndef FORMATADOR_JSON_HPP
#define FORMATADOR_JSON_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador JSON Estruturado
 */
class FormatadorJSON : public IFormatador {
public:
    QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo) override;
    QString extensao() const override { return "json"; }
    QString nome() const override { return "Dados Estruturados (.json)"; }
};

#endif // FORMATADOR_JSON_HPP
