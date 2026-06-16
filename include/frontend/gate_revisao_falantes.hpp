#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVector>

/**
 * @class GateRevisaoFalantes
 * @brief Lógica pura do gate de revisão nominal obrigatória NO EXPORT (ID-293b).
 *
 * Camada: Frontend (lógica de UI desacoplada do widget — headless-testável).
 *
 * Invariante clínica (decisão do líder 2026-06-05, não-negociável): nenhum
 * prontuário EXPORTADO pode conter um falante com rótulo genérico
 * (`pessoa_N`, `PACIENTE_N`, `MANUAL_N`, `Desconhecido`). O usuário deve nomear
 * (rótulo clínico real) ou descartar como ruído cada pendência antes de o arquivo
 * sair. R2-T1: `pessoa_N` é o rótulo do clustering não-supervisionado puro.
 *
 * Esta classe NÃO toca no banco cifrado interno (o salvamento incremental pode
 * manter `pessoa_N` transitório). Age somente sobre o conjunto a EXPORTAR:
 *   - detecta os falantes pendentes presentes nos segmentos exibidos;
 *   - filtra (remove) os segmentos de falantes descartados como ruído.
 *
 * Funções estáticas puras — sem estado, sem QObject. O diálogo
 * (DialogoRevisaoFalantes) e a janela apenas consomem estes predicados.
 */
class GateRevisaoFalantes {
public:
    /**
     * @brief Decide se um display name resolvido é um rótulo genérico pendente.
     *
     * Casa (case-insensitive) com `^pessoa_\d+$`, `^PACIENTE_\d+$`, `^MANUAL_\d+$`
     * ou `^Desconhecido$`. Um falante_id cujo display foi renomeado para um rótulo
     * clínico real ("Paciente", "Acompanhante", "Mãe do paciente") NÃO é
     * pendente. R2-T1: `pessoa_N` (clustering puro) é genérico até o usuário nomear.
     *
     * @param displayName Nome de exibição já resolvido via AliasMap.
     * @return true se o rótulo é genérico (precisa de revisão).
     */
    [[nodiscard]] static bool ehRotuloGenerico(const QString& displayName);

    /**
     * @brief Lista os falante_id pendentes realmente presentes nos segmentos.
     *
     * Varre os `falante_id` que aparecem em @p segmentos (na ordem de primeira
     * ocorrência, sem duplicar), resolve o display via @p aliases (fallback = o
     * próprio id) e inclui os que casam com ehRotuloGenerico().
     *
     * @param segmentos Segmentos do conjunto a exportar.
     * @param aliases   Mapa falante_id → display name.
     * @return IDs opacos dos falantes pendentes (vazio = gate libera).
     */
    [[nodiscard]] static QStringList pendentes(const QVector<SegmentoTranscricao>& segmentos,
                                               const QMap<QString, QString>& aliases);

    /**
     * @brief Remove do conjunto a exportar os segmentos de falantes descartados.
     *
     * @param segmentos    Segmentos originais (não modificados).
     * @param descartados  IDs opacos de falantes marcados como ruído.
     * @return Cópia de @p segmentos sem nenhum segmento cujo falante_id esteja
     *         em @p descartados.
     */
    [[nodiscard]] static QVector<SegmentoTranscricao>
    filtrarDescartados(const QVector<SegmentoTranscricao>& segmentos,
                       const QStringList& descartados);
};
