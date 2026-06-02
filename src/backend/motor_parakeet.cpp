#include "backend/motor_parakeet.hpp"
#include <QFile>
#include <QDebug>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <vector>

#ifdef HAS_PARAKEET
#include <onnxruntime_cxx_api.h>
#endif

// ── Constantes do front-end de features ─────────────────────────────────────
// Parakeet-TDT consome log-mel features [1, n_mels, T]. n_mels=80 é o mesmo
// número de bandas mel usado pelo front-end do pipeline ECAPA (ID-10). O áudio
// de entrada é float32 mono 16 kHz (default do IAudioFrame).
static constexpr float kSampleRate = 16000.0f;
static constexpr int   kNumMel     = 80;

// ── Impl (pimpl) ─────────────────────────────────────────────────────────────

struct MotorParakeet::Impl {
    QString    caminho_;
    QString    prompt_;          // mantido por simetria de contrato (Parakeet não usa)
    bool       carregado_ = false;
    std::mutex mutex_;

#ifdef HAS_PARAKEET
    // ONNX Runtime: o Env deve sobreviver à Session. Donos RAII (unique_ptr) —
    // liberados no dtor / ao recarregar (reset do session).
    Ort::Env       env{ORT_LOGGING_LEVEL_WARNING, "Parakeet"};
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    std::unique_ptr<Ort::Session> session;

    void liberarRecursos() {
        session.reset();  // RAII libera a sessão ONNX; o Env permanece reutilizável.
    }
#endif

    ~Impl() {
#ifdef HAS_PARAKEET
        liberarRecursos();
#endif
    }
};

// ── Construtor / Destrutor ────────────────────────────────────────────────────

MotorParakeet::MotorParakeet()
    : pimpl_(std::make_unique<Impl>()) {}

MotorParakeet::~MotorParakeet() = default;

// ── carregarModelo ────────────────────────────────────────────────────────────
//
// Parakeet exportado é um arquivo .onnx único (encoder/decoder fundidos no export
// TDT). Validamos a existência do arquivo antes de delegar ao ONNX Runtime.

bool MotorParakeet::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty()) return false;
    if (!QFile::exists(caminho)) {
        qWarning() << "MotorParakeet: arquivo do modelo não encontrado:" << caminho;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

#ifdef HAS_PARAKEET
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
        qDebug() << "MotorParakeet: modelo ONNX carregado:" << caminho;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "MotorParakeet: falha ao carregar modelo ONNX:" << e.what();
        pimpl_->liberarRecursos();
        pimpl_->carregado_ = false;
        return false;
    }
#else
    Q_UNUSED(caminho)
    qWarning() << "MotorParakeet: compilado sem HAS_PARAKEET — modo stub, modelo não "
                  "carregado. Habilite com -DWITH_PARAKEET=ON.";
    return false;
#endif
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorParakeet::modeloCarregado() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->carregado_;
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<IMotorTranscricao::ResultadoTranscricao>
MotorParakeet::transcrever(IAudioFrame&& frame, const QString& idioma) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

    if (!pimpl_->carregado_ || frame.pcm.empty())
        return std::nullopt;

#ifdef HAS_PARAKEET
    // ⚠️ POLÍTICA DE IDIOMA (decisão líder): sem modelo Parakeet oficial pt-BR.
    // Se chamado com "pt" registramos um aviso (o seletor de engine não deveria
    // rotear pt para cá), mas seguimos a transcrição — o filtro de política é
    // responsabilidade da camada de seleção (HotSwap ID-60/136), não do adapter.
    if (idioma.startsWith("pt", Qt::CaseInsensitive)) {
        qWarning() << "MotorParakeet: idioma 'pt' selecionado, mas não há modelo "
                      "Parakeet oficial pt-BR — qualidade reduzida. Prefira Whisper/Vosk.";
    }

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

        const char* inputNames[]  = {"audio_signal"};
        const char* outputNames[] = {"tokens"};

        auto outputTensors = pimpl_->session->Run(
            Ort::RunOptions{nullptr},
            inputNames,
            &inputTensor,
            1,
            outputNames,
            1);

        // Parakeet-TDT emite IDs de token (int64) + timestamps; a decodificação
        // dos tokens para texto (vocabulário/BPE do modelo) será adicionada junto
        // com o utilitário de detokenização. Por ora extraímos o tensor e
        // devolvemos texto vazio com confiança neutra (não-fatal) caso vazio.
        if (outputTensors.empty())
            return std::nullopt;

        // Confiança fixa (placeholder): Parakeet-TDT não expõe score de sequência
        // direto; será derivada dos logits quando a detokenização estiver wired.
        return ResultadoTranscricao{QString{}, 0.0f};
    } catch (const std::exception& e) {
        qCritical() << "MotorParakeet: erro na inferência ONNX:" << e.what();
        return std::nullopt;
    }
#else
    Q_UNUSED(idioma)
    qWarning() << "MotorParakeet: compilado sem HAS_PARAKEET — stub.";
    return std::nullopt;
#endif
}

// ── definirPromptInicial ──────────────────────────────────────────────────────
//
// Parakeet-TDT não suporta prompt inicial (decodifica via transducer próprio).
// Mantemos o setter por simetria de interface — armazena mas não influi.

void MotorParakeet::definirPromptInicial(const QString& prompt) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->prompt_ = prompt;
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorParakeet::backendAtivo() const {
#ifdef HAS_PARAKEET
    return QStringLiteral("parakeet-tdt/onnx (CPU)");
#else
    return QStringLiteral("parakeet/stub (CPU)");
#endif
}
