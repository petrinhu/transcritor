#pragma once

#include "utils/iformatador.hpp"

/**
 * @brief Formatador de Legendas SRT
 */
class FormatadorSRT : public IFormatador {
public:
    QString formatar(const QVector<SegmentoTranscricao>& segs,
                     const QMap<QString,QString>&        aliases,
                     const QString&                      titulo = {}) const override;
    QString extensao() const override { return "srt"; }
    QString nome()     const override { return "Legenda (.srt)"; }
};

