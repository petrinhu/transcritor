#pragma once

#include "foundation/IMotorDiarizacao.hpp"
#include <QObject>
#include <QString>
#include <memory>
#include <vector>

/**
 * @file motor_diarizacao_pyannote.hpp
 * @brief Adapter: orquestrador de diarização C++ puro (pyannote + ECAPA + Silero).
 *
 * Camada: Backend (ID-142, W6). Implementa IMotorDiarizacao combinando os building
 * blocks já entregues nos batches anteriores:
 *   - SegmentadorPyannote (ID-138): segmentação temporal por turno de fala.
 *   - GerenciadorEmbeddings (ID-139): extração de embedding ECAPA-TDNN (VoxCeleb).
 *   - VadSilero (ID-141): VAD neural (consumido a montante; reservado para o pipeline).
 *
 * MANDATO (W6): ZERO Python em runtime. Toda a inferência é ONNX Runtime + C++ nativo.
 * `ldd build/transcritor | grep python` deve retornar vazio.
 *
 * Seleção em runtime via QSettings["diarizacao/motor"]:
 *   - "pyannote": carrega SegmentadorPyannote + GerenciadorEmbeddings (ONNX).
 *   - "ecapa" (default) / qualquer outro: modo legado (somente GerenciadorEmbeddings).
 *
 * Degradação graciosa: se qualquer modelo ONNX falhar ao carregar, inicializar() emite
 * qWarning e segue em MODO DEGRADADO — a lógica de identificação (greedy com âncora no
 * médico) opera sobre embeddings em RAM, exatamente como MotorDiarizacao (ID-10/ID-143),
 * independente de o modelo estar presente. inicializar() retorna true desde que o
 * extrator de embeddings esteja utilizável (mesmo em modo stub).
 *
 * Threading: identificarFalante/registrarMedico/reset são serializados por
 * std::mutex (mesmo invariante do ID-143: protege embeddingMedico_ + falantes_ de
 * push_back/clear concorrentes do worker QtConcurrent do pipeline).
 *
 * LGPD: embedding de voz é dado biométrico (art. 11). O destrutor zera (OPENSSL_cleanse)
 * o embedding do médico e o de cada falante antes de liberar o heap (ID-175).
 */
class MotorDiarizacaoPyannoteCpp : public IMotorDiarizacao {
public:
    explicit MotorDiarizacaoPyannoteCpp(QObject* parent = nullptr);
    ~MotorDiarizacaoPyannoteCpp() override;

    MotorDiarizacaoPyannoteCpp(const MotorDiarizacaoPyannoteCpp&)            = delete;
    MotorDiarizacaoPyannoteCpp& operator=(const MotorDiarizacaoPyannoteCpp&) = delete;
    MotorDiarizacaoPyannoteCpp(MotorDiarizacaoPyannoteCpp&&)                 = delete;
    MotorDiarizacaoPyannoteCpp& operator=(MotorDiarizacaoPyannoteCpp&&)      = delete;

    // ─── IMotorDiarizacao ──────────────────────────────────────────────────────
    bool inicializar() override;
    std::vector<float> extrairEmbedding(const IAudioFrame& frame) override;
    float compararEmbeddings(const std::vector<float>& emb1,
                             const std::vector<float>& emb2) override;
    void registrarMedico(const std::vector<float>& embedding) override;
    QString identificarFalante(const std::vector<float>& embedding) override;

    /// Método extra do adapter (paridade com MotorDiarizacao): reinicia a sessão de
    /// pacientes preservando o perfil vocal do médico (ID-10).
    void reset();

    /// Lê QSettings["diarizacao/motor"]; default "ecapa". Estático (testável sem instância).
    static QString motorSelecionado();

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
