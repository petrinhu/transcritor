#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QVector>
#include <QMap>
#include <QString>

/**
 * @brief Interface Base para Módulos de Formatação
 *
 * Segue DIP (Dependency Inversion Principle) e OCP (Open/Closed Principle).
 * ISP: 3 métodos (≤5).
 *
 * Resolução de alias: cada implementação resolve internamente
 *   QString nome = aliases.value(seg.falante_id, seg.falante_id);
 * garantindo que o chamador não precise conhecer o mapeamento.
 */
class IFormatador {
public:
    virtual ~IFormatador() = default;

    /**
     * @brief Formata a transcrição completa.
     *
     * @param segs    Lista de segmentos (Foundation domain type).
     * @param aliases Mapa falante_id → nome de exibição. Se vazio ou sem
     *                entrada para o falante, usa o próprio falante_id como fallback.
     * @param titulo  Título opcional do documento.
     * @return Conteúdo formatado na linguagem alvo (MD, SRT, JSON, etc.).
     */
    virtual QString formatar(const QVector<SegmentoTranscricao>& segs,
                             const QMap<QString,QString>&        aliases,
                             const QString&                      titulo = {}) const = 0;

    /**
     * @brief Retorna a extensão de arquivo recomendada (ex: "md", "srt").
     */
    virtual QString extensao() const = 0;

    /**
     * @brief Retorna o nome amigável do formato (ex: "Markdown (.md)").
     */
    virtual QString nome() const = 0;
};
