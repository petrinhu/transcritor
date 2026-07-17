#pragma once

#include <QMetaType>
#include <QString>
#include <QVector>

/**
 * @struct PerfilVoz
 * @brief Embedding de voz do médico, saída do sidecar em modo "enroll".
 *
 * Camada: Foundation. Tipo valor puro — sem herança, sem QObject, sem virtual
 * (mesmo padrão de ResultadoSidecar, cf. resultado_analise.hpp). Produzido
 * por parsearSaidaEnroll (include/backend/parser_saida_sidecar.hpp).
 *
 * Registrado como metatype para atravessar sinal Qt cross-thread (lição
 * ID-15) — o `qRegisterMetaType<PerfilVoz>()` correspondente fica pro ponto
 * de composição (T4, outra onda), não faz parte deste tipo valor.
 */
struct PerfilVoz {
    QVector<float> embedding; ///< embedding do médico, já validado (dim == embedding.size())
    int dim = 0;              ///< dimensão declarada pelo sidecar (deve bater com embedding.size())
    QString modeloEmbedding;  ///< modelo que gerou o embedding (ex.: "pyannote-community-1")
};

Q_DECLARE_METATYPE(PerfilVoz)
