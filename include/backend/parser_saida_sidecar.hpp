#pragma once

#include "foundation/erros_sidecar.hpp"
#include "foundation/perfil_voz.hpp"
#include "foundation/resultado_analise.hpp"
#include <QByteArray>
#include <expected>

/**
 * @brief Parseia e valida o JSON de saída do sidecar Python (contrato v1, §0.3).
 *
 * Único ponto de entrada do stdout do sidecar no lado C++ — nunca confiar num
 * QJsonDocument cru vindo de fora do processo. Valida, NESTA ordem:
 *   1) o payload é JSON bem-formado e é um objeto (senão SaidaInvalida);
 *   2) `versao_contrato == 1` (senão VersaoContrato) — checado ANTES de
 *      interpretar qualquer outro campo, mesma ordem de `contrato.py::validar`
 *      ("versão antes de tudo, senão um payload de outra versão pode ter
 *      chaves que nem existem mais");
 *   3) `ok:false` → mapeia `erro.codigo` pro ErroSidecar correspondente
 *      (código desconhecido → SaidaInvalida, nunca assume);
 *   4) `ok:true` → campos obrigatórios presentes E consistência temporal
 *      (`inicio_ms <= fim_ms <= duracao_audio_ms`) em TODO intervalo
 *      (palavras, segmentos, turnos_overlap). Qualquer inconsistência →
 *      SaidaInvalida — a validação de forma é parte do contrato, não
 *      responsabilidade do chamador.
 *
 * Sem log de PII: o JSON carrega texto de paciente. Este parser nunca loga o
 * conteúdo — só o resultado tipado (sucesso) ou o ErroSidecar (falha).
 *
 * @param stdout_json bytes crus capturados do stdout do processo sidecar.
 */
[[nodiscard]] std::expected<ResultadoSidecar, ErroSidecar>
parsearSaidaSidecar(const QByteArray& stdout_json);

/**
 * @brief Parseia e valida o JSON de saída do sidecar em modo "enroll" (contrato v1, §0.2).
 *
 * Espelha parsearSaidaSidecar, mas para o payload menor do enroll (embedding
 * do médico), NESTA ordem:
 *   1) o payload é JSON bem-formado e é um objeto (senão SaidaInvalida);
 *   2) `versao_contrato == 1` (senão VersaoContrato) — checado antes de
 *      qualquer outro campo, mesma ordem de `contrato.py::validar`;
 *   3) `ok:false` → mapeia `erro.codigo` pro ErroSidecar correspondente
 *      (código desconhecido → SaidaInvalida);
 *   4) `ok:true` → `modo != "enroll"` é SaidaInvalida (payload de outro
 *      modo não é um perfil de voz); `embedding` ausente/vazio, `dim <= 0`
 *      ou `len(embedding) != dim` são SaidaInvalida (mesma checagem de
 *      consistência que `contrato.py::montar_saida_enroll` garante do lado
 *      Python — este parser não confia, revalida).
 *
 * Sem log de PII: nunca loga o embedding (biometria de voz) nem o
 * modeloEmbedding em caso de erro — só o ErroSidecar tipado.
 *
 * @param stdout_json bytes crus capturados do stdout do processo sidecar.
 */
[[nodiscard]] std::expected<PerfilVoz, ErroSidecar>
parsearSaidaEnroll(const QByteArray& stdout_json);
