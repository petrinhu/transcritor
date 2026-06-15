#pragma once

#include "foundation/segmento_transcricao.hpp"
#include <QString>
#include <QVector>
#include <QMap>

/**
 * @class ReconciliadorFalantes
 * @brief Lógica pura da reconciliação REVERSÍVEL de falantes em runtime (ID-293c).
 *
 * Camada: Frontend (lógica de UI desacoplada do widget — headless-testável).
 *
 * Decisão do líder (spec 2026-06-15, #4): o merge de falantes é REVERSÍVEL na
 * sessão. Em vez de reescrever destrutivamente `segmentosExibidos_[].falante_id`,
 * a janela mantém um MAPA DE REDIRECT (`origem → destino`) aplicado apenas na
 * RESOLUÇÃO do falante na renderização/export. Desfazer um merge = remover a
 * entrada do mapa; nenhum dado é perdido. A consolidação destrutiva (rewrite +
 * re-encrypt) só acontece ao salvar (fora desta classe).
 *
 * Funções estáticas puras — sem estado, sem QObject. A `JanelaPrincipal` guarda
 * o `QMap<QString,QString>` de redirects e delega a resolução a estes predicados.
 *
 * O backend (`IFoundation::fundirFalantes`) funde os EMBEDDINGS de fato — isso é
 * ortogonal ao redirect de exibição e garante que o falante não "ressuscite" na
 * fala seguinte caso a gravação continue. O redirect cobre apenas os segmentos
 * JÁ exibidos; a fusão biométrica cobre os segmentos FUTUROS.
 */
class ReconciliadorFalantes {
public:
    /**
     * @brief Resolve o falante_id efetivo seguindo a cadeia de redirects.
     *
     * Se `A→B` e `B→C` estão no mapa, `resolver(A)` retorna `C`. Resolução
     * iterativa com guarda anti-ciclo (retorna o último id válido se detectar
     * laço). Id sem redirect retorna ele mesmo.
     *
     * @param id        Falante_id opaco original do segmento.
     * @param redirects Mapa origem→destino acumulado dos merges ativos.
     * @return Falante_id efetivo após aplicar os redirects.
     */
    [[nodiscard]] static QString resolver(const QString& id,
                                          const QMap<QString, QString>& redirects);

    /**
     * @brief Aplica os redirects a uma cópia dos segmentos (para export/consolidação).
     *
     * Não modifica os originais: devolve uma cópia onde cada `falante_id` foi
     * substituído pelo resultado de resolver(). Usada na consolidação ao salvar.
     *
     * @param segmentos Segmentos exibidos (não modificados).
     * @param redirects Mapa origem→destino dos merges ativos.
     * @return Cópia dos segmentos com falante_id já resolvido.
     */
    [[nodiscard]] static QVector<SegmentoTranscricao> aplicar(
        const QVector<SegmentoTranscricao>& segmentos,
        const QMap<QString, QString>&        redirects);

    /**
     * @brief Registra um merge origem→destino, normalizando a cadeia (reversível).
     *
     * Antes de inserir `origem→destino`, resolve o destino pela cadeia atual
     * (para `A→B` seguido de `B→C` virar `A→C` e `B→C`, sem cadeias quebradas).
     * Reaponta todo redirect que já apontava para `origem` para o novo destino
     * efetivo, mantendo o grafo plano. No-op se origem == destino.
     *
     * @param redirects Mapa mutado in-place.
     * @param origem    Falante_id absorvido.
     * @param destino   Falante_id que recebe.
     */
    static void fundir(QMap<QString, QString>& redirects,
                       const QString& origem, const QString& destino);

    /**
     * @brief Desfaz o último/qualquer merge cuja origem seja `origem` (reversível).
     *
     * Remove a entrada `origem→*` do mapa. Retorna true se havia um redirect a
     * desfazer. Como `fundir` mantém o grafo plano, remover a aresta de `origem`
     * basta para o falante reaparecer na exibição.
     *
     * @param redirects Mapa mutado in-place.
     * @param origem    Falante_id cujo merge será desfeito.
     * @return true se um redirect foi removido.
     */
    static bool desfazer(QMap<QString, QString>& redirects, const QString& origem);
};
