#ifndef FORMATADOR_TXT_HPP
#define FORMATADOR_TXT_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador Texto Puro
 * Formato: [HH:MM:SS] Falante: Texto
 */
class FormatadorTXT : public IFormatador {
public:
    QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo) override;
    QString extensao() const override { return "txt"; }
    QString nome() const override { return "Texto Puro (.txt)"; }
};

#endif // FORMATADOR_TXT_HPP
