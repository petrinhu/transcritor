#include "middleware/gerenciador_embeddings.hpp"
#include <QFile>
#include <QDataStream>
#include <QDebug>

GerenciadorEmbeddings::GerenciadorEmbeddings() = default;

std::vector<float> GerenciadorEmbeddings::extrairEmbedding([[maybe_unused]] const std::vector<float>& audio) const {
    // TODO: Implementar extração com modelo ONNX
    qDebug() << "GerenciadorEmbeddings: Extraindo embedding (stub)";
    return std::vector<float>(512, 0.0f);  // 512-dim embedding
}

float GerenciadorEmbeddings::similaridade(const std::vector<float>& a, const std::vector<float>& b) const {
    if (a.size() != b.size()) return 0.0f;
    
    float dot = 0.0f, normA = 0.0f, normB = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) {
        dot += a[i] * b[i];
        normA += a[i] * a[i];
        normB += b[i] * b[i];
    }
    
    if (normA < 1e-9f || normB < 1e-9f) return 0.0f;
    return dot / (std::sqrt(normA) * std::sqrt(normB));
}

void GerenciadorEmbeddings::salvarEmbeddingMedico(const QString& caminho) {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly)) {
        qWarning() << "Falha ao salvar embedding médico";
        return;
    }
    QDataStream out(&arquivo);
    for (float v : embeddingMedico_) {
        out << v;
    }
}

bool GerenciadorEmbeddings::carregarEmbeddingMedico(const QString& caminho) {
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly)) {
        return false;
    }
    QDataStream in(&arquivo);
    embeddingMedico_.clear();
    while (!in.atEnd()) {
        float v;
        in >> v;
        embeddingMedico_.push_back(v);
    }
    return !embeddingMedico_.empty();
}

void GerenciadorEmbeddings::adicionarFalante(const QString& nome, const std::vector<float>& embedding) {
    falantes_.push_back({nome, embedding});
}

void GerenciadorEmbeddings::limparFalantes() {
    falantes_.clear();
}
