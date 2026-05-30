#pragma once

/**
 * @brief Erros de início de download de modelos (ID-118 sub-PR c, ADR-0003).
 *
 * Domínio: IDownloadModelos. Enum POR DOMÍNIO (ADR-0003), espelhando
 * ErroArmazenamento/ErroCripto/ErroDb. Cobre o retorno de baixarModelo/
 * baixarModeloDeUrl (sucesso = início do download). Falhas DURANTE o download
 * (rede, checksum) continuam reportadas de forma assíncrona via o sinal
 * downloadErro(QString,QString) — este enum é só o "consegui iniciar?".
 */
enum class ErroModelo {
    ModeloDesconhecido,    ///< nome não está no catálogo de modelos disponíveis
    UrlInvalida,           ///< URL customizada vazia ou malformada (scheme/host)
    NomeDestinoInvalido,   ///< nomeDestino contém path traversal ou chars inválidos (ID-212)
    JaEmAndamento,         ///< já há um download em progresso (1 por vez)
    IoFalhou               ///< falha ao preparar arquivo temporário/diretório
};
