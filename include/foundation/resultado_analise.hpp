#pragma once

#include <QMap>
#include <QMetaType>
#include <QString>
#include <QStringList>
#include <QVector>
#include <cstdint>

/**
 * @struct PalavraFinal
 * @brief Palavra transcrita, alinhada no tempo e atribuída a um falante (saída do sidecar).
 *
 * Camada: Foundation. Tipo valor puro — sem herança, sem QObject, sem virtual
 * (mesmo padrão de SegmentoTranscricao, cf. segmento_transcricao.hpp).
 */
struct PalavraFinal {
    int64_t inicio_ms = 0; ///< início da palavra, ms relativos ao início do áudio
    int64_t fim_ms = 0;    ///< fim da palavra, ms relativos ao início do áudio
    QString texto;
    QString falante;      ///< rótulo bruto do clustering ("pessoa_0", "pessoa_1", ...)
    float score = 0.0f;   ///< confiança do alinhamento/ASR [0.0, 1.0]
    bool overlap = false; ///< true se a palavra cai numa janela de fala sobreposta
};

/**
 * @struct SegmentoFinal
 * @brief Segmento de fala final (pós-diarização em lote), pronto para export/UI.
 */
struct SegmentoFinal {
    int64_t inicio_ms = 0;
    int64_t fim_ms = 0;
    QString texto;
    QString falante;
    bool overlap = false; ///< true se o segmento contém trecho de fala sobreposta
};

/**
 * @struct TurnoOverlap
 * @brief Janela temporal em que 2+ falantes falam simultaneamente.
 */
struct TurnoOverlap {
    int64_t inicio_ms = 0;
    int64_t fim_ms = 0;
    QStringList falantes; ///< rótulos brutos dos falantes envolvidos (>= 2)
};

/**
 * @struct InfoFalante
 * @brief Metadados de um rótulo de clustering (`pessoa_N`) após reconciliação.
 */
struct InfoFalante {
    QString rotulo_sugerido;          ///< "MEDICO" ou o próprio rótulo bruto (pessoa_N)
    float similaridade_medico = 0.0f; ///< cos_sim contra o embedding do médico [-1.0, 1.0]
};

/**
 * @struct ResultadoSidecar
 * @brief Resultado completo de uma análise em lote do sidecar (modo "diarize").
 *
 * Data model central da integração C++<->sidecar (W-M2, pivô híbrido). Transporta
 * TODA a saída do JSON do contrato (§0.3) já validada e tipada — ver
 * parsearSaidaSidecar (include/backend/parser_saida_sidecar.hpp), único produtor.
 *
 * Tipo valor puro — sem herança, sem QObject, sem virtual.
 * Registrado como metatype para uso em sinais Qt cross-thread (lição ID-15).
 */
struct ResultadoSidecar {
    int64_t duracao_audio_ms = 0;
    QVector<SegmentoFinal> segmentos;
    QVector<PalavraFinal> palavras;
    QVector<TurnoOverlap> turnosOverlap;
    QMap<QString, InfoFalante> mapaFalantes; ///< chave = rótulo bruto ("pessoa_0", ...)
};

Q_DECLARE_METATYPE(ResultadoSidecar)
