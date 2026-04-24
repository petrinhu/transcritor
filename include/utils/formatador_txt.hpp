#ifndef FORMATADOR_TXT_HPP
#define FORMATADOR_TXT_HPP

#include "utils/iformatador.hpp"

/**
 * @brief Formatador Texto Puro
 * Formato: [ddMMyyy - HH:mm:ss.d - utc±x] - [nome]: texto
 */
class FormatadorTXT : public IFormatador {
public:
    QString formatar(const QVector<SegmentoTranscricao>& segs,
                     const QMap<QString,QString>&        aliases,
                     const QString&                      titulo = {}) const override;
    QString extensao() const override { return "txt"; }
    QString nome()     const override { return "Texto Puro (.txt)"; }
};

#endif // FORMATADOR_TXT_HPP
