#ifndef SEGMENTO_TRANSCRICAO_HPP
#define SEGMENTO_TRANSCRICAO_HPP

#include <QString>
#include <QDateTime>
#include <QTimeZone>
#include <QVector>
#include <QMap>
#include <cstdint>

/**
 * @struct SegmentoTranscricao
 * @brief Data model central: um trecho de fala transcrito e identificado.
 *
 * Camada: Foundation
 * Responsabilidade única: transportar {ts_ms, falante_id, texto, confianca}
 * entre pipeline de áudio, UI, persistência e formatadores de export.
 *
 * Tipo valor — sem herança, sem QObject, sem virtual.
 * Deve ser registrado como metatype para uso em sinais Qt cross-thread.
 */
struct SegmentoTranscricao {
    int64_t ts_ms     = 0;    ///< Timestamp Unix em milissegundos
    QString falante_id;        ///< ID do falante (ex: "MEDICO", "PACIENTE_1")
    QString texto;             ///< Texto transcrito
    float   confianca = 0.0f; ///< Confiança da transcrição [0.0, 1.0]

    /**
     * @brief Formata o segmento para exibição na UI.
     *
     * @param nome_display Nome legível do falante, resolvido via AliasMap (ID-16).
     * @return QString no formato: [ddmmyyyy - hh:mm:ss.d - utc±x] - [nome]: texto
     *
     * Exemplos:
     *   [04042026 - 14:30:05.3 - utc-3] - [Dr. Silva]: Pressão 120/80.
     *   [04042026 - 14:30:07.1 - utc-3] - [Paciente]: Dói aqui.
     */
    [[nodiscard]] QString toDisplayString(const QString& nome_display) const {
        QDateTime dt = QDateTime::fromMSecsSinceEpoch(ts_ms, QTimeZone::systemTimeZone());
        int offset_hours = dt.offsetFromUtc() / 3600;

        QString data = dt.toString("ddMMyyyy");
        QString hora = dt.toString("HH:mm:ss") + "." +
                       QString::number(dt.time().msec() / 100);
        QString utc  = QString("utc%1%2")
                           .arg(offset_hours >= 0 ? "+" : "")
                           .arg(offset_hours);

        return QString("[%1 - %2 - %3] - [%4]: %5")
                   .arg(data, hora, utc, nome_display, texto);
    }

    bool operator==(const SegmentoTranscricao&) const = default;
};

Q_DECLARE_METATYPE(SegmentoTranscricao)
Q_DECLARE_METATYPE(QVector<SegmentoTranscricao>)

#endif // SEGMENTO_TRANSCRICAO_HPP
