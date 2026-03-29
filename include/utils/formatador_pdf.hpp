#ifndef FORMATADOR_PDF_HPP
#define FORMATADOR_PDF_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador PDF (via QTextDocument)
 */
class FormatadorPDF : public IFormatador {
public:
    // Nota: Retorna uma string que na verdade é o caminho para um arquivo temporário
    // ou o conteúdo HTML que será convertido em PDF na camada de serviço/UI.
    // Para simplificar seguindo a interface, retornaremos o conteúdo HTML formatado.
    QString formatar(const std::vector<Segmento>& segmentos, const QString& titulo) override;
    QString extensao() const override { return "pdf"; }
    QString nome() const override { return "Relatório Médico (.pdf)"; }
};

#endif // FORMATADOR_PDF_HPP
