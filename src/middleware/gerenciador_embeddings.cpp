#include "middleware/gerenciador_embeddings.hpp"
#include "utils/settings_keys.hpp"
#include <QFile>
#include <QDir>
#include <QDataStream>
#include <QDateTime>
#include <QSettings>
#include <QStandardPaths>
#include <QDebug>
#include <openssl/crypto.h>  // ID-175: OPENSSL_cleanse de embeddings biométricos em RAM

namespace {

/**
 * @brief ID-226: caminho canônico do template biométrico cifrado do médico.
 *
 * Espelha a convenção de path do projeto (motor_diarizacao.cpp e gerenciador_modelos.cpp
 * usam AppConfigLocation). Centraliza o local para que salvar/revogar concordem e para
 * que o teste possa isolar o I/O via QStandardPaths::setTestModeEnabled(true).
 */
QString caminhoEmbeddingMedico() {
    return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation)
           + "/embedding_medico.enc";
}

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
    if (!arquivo.open(QIODevice::WriteOnly)) {
        qWarning() << "GerenciadorEmbeddings: falha ao salvar embedding médico";
    } else {
        // ID-274 (CWE-732): template biométrico LGPD art.11 — 0600 obrigatório.
        arquivo.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        arquivo.write(*enc);
        arquivo.close();
        // ID-226: carimba a data de criação do template biométrico — âncora do prazo
        // de retenção (LGPD art. 16, I). Só gravamos APÓS persistir o template com
        // sucesso, para não criar uma data órfã sem dado correspondente.
        QSettings settings;
        settings.setValue(SK::kEmbeddingDataCriacao,
                          QDateTime::currentDateTime().toString(Qt::ISODate));
    }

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
    // ID-231: descriptografarTexto devolve SecureString (base64 do template, ASCII puro).
    // Ele se auto-zera ao fim do escopo; convertemos para QByteArray na borda para o decode.
    auto base64Str = cripto->descriptografarTexto(arquivo.readAll());
    if (!base64Str) return false;

    // ID-175: base64Latin1/rawBytes são o voice fingerprint em claro (PII/biométrico).
    // Devem ser zerados com OPENSSL_cleanse em todos os caminhos de saída.
    QByteArray base64Latin1(base64Str->data(), static_cast<int>(base64Str->size()));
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

bool GerenciadorEmbeddings::embeddingExpirado() const {
    // ID-226: política de retenção do template biométrico (LGPD art. 16, I).
    QSettings settings;

    const QString dataStr = settings.value(SK::kEmbeddingDataCriacao).toString();
    if (dataStr.isEmpty()) {
        // Sem data de criação registrada → não há relógio de retenção para avaliar.
        // Fail-secure: não declaramos expirado o que não tem origem conhecida.
        return false;
    }

    // 0 (ou negativo) = retenção ilimitada (default seguro): nunca expira.
    const int retencaoDias = settings.value(SK::kEmbeddingRetencaoDias, 0).toInt();
    if (retencaoDias <= 0) {
        return false;
    }

    const QDateTime dataCriacao = QDateTime::fromString(dataStr, Qt::ISODate);
    if (!dataCriacao.isValid()) {
        // Carimbo corrompido/ilegível → trata como sem data (fail-secure: não expira).
        return false;
    }

    const qint64 diasDecorridos = dataCriacao.daysTo(QDateTime::currentDateTime());
    return diasDecorridos > retencaoDias;
}

std::expected<void, QString> GerenciadorEmbeddings::revogarEmbeddingMedico() {
    // ID-226: revogação acionável pelo titular do dado biométrico (LGPD art. 18, VI).

    // 1. Zera o template em RAM (ID-175) — sem rastro do voice fingerprint em heap/swap.
    zeroarVetorFloat(embeddingMedico_);

    // 2. Remove o arquivo cifrado do template, se existir. Idempotente e fail-secure:
    //    a ausência do arquivo é sucesso (o invariante é "template não sobrevive");
    //    falha em remover um arquivo EXISTENTE é erro, pois o dado persistiria em disco.
    const QString caminho = caminhoEmbeddingMedico();
    if (QFile::exists(caminho)) {
        if (!QFile::remove(caminho)) {
            qCritical() << "GerenciadorEmbeddings: falha ao remover arquivo do embedding médico";
            return std::unexpected(QStringLiteral("falha de I/O ao remover template biométrico"));
        }
    }

    // 3. Remove a âncora de retenção do QSettings (sem data órfã sem dado).
    QSettings settings;
    settings.remove(SK::kEmbeddingDataCriacao);
    settings.sync();

    // ID-226: log sem PII (apenas a referência legal; nenhum nome/embedding).
    qInfo() << "GerenciadorEmbeddings: embedding médico revogado (LGPD art.18)";
    return {};
}
