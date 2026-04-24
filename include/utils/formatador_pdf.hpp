#ifndef FORMATADOR_PDF_HPP
#define FORMATADOR_PDF_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador PDF (via QTextDocument)
 *
 * Nota: Retorna HTML formatado que será convertido em PDF pela camada de
 * serviço/UI. Segue a interface IFormatador para uniformidade.
 */
class FormatadorPDF : public IFormatador {
public:
    QString formatar(const QVector<SegmentoTranscricao>& segs,
                     const QMap<QString,QString>&        aliases,
                     const QString&                      titulo = {}) const override;
    QString extensao() const override { return "pdf"; }
    QString nome()     const override { return "Relatório Médico (.pdf)"; }
};

#endif // FORMATADOR_PDF_HPP
