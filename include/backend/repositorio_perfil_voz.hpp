#pragma once

#include "foundation/ICriptografia.hpp"
#include "foundation/erros_db.hpp"
#include "foundation/perfil_voz.hpp"
#include <expected>
#include <memory>
#include <optional>

class Criptografia; // fwd decl — só o .cpp precisa do tipo concreto (utils/criptografia.hpp)

/**
 * @brief Repositório NOVO e dedicado do perfil de voz do médico (W-M3/T3, decisão
 *        Q-B=B1 do líder: repositório dedicado, NÃO reusar a persistência legada).
 *
 * Camada: Backend (adapter de persistência). NÃO reusa GerenciadorEmbeddings
 * (embedding_medico.enc do legado, ID-226/ID-271) — o formato aqui é VERSIONADO
 * (magic "TPV1" + versão + dim + modelo), o que fecha a ambiguidade do legado
 * onde 192-dim (CAM++) e 256-dim (variantes antigas) eram indistinguíveis no
 * arquivo. Espelha o padrão de criptografia/permissão/retenção do legado
 * (src/middleware/gerenciador_embeddings.cpp: gravarEmbeddingCifrado/
 * carregarEmbeddingMedico/embeddingExpirado/revogarEmbeddingMedico) em arquivo
 * próprio (perfil_voz_medico.enc).
 *
 * LGPD: PerfilVoz::embedding é dado BIOMÉTRICO (art. 5º, II — categoria sensível;
 * art. 11). Cifrado AES-256-GCM (via ICriptografia), arquivo gravado com
 * permissão 0600, plaintext zerado em RAM em TODO caminho de saída
 * (OPENSSL_cleanse — sucesso e falha), revogação acionável pelo titular
 * (art. 18, VI) e retenção opcional (art. 16, I) via SK::kEmbeddingRetencaoDias
 * — a MESMA chave do legado (a política de retenção biométrica é única no app;
 * só a âncora de data de criação é nova: SK::kPerfilVozDataCriacao).
 *
 * DIP/testabilidade (padrão de ownership duplo, cf. ID-90/DerivadorArgon2id):
 * `cripto` nulo (default) resolve a chave-mestra do PROCESSO via
 * ChaveMestra::doProcesso() e monta um Criptografia real internamente — caminho
 * de PRODUÇÃO. Testes injetam um ICriptografia* (fake) explícito no construtor
 * para round-trip determinístico sem depender do keystore do SO (o
 * once_flag process-wide de ChaveMestra::doProcesso() tornaria testes de
 * cripto-indisponível não-determinísticos se dependessem do keyring real).
 */
class RepositorioPerfilVoz {
public:
    explicit RepositorioPerfilVoz(ICriptografia* cripto = nullptr);
    ~RepositorioPerfilVoz();

    /**
     * @brief Grava o perfil de voz cifrado no path canônico (0600).
     *
     * Fail-secure (ID-146): sem cripto disponível (keyring indisponível na
     * produção, ou fake indisponível em teste) => NÃO grava plaintext, retorna
     * erro. Grava a data de criação (SK::kPerfilVozDataCriacao) só APÓS
     * persistir o arquivo com sucesso — nunca uma âncora de retenção órfã.
     *
     * @return Ok(void) em sucesso; unexpected(ErroDb::CifraFalhou) se não há
     *         cripto disponível OU a cifra AES-GCM falhou; unexpected(ErroDb::
     *         IoFalhou) se a abertura/escrita do arquivo falhou.
     */
    [[nodiscard]] std::expected<void, ErroDb> salvar(const PerfilVoz& perfil);

    /**
     * @brief Carrega o perfil de voz do path canônico.
     *
     * std::nullopt (NÃO é erro) quando: arquivo ausente; cripto indisponível;
     * blob adulterado/corrompido (a tag AES-GCM autentica — falha de
     * autenticação e formato inválido são tratadas igual: nullopt + qWarning,
     * sem detalhar a causa ao chamador, que não precisa distingui-las aqui).
     */
    [[nodiscard]] std::optional<PerfilVoz> carregar() const;

    /// Remove o arquivo do perfil e a âncora de retenção. Idempotente — chamar
    /// sem perfil persistido não é erro (o invariante é "não sobrevive").
    void revogar();

    /// LGPD art. 16, I: true se a retenção (SK::kEmbeddingRetencaoDias, MESMA
    /// chave do legado) venceu. Sem data de criação registrada => false
    /// (fail-secure: não expira o que não tem origem conhecida — ID-226).
    [[nodiscard]] bool expirado() const;

private:
    ICriptografia* cripto_ = nullptr; ///< sempre aponta pro cripto correto (injetado ou owned)
    std::unique_ptr<Criptografia>
        ownedCripto_; ///< criado só quando cripto==nullptr E a chave resolve
};
