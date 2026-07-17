#pragma once

/**
 * @brief Erros do ciclo de vida do sidecar Python (ADR-0003, enum POR DOMÍNIO).
 *
 * Domínio: sidecar Python (whisperX+pyannote) invocado como subprocesso pelo
 * C++ (W-M1/W-M2, pivô híbrido). Espelha ErroModelo/ErroDb/ErroCripto/
 * ErroArmazenamento — cada porta falível tem seu próprio enum, nunca um enum
 * unificado (acopla domínios sem necessidade).
 *
 * Os 4 primeiros valores são erros de PROCESSO (o sidecar nem chegou a
 * responder um JSON válido); os demais espelham 1:1 os códigos do contrato
 * JSON (`CODIGOS_ERRO` em sidecar/transcritor_sidecar/contrato.py) —
 * `erro.codigo == "PARAMS_INVALIDOS"` → ParamsInvalidos, etc. Ver
 * parsearSaidaSidecar (include/backend/parser_saida_sidecar.hpp) para o
 * único ponto de mapeamento código→enum.
 */
enum class ErroSidecar {
    SidecarAusente,  ///< binário/venv do sidecar não encontrado no disco
    Crash,           ///< processo terminou (sinal/exit != 0) sem JSON de erro no stdout
    Timeout,         ///< excedeu o timeout de execução configurado
    SaidaInvalida,   ///< stdout não é JSON válido, ou fere o contrato (campo
                     ///< ausente, tipo errado, inicio_ms>fim_ms, tempo fora
                     ///< de [0, duracao_audio_ms], código de erro desconhecido)
    VersaoContrato,  ///< versao_contrato do JSON != versão suportada pelo C++
    ParamsInvalidos, ///< erro.codigo == PARAMS_INVALIDOS
    WavAusente,      ///< erro.codigo == WAV_AUSENTE
    WavInvalido,     ///< erro.codigo == WAV_INVALIDO
    ModeloAusente,   ///< erro.codigo == MODELO_AUSENTE
    SemGpu,          ///< erro.codigo == SEM_GPU
    FalhaInferencia  ///< erro.codigo == FALHA_INFERENCIA
};
