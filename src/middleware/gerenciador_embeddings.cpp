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

void GerenciadorEmbeddings::salvarEmbeddingMedico(const QString& caminho, ICriptografia* cripto) {
    // ID-146: dado biométrico (voice fingerprint) — cifra obrigatória
    if (!cripto) {
        qCritical() << "GerenciadorEmbeddings: salvarEmbeddingMedico sem cripto — abortando (fail-secure)";
        return;
    }
    if (embeddingMedico_.empty()) return;

    QByteArray rawBytes(reinterpret_cast<const char*>(embeddingMedico_.data()),
                        static_cast<int>(embeddingMedico_.size() * sizeof(float)));
    auto enc = cripto->criptografarTexto(QString::fromLatin1(rawBytes.toBase64()));
    if (!enc) { qCritical() << "GerenciadorEmbeddings: criptografia falhou"; return; }

    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly))
        qWarning() << "GerenciadorEmbeddings: falha ao salvar embedding médico";
    else
        arquivo.write(*enc);
}

bool GerenciadorEmbeddings::carregarEmbeddingMedico(const QString& caminho, ICriptografia* cripto) {
    // ID-146: dado biométrico — recusa leitura sem cripto (fail-secure)
    if (!cripto) {
        qCritical() << "GerenciadorEmbeddings: carregarEmbeddingMedico sem cripto — abortando";
        return false;
    }
    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::ReadOnly)) return false;

    // ID-118: dado biométrico ilegível (falha GCM/formato) → recusa (fail-secure).
    auto base64Str = cripto->descriptografarTexto(arquivo.readAll());
    if (!base64Str) return false;

    QByteArray rawBytes = QByteArray::fromBase64(base64Str->toLatin1());
    size_t numFloats = static_cast<size_t>(rawBytes.size()) / sizeof(float);
    if (numFloats == 0) return false;

    const float* floatData = reinterpret_cast<const float*>(rawBytes.constData());
    embeddingMedico_.assign(floatData, floatData + numFloats);
    return true;
}

void GerenciadorEmbeddings::adicionarFalante(const QString& nome, const std::vector<float>& embedding) {
    falantes_.push_back({nome, embedding});
}

void GerenciadorEmbeddings::limparFalantes() {
    falantes_.clear();
}
