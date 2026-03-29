#ifndef FORMATADOR_MARKDOWN_HPP
#define FORMATADOR_MARKDOWN_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador Markdown
 * Formato: # Título \n [HH:MM:SS] **Falante**: Texto
 */
class FormatadorMarkdown : public IFormatador {
public:
    QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo) override;
    QString extensao() const override { return "md"; }
    QString nome() const override { return "Markdown (.md)"; }
};

#endif // FORMATADOR_MARKDOWN_HPP
