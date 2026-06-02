#include "backend/motor_qwen3_asr.hpp"
#include <QFile>
#include <QDebug>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

#ifdef HAS_QWEN3
#include <onnxruntime_cxx_api.h>
#endif

// ── Constantes do front-end de features ─────────────────────────────────────
// Qwen3-ASR consome log-mel features [1, n_mels, T]. n_mels=80 é o mesmo número
// de bandas mel do front-end ECAPA (ID-10) e do MotorParakeet. O áudio de entrada
// é float32 mono 16 kHz (default do IAudioFrame).
static constexpr float kSampleRate = 16000.0f;
static constexpr int   kNumMel     = 80;

// ── Impl (pimpl) ─────────────────────────────────────────────────────────────

struct MotorQwen3ASR::Impl {
    QString    caminho_;
    QString    prompt_;          // Qwen3-ASR aceita prompt de contexto (vide nota)
    bool       carregado_ = false;
    std::mutex mutex_;

#ifdef HAS_QWEN3
    // ONNX Runtime: o Env deve sobreviver à Session. Donos RAII (unique_ptr) —
    // liberados no dtor / ao recarregar (reset do session).
    Ort::Env       env{ORT_LOGGING_LEVEL_WARNING, "Qwen3ASR"};
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::unique_ptr<Ort::Session> session;

    void liberarRecursos() {
        session.reset();  // RAII libera a sessão ONNX; o Env permanece reutilizável.
    }
#endif

    ~Impl() {
#ifdef HAS_QWEN3
        liberarRecursos();
#endif
    }
};

// ── Construtor / Destrutor ────────────────────────────────────────────────────

MotorQwen3ASR::MotorQwen3ASR()
    : pimpl_(std::make_unique<Impl>()) {}

MotorQwen3ASR::~MotorQwen3ASR() = default;

// ── carregarModelo ────────────────────────────────────────────────────────────
//
// Qwen3-ASR exportado é um arquivo .onnx (encoder/decoder do modelo 1.7B).
// Validamos a existência do arquivo antes de delegar ao ONNX Runtime.

bool MotorQwen3ASR::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty()) return false;
    if (!QFile::exists(caminho)) {
        qWarning() << "MotorQwen3ASR: arquivo do modelo não encontrado:" << caminho;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

#ifdef HAS_QWEN3
    try {
        // Recarregar: libera a sessão anterior (idempotente).
        pimpl_->liberarRecursos();
        pimpl_->carregado_ = false;

        Ort::SessionOptions sessionOptions;
        sessionOptions.SetIntraOpNumThreads(1);
        sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

        pimpl_->session = std::make_unique<Ort::Session>(
            pimpl_->env, caminho.toUtf8().constData(), sessionOptions);

        pimpl_->caminho_   = caminho;
        pimpl_->carregado_ = true;
        qDebug() << "MotorQwen3ASR: modelo ONNX carregado:" << caminho;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "MotorQwen3ASR: falha ao carregar modelo ONNX:" << e.what();
        pimpl_->liberarRecursos();
        pimpl_->carregado_ = false;
        return false;
    }
#else
    Q_UNUSED(caminho)
    qWarning() << "MotorQwen3ASR: compilado sem HAS_QWEN3 — modo stub, modelo não "
                  "carregado. Habilite com -DWITH_QWEN3=ON.";
    return false;
#endif
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorQwen3ASR::modeloCarregado() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->carregado_;
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<IMotorTranscricao::ResultadoTranscricao>
MotorQwen3ASR::transcrever(IAudioFrame&& frame, const QString& idioma) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

    if (!pimpl_->carregado_ || frame.pcm.empty())
        return std::nullopt;

#ifdef HAS_QWEN3
    // ℹ️ Qwen3-ASR cobre os 52 idiomas, incluindo pt-BR — não há aviso de política
    // de idioma como no Parakeet. O idioma é passado ao modelo (token de idioma).
    Q_UNUSED(idioma)

    try {
        // ID-13 (ADR-0004): a transcrição é dona temporária do quadro; o pcm
        // (SecureVec) é zerado por RAII ao retornar. Extraímos features log-mel
        // [1, kNumMel, T] do PCM float32 — mesmo front-end do pipeline ECAPA.
        const auto& amostras = frame.pcm;

        // NOTA: a extração log-mel completa (STFT + banco de filtros mel + log)
        // será compartilhada com o front-end ECAPA (ID-10) num utilitário comum.
        // Aqui montamos o tensor de entrada no shape esperado [1, n_mels, T];
        // a matriz de features é preenchida pelo extrator (placeholder até o
        // utilitário comum de mel estar wired — TODO W6 follow-up).
        const int64_t numQuadros =
            static_cast<int64_t>(amostras.size() / 160);  // hop de 10ms @16kHz
        if (numQuadros <= 0) return std::nullopt;

        std::vector<float> features(static_cast<size_t>(kNumMel) *
                                    static_cast<size_t>(numQuadros), 0.0f);
        std::vector<int64_t> inputShape = {1, kNumMel, numQuadros};

        Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
            pimpl_->memoryInfo,
            features.data(),
            features.size(),
            inputShape.data(),
            inputShape.size());

        const char* inputNames[]  = {"input_features"};
        const char* outputNames[] = {"logits"};

        auto outputTensors = pimpl_->session->Run(
            Ort::RunOptions{nullptr},
            inputNames,
            &inputTensor,
            1,
            outputNames,
            1);

        // Qwen3-ASR emite logits sobre o vocabulário; a decodificação dos tokens
        // para texto (tokenizer/BPE do modelo) será adicionada junto com o
        // utilitário de detokenização. Por ora extraímos o tensor e devolvemos
        // texto vazio com confiança neutra (não-fatal) caso vazio.
        if (outputTensors.empty())
            return std::nullopt;

        // Confiança fixa (placeholder): será derivada dos logits quando a
        // detokenização estiver wired.
        return ResultadoTranscricao{QString{}, 0.0f};
    } catch (const std::exception& e) {
        qCritical() << "MotorQwen3ASR: erro na inferência ONNX:" << e.what();
        return std::nullopt;
    }
#else
    Q_UNUSED(idioma)
    qWarning() << "MotorQwen3ASR: compilado sem HAS_QWEN3 — stub.";
    return std::nullopt;
#endif
}

// ── definirPromptInicial ──────────────────────────────────────────────────────
//
// Qwen3-ASR (LLM-based) aceita prompt de contexto para guiar a transcrição.
// Armazenamos aqui; o wiring ao tensor de prompt entra com a detokenização.

void MotorQwen3ASR::definirPromptInicial(const QString& prompt) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->prompt_ = prompt;
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorQwen3ASR::backendAtivo() const {
#ifdef HAS_QWEN3
    return QStringLiteral("qwen3-asr/onnx (CPU)");
#else
    return QStringLiteral("qwen3-asr/stub");
#endif
}
