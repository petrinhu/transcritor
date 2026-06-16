#pragma once

#include "foundation/secure_memory.hpp" // SecureVec (PCM auto-zerável, LGPD)
#include <QString>
#include <QtGlobal> // qint64
#include <vector>

/**
 * @file IDiarizadorLote.hpp
 * @brief Port: diarização de falantes em LOTE (estilo whisperX), pós-gravação.
 *
 * Camada: Foundation (porta de saída para o Backend de diarização em lote).
 * Implementado por: MotorDiarizacaoSherpa (Backend, sherpa OfflineSpeakerDiarization).
 *
 * ── Por que uma porta NOVA (e não estender IMotorDiarizacao) ──────────────────
 * IMotorDiarizacao é PER-SEGMENTO (extrai embedding de um quadro → identifica
 * incrementalmente). Esse modelo over-segmenta: na prática cada fala vira uma
 * pessoa nova (comprovado quebrado). A virada arquitetural (R2, aprovada pelo
 * líder) é diarizar a gravação INTEIRA de uma vez quando ela PARA — clustering
 * global sobre todo o áudio, que é o que separa vozes de forma consistente.
 * Esse contrato é fundamentalmente diferente (lote vs. streaming), logo é uma
 * porta separada — não se infla nem se quebra a porta existente (ISP/OCP).
 *
 * ── Invariante de rotulagem (NÃO-NEGOCIÁVEL, decisão do líder) ────────────────
 * Os falantes são rotulados `pessoa_0`, `pessoa_1`, ... por ORDEM DE PRIMEIRA
 * APARIÇÃO no tempo (o cluster cujo segmento mais cedo aparece é `pessoa_0`).
 * Clustering NÃO-SUPERVISIONADO PURO: NÃO há "MEDICO", NÃO há âncora de papel por
 * voz. O usuário renomeia os falantes depois, na UI. O `int speaker` cru do
 * mecanismo de clustering NÃO é exposto — ele é arbitrário e não respeita a ordem
 * temporal; a porta entrega já o rótulo estável por aparição.
 *
 * ── LGPD ──────────────────────────────────────────────────────────────────────
 * O PCM de entrada é dado biométrico de voz (art. 11). A porta o recebe como
 * `SecureVec` (ZeroingAllocator) por referência const — o diarizador NÃO retém o
 * áudio e qualquer cópia plaintext interna é zerada (OPENSSL_cleanse) em todos os
 * caminhos de saída. O retorno (start/end/rótulo) é metadado, não-PII.
 *
 * NÃO é QObject: contrato puro, sem sinais. A natureza em-lote (chamada bloqueante
 * que devolve o resultado completo) dispensa sinais de progresso na porta.
 */

/**
 * @struct SegmentoFalante
 * @brief Um turno de fala atribuído a um falante (resultado da diarização).
 *
 * Tempos em milissegundos (qint64) — granularidade do pipeline de transcrição.
 * `pessoa_id` é o rótulo estável por ordem de aparição ("pessoa_0", "pessoa_1", …),
 * NÃO o id de cluster cru. Os segmentos vêm ordenados por `inicio_ms` crescente.
 */
struct SegmentoFalante {
    qint64 inicio_ms = 0;
    qint64 fim_ms = 0;
    QString pessoa_id;
};

/**
 * @brief Port: diariza uma gravação completa em turnos de fala por falante.
 */
class IDiarizadorLote {
public:
    virtual ~IDiarizadorLote() = default;

    /**
     * @brief Diariza o PCM mono completo, devolvendo turnos por falante.
     *
     * @param pcm16k   PCM mono em float [-1,1] (SecureVec; zerado pelo allocator).
     * @param sampleRate Taxa de amostragem do `pcm16k` (tipicamente 16000 Hz).
     * @return Segmentos ordenados por `inicio_ms`, com `pessoa_id` rotulado por
     *         ORDEM DE PRIMEIRA APARIÇÃO. Vetor vazio se não houver fala detectada
     *         ou se o motor não estiver utilizável (modelos ausentes).
     *
     * `const`: a diarização não muda o estado observável do motor (idempotente
     * para a mesma entrada). NÃO retém o áudio.
     */
    [[nodiscard]] virtual std::vector<SegmentoFalante> diarizar(const SecureVec<float>& pcm16k,
                                                                int sampleRate) const = 0;
};
