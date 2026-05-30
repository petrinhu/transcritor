#pragma once

#include <vector>
#include <QString>
#include <memory>
#include <expected>
#include "foundation/ICriptografia.hpp"

/**
 * @class GerenciadorEmbeddings
 * @brief Gerencia embeddings de speakers para diarização
 *
 * Camada: Middleware
 * Responsabilidade: Extrair e comparar embeddings de áudio
 */
class GerenciadorEmbeddings {
public:
    GerenciadorEmbeddings();
    // ID-175: destrutor definido no .cpp — zera (OPENSSL_cleanse) todos os embeddings
    // biométricos (médico + falantes) antes de liberar o heap (LGPD art. 11).
    ~GerenciadorEmbeddings();

    // Embeddings
    [[nodiscard]] std::vector<float> extrairEmbedding(const std::vector<float>& audio) const;
    [[nodiscard]] float similaridade(const std::vector<float>& a, const std::vector<float>& b) const;

    // ID-146: cripto obrigatório — dado biométrico não é salvo/lido em plaintext.
    // ID-226: salvar também carimba a data de criação (SK::kEmbeddingDataCriacao),
    // âncora do prazo de retenção LGPD (art. 16, I).
    void salvarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    bool carregarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    void adicionarFalante(const QString& nome, const std::vector<float>& embedding);
    void limparFalantes();

    // ─── ID-226: retenção + revogação do template biométrico (LGPD art. 11/16/18) ──

    /**
     * @brief Indica se o template biométrico ultrapassou o prazo de retenção.
     *
     * Lê SK::kEmbeddingDataCriacao (ISO-8601) e SK::kEmbeddingRetencaoDias do QSettings.
     *  - Sem data de criação registrada  → false (fail-secure: não expira origem desconhecida).
     *  - kEmbeddingRetencaoDias <= 0      → false (retenção ilimitada, default seguro).
     *  - (agora - data_criacao) > N dias  → true  (template caducado, deve ser revogado).
     *
     * Consulta pura (não muta estado nem o disco) — apenas reporta a política vigente.
     */
    [[nodiscard]] bool embeddingExpirado() const;

    /**
     * @brief Revoga (apaga) o template biométrico do médico — direito do titular
     *        (LGPD art. 18, VI: eliminação de dado pessoal tratado com consentimento).
     *
     * Acionável pelo titular do dado (o médico). A operação:
     *   1. Zera embeddingMedico_ em RAM com OPENSSL_cleanse (ID-175) — sem rastro em heap/swap.
     *   2. Remove o arquivo cifrado do template em QStandardPaths::AppConfigLocation.
     *   3. Remove SK::kEmbeddingDataCriacao do QSettings (sem âncora de retenção órfã).
     *
     * Idempotente e fail-secure: se o arquivo nunca existiu, a revogação ainda
     * SUCEDE (o invariante é "template não sobrevive"); só retorna unexpected quando
     * um arquivo existente NÃO pôde ser removido (I/O), pois aí o dado persistiria.
     *
     * @return Ok(void) em sucesso; unexpected(motivo) se a remoção de I/O falhou.
     */
    [[nodiscard]] std::expected<void, QString> revogarEmbeddingMedico();

private:
    struct SpeakerData {
        QString nome;
        std::vector<float> embedding;
    };
    std::vector<SpeakerData> falantes_;
    std::vector<float> embeddingMedico_;
};

