#pragma once

/**
 * @brief Erros distinguíveis de persistência SQLite criptografada (ID-118, ADR-0003).
 *
 * Camada: Foundation (ao lado das portas IRepositorioSessao/Segmentos/AliasMap).
 *
 * Fail-secure por tipo (lição ID-169): o TIPO do erro guia a reação do chamador —
 * senha errada → re-pedir; senha vazia → exigir senha; banco fechado → abrir antes.
 * Substitui o `bool` opaco que não distinguia "senha errada" de "I/O falhou" de
 * "registro inexistente". Espelha ErroArmazenamento (ID-169) e ErroCripto (sub-PR a).
 *
 * Nota de leitura vazia ≠ erro: uma consulta que não encontra linhas
 * (listarSessoes em banco vazio, carregarSegmentos de sessão sem segmentos,
 * carregarAliasMap de sessão sem aliases) é SUCESSO com coleção vazia
 * (std::expected com valor presente), NÃO um erro NaoEncontrado. NaoEncontrado
 * fica reservado a operações pontuais sobre um registro específico (ex.: carregar
 * uma sessão por id que não existe).
 */
enum class ErroDb {
    SenhaIncorreta,  ///< KEK derivada não decifra kek_check: senha/chave-mestra errada
    SenhaVazia,      ///< senha em branco rejeitada antes de qualquer I/O (ID-172) — KEK fraca
    BancoNaoAberto,  ///< operação exige conexão aberta (abrirBanco bem-sucedido) e não há
    SessaoInvalida,  ///< sessaoId <= 0 (precondição de salvarSegmento) — id fora de contrato
    CifraFalhou,     ///< criptografar/decifrar campo falhou (mapeado de ErroCripto) — fail-secure
    IoFalhou,        ///< QSqlQuery::exec / db.open / RAND_bytes falhou — I/O ou entropia indisponível
    NaoEncontrado    ///< registro pontual ausente (ex.: carregarSessao de id inexistente)
};
