#ifndef GERENCIADOR_EMBEDDINGS_HPP
#define GERENCIADOR_EMBEDDINGS_HPP

#include <vector>
#include <QString>
#include <memory>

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
    ~GerenciadorEmbeddings() = default;

    // Embeddings
    [[nodiscard]] std::vector<float> extrairEmbedding(const std::vector<float>& audio) const;
    [[nodiscard]] float similaridade(const std::vector<float>& a, const std::vector<float>& b) const;

    // Speakers conhecidos
    void salvarEmbeddingMedico(const QString& caminho);
    bool carregarEmbeddingMedico(const QString& caminho);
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

#endif // GERENCIADOR_EMBEDDINGS_HPP
