#pragma once

#include "utils/iformatador.hpp"

/**
 * @brief Formatador Markdown
 * Formato: # Título \n [HH:MM:SS] **Falante**: Texto
 */
class FormatadorMarkdown : public IFormatador {
public:
    QString formatar(const QVector<SegmentoTranscricao>& segs,
                     const QMap<QString,QString>&        aliases,
                     const QString&                      titulo = {}) const override;
    QString extensao() const override { return "md"; }
    QString nome()     const override { return "Markdown (.md)"; }
};

