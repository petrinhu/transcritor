#pragma once

#include "foundation/erros_sidecar.hpp"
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
