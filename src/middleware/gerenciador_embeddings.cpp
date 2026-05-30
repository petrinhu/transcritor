#include "middleware/gerenciador_embeddings.hpp"
#include <QFile>
#include <QDataStream>
#include <QDebug>
#include <openssl/crypto.h>  // ID-175: OPENSSL_cleanse de embeddings biométricos em RAM

namespace {
/**
 * @brief ID-175: zera fisicamente um vetor de floats biométricos (LGPD art. 11).
 *
 * std::vector<float>::clear() libera o slot mas NÃO apaga os bytes do voice
 * fingerprint do heap. OPENSSL_cleanse zera com barreira contra dead-store
 * elimination; em seguida shrink_to_fit() libera a capacidade já zerada.
 */
void zeroarVetorFloat(std::vector<float>& v) {
    if (!v.empty()) {
        OPENSSL_cleanse(v.data(), v.size() * sizeof(float));
    }
    v.clear();
    v.shrink_to_fit();
}

/**
 * @brief ID-175: zera o conteúdo bruto de um QByteArray que contém PII/biométrico.
 *
 * QByteArray destruído normalmente apenas devolve o bloco ao heap sem apagar os
 * bytes. Para o blob de floats em claro (plaintext biométrico) usamos
 * OPENSSL_cleanse sobre o buffer mutável antes de o escopo soltá-lo.
 */
void cleanseByteArray(QByteArray& b) {
    if (!b.isEmpty()) {
        OPENSSL_cleanse(b.data(), static_cast<size_t>(b.size()));
    }
}
}  // namespace

GerenciadorEmbeddings::GerenciadorEmbeddings() = default;

GerenciadorEmbeddings::~GerenciadorEmbeddings() {
    // ID-175: zeroing de TODO dado biométrico (voice fingerprint) antes de o heap
    // ser liberado. O destrutor implícito apenas destruía os std::vector, deixando
    // os bytes recuperáveis em RAM/swap (LGPD art. 11).
    zeroarVetorFloat(embeddingMedico_);
    for (auto& s : falantes_) {
        zeroarVetorFloat(s.embedding);
    }
    falantes_.clear();
}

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
    // ID-175: rawBytes/base64 são cópias em claro do voice fingerprint (PII/biométrico).
    // Zeramos ambos com OPENSSL_cleanse em todos os caminhos de saída — o blob cifrado
    // (*enc) pode persistir, mas o plaintext nunca sobrevive em RAM.
    QByteArray base64 = rawBytes.toBase64();
    auto enc = cripto->criptografarTexto(QString::fromLatin1(base64));
    cleanseByteArray(base64);
    if (!enc) {
        qCritical() << "GerenciadorEmbeddings: criptografia falhou";
        cleanseByteArray(rawBytes);
        return;
    }

    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly))
        qWarning() << "GerenciadorEmbeddings: falha ao salvar embedding médico";
    else
        arquivo.write(*enc);

    cleanseByteArray(rawBytes);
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

    // ID-175: base64Latin1/rawBytes são o voice fingerprint em claro (PII/biométrico).
    // Devem ser zerados com OPENSSL_cleanse em todos os caminhos de saída.
    QByteArray base64Latin1 = base64Str->toLatin1();
    QByteArray rawBytes = QByteArray::fromBase64(base64Latin1);
    cleanseByteArray(base64Latin1);

    size_t numFloats = static_cast<size_t>(rawBytes.size()) / sizeof(float);
    if (numFloats == 0) {
        cleanseByteArray(rawBytes);
        return false;
    }

    // ID-175: zera qualquer embedding biométrico anterior antes de sobrescrever.
    zeroarVetorFloat(embeddingMedico_);
    const float* floatData = reinterpret_cast<const float*>(rawBytes.constData());
    embeddingMedico_.assign(floatData, floatData + numFloats);
    cleanseByteArray(rawBytes);
    return true;
}

void GerenciadorEmbeddings::adicionarFalante(const QString& nome, const std::vector<float>& embedding) {
    falantes_.push_back({nome, embedding});
}

void GerenciadorEmbeddings::limparFalantes() {
    // ID-175: zera o voice fingerprint de cada falante ANTES de soltar os slots —
    // clear() sozinho deixaria os bytes biométricos recuperáveis no heap (LGPD art. 11).
    for (auto& s : falantes_) {
        zeroarVetorFloat(s.embedding);
    }
    falantes_.clear();
}
