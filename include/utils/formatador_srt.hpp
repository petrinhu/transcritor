#ifndef FORMATADOR_SRT_HPP
#define FORMATADOR_SRT_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador de Legendas SRT
 */
class FormatadorSRT : public IFormatador {
public:
    QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo) override;
    QString extensao() const override { return "srt"; }
    QString nome() const override { return "Legenda (.srt)"; }
};

#endif // FORMATADOR_SRT_HPP
