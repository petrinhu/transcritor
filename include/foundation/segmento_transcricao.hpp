#pragma once

#include <QDateTime>
#include <QMap>
#include <QString>
#include <QTimeZone>
#include <QVector>
#include <cstdint>

/**
 * @brief Rótulo PROVISÓRIO de falante atribuído AO VIVO (R2-T3a).
 *
 * No fluxo de diarização em LOTE (estilo whisperX, aprovado pelo líder), os
 * rótulos `pessoa_x` só são conhecidos quando a gravação PARA — o clustering é
 * global sobre todo o áudio. Ao vivo, cada SegmentoTranscricao é emitido com este
 * rótulo neutro (string vazia): o STT/texto aparece em tempo real, mas o falante
 * fica "pendente" até a diarização pós-stop reescrever os rótulos por sobreposição
 * temporal. A UI trata "" como falante ainda não atribuído (sem cor/nome de pessoa).
 */
inline constexpr const char* kFalantePendente = "";

/**
 * @struct SegmentoTranscricao
 * @brief Data model central: um trecho de fala transcrito e identificado.
 *
 * Camada: Foundation
 * Responsabilidade única: transportar {ts_ms, duracao_ms, falante_id, texto, confianca}
 * entre pipeline de áudio, UI, persistência e formatadores de export.
 *
 * Tipo valor — sem herança, sem QObject, sem virtual.
 * Deve ser registrado como metatype para uso em sinais Qt cross-thread.
 */
struct SegmentoTranscricao {
    int64_t ts_ms = 0;      ///< Timestamp Unix em milissegundos
    QString falante_id;     ///< ID do falante (ex: "pessoa_0", "pessoa_1")
    QString texto;          ///< Texto transcrito
    float confianca = 0.0f; ///< Confiança da transcrição [0.0, 1.0]
    int64_t duracao_ms = 0; ///< Duração REAL do PCM da janela transcrita (ms). 0 = desconhecida
                            ///< (segmento legado, pré-ID-373). Declarado por ÚLTIMO de propósito:
                            ///< preserva a inicialização agregada de 4 valores já usada nos testes
                            ///< e call sites existentes (o campo novo assume o default 0).
    bool overlap = false;   ///< Segmento cai em janela de fala sobreposta (2+ falantes ao mesmo
                            ///< tempo), detectada pela diarização em lote (W-M2). false = segmento
                            ///< legado (pré-overlap) ou turno isolado. Declarado por ÚLTIMO pelo
                            ///< mesmo motivo do duracao_ms: preserva a inicialização agregada dos
                            ///< call sites existentes (o campo novo assume o default false).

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
        QString hora = dt.toString("HH:mm:ss") + "." + QString::number(dt.time().msec() / 100);
        QString utc = QString("utc%1%2").arg(offset_hours >= 0 ? "+" : "").arg(offset_hours);

        return QString("[%1 - %2 - %3] - [%4]: %5").arg(data, hora, utc, nome_display, texto);
    }

    bool operator==(const SegmentoTranscricao&) const = default;
};

Q_DECLARE_METATYPE(SegmentoTranscricao)
Q_DECLARE_METATYPE(QVector<SegmentoTranscricao>)
