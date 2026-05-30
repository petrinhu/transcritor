#pragma once

#include <vector>
#include <QString>
#include <memory>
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

    // ID-146: cripto obrigatório — dado biométrico não é salvo/lido em plaintext
    void salvarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    bool carregarEmbeddingMedico(const QString& caminho, ICriptografia* cripto);
    void adicionarFalante(const QString& nome, const std::vector<float>& embedding);
    void limparFalantes();

private:
    struct SpeakerData {
        QString nome;
        std::vector<float> embedding;
    };
    std::vector<SpeakerData> falantes_;
    std::vector<float> embeddingMedico_;
};

