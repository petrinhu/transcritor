#include "middleware/vad_silero.hpp"

#include <QDebug>
#include <QFile>

#include <array>
#include <cmath>

// ID-141 (W6): VAD neural Silero-VAD com fallback RMS.
//
// O ONNX Runtime é dependência do projeto (PkgConfig::ONNXRUNTIME). Ainda assim,
// guardamos o include atrás de uma macro para manter VadSilero compilável e
// testável mesmo em uma toolchain sem o header (build mínimo): nesse caso a
// classe opera SOMENTE em fallback RMS — comportamento idêntico ao VAD atual.
#if __has_include(<onnxruntime/onnxruntime_cxx_api.h>)
#include <onnxruntime/onnxruntime_cxx_api.h>
#define TRANSCRITOR_TEM_ONNX 1
#else
#define TRANSCRITOR_TEM_ONNX 0
#endif

namespace {

// Constantes do contrato Silero-VAD v4.
constexpr int kSampleRate = 16000;
constexpr size_t kJanela = 512;        // 32 ms @ 16 kHz
constexpr float kThresholdProb = 0.5f; // prob > 0.5 ⇒ voz
constexpr int64_t kLstmDim = 64;       // estado h/c: [2, 1, 64]

// Threshold RMS do fallback (alinhado ao ProcessadorVAD: ruído + sensibilidade).
constexpr float kRmsThreshold = 0.05f;

/// Energia RMS do bloco. Usado tanto no fallback puro quanto como porta de saída
/// quando o modelo está ausente.
float calcularRms(const std::vector<float>& amostras) {
    if (amostras.empty())
        return 0.0f;
    double somaQuadrados = 0.0;
    for (float s : amostras)
        somaQuadrados += static_cast<double>(s) * static_cast<double>(s);
    return static_cast<float>(std::sqrt(somaQuadrados / static_cast<double>(amostras.size())));
}

} // namespace

// ── Impl (pimpl) ───────────────────────────────────────────────────────────────

struct VadSilero::Impl {
    bool inicializado = false; // true ⇒ modelo neural carregado

    // Estado da máquina de hangover (compartilhado por ambos os modos), espelha
    // a histerese do ProcessadorVAD para evitar cortes de fala intermitentes.
    bool estadoVoz = false;
    int64_t hangoverFrames = 0;
    static constexpr int64_t kMaxHangover = 15; // ~300-500 ms de tolerância

#if TRANSCRITOR_TEM_ONNX
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "SileroVAD"};
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memoryInfo = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    // Estado LSTM persistente entre chamadas: [2, 1, 64] cada.
    std::vector<float> h = std::vector<float>(2 * 1 * kLstmDim, 0.0f);
    std::vector<float> c = std::vector<float>(2 * 1 * kLstmDim, 0.0f);

    void resetarEstadoLstm() {
        std::fill(h.begin(), h.end(), 0.0f);
        std::fill(c.begin(), c.end(), 0.0f);
    }

    /// Roda uma janela de exatamente kJanela amostras pelo modelo neural.
    /// Atualiza h/c in-place. Retorna a probabilidade de voz, ou -1.0f em erro.
    float inferirJanela(const float* janela) {
        try {
            std::array<int64_t, 2> shapeInput{1, static_cast<int64_t>(kJanela)};
            std::array<int64_t, 1> shapeSr{1};
            std::array<int64_t, 3> shapeEstado{2, 1, kLstmDim};

            std::array<int64_t, 1> srData{kSampleRate};

            Ort::Value tInput =
                Ort::Value::CreateTensor<float>(memoryInfo, const_cast<float*>(janela), kJanela,
                                                shapeInput.data(), shapeInput.size());
            Ort::Value tSr = Ort::Value::CreateTensor<int64_t>(
                memoryInfo, srData.data(), srData.size(), shapeSr.data(), shapeSr.size());
            Ort::Value tH = Ort::Value::CreateTensor<float>(memoryInfo, h.data(), h.size(),
                                                            shapeEstado.data(), shapeEstado.size());
            Ort::Value tC = Ort::Value::CreateTensor<float>(memoryInfo, c.data(), c.size(),
                                                            shapeEstado.data(), shapeEstado.size());

            std::array<Ort::Value, 4> inputs{std::move(tInput), std::move(tSr), std::move(tH),
                                             std::move(tC)};

            const char* inputNames[] = {"input", "sr", "h", "c"};
            const char* outputNames[] = {"output", "hn", "cn"};

            auto outputs = session->Run(Ort::RunOptions{nullptr}, inputNames, inputs.data(),
                                        inputs.size(), outputNames, 3);

            const float prob = outputs[0].GetTensorMutableData<float>()[0];

            // Realimenta o estado LSTM para a próxima chamada.
            const float* hn = outputs[1].GetTensorMutableData<float>();
            const float* cn = outputs[2].GetTensorMutableData<float>();
            std::copy(hn, hn + h.size(), h.begin());
            std::copy(cn, cn + c.size(), c.begin());

            return prob;
        } catch (const std::exception& e) {
            qCritical() << "VadSilero: erro na inferência ONNX:" << e.what();
            return -1.0f;
        }
    }
#endif

    /// Aplica histerese de hangover sobre a decisão crua do frame.
    bool aplicarHangover(bool vozNoFrame) {
        if (vozNoFrame) {
            estadoVoz = true;
            hangoverFrames = kMaxHangover;
        } else if (hangoverFrames > 0) {
            --hangoverFrames;
        } else {
            estadoVoz = false;
        }
        return estadoVoz;
    }
};

// ── Construtor / Destrutor ───────────────────────────────────────────────────────

VadSilero::VadSilero() : pimpl_(std::make_unique<Impl>()) {}
VadSilero::~VadSilero() = default;

// ── inicializar ──────────────────────────────────────────────────────────────────

bool VadSilero::inicializar(const QString& caminhoModelo) {
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qWarning() << "VadSilero: modelo não encontrado em" << caminhoModelo
                   << "— operando em fallback RMS.";
        pimpl_->inicializado = false;
        return false;
    }

#if TRANSCRITOR_TEM_ONNX
    try {
        Ort::SessionOptions sessionOptions;
        sessionOptions.SetIntraOpNumThreads(1);
        sessionOptions.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);

        pimpl_->session = std::make_unique<Ort::Session>(
            pimpl_->env, caminhoModelo.toUtf8().constData(), sessionOptions);
        pimpl_->resetarEstadoLstm();
        pimpl_->inicializado = true;
        qDebug() << "VadSilero: Silero-VAD ONNX inicializado:" << caminhoModelo;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "VadSilero: falha ao carregar modelo ONNX:" << e.what()
                    << "— operando em fallback RMS.";
        pimpl_->session.reset();
        pimpl_->inicializado = false;
        return false;
    }
#else
    qWarning() << "VadSilero: build sem ONNX Runtime — operando em fallback RMS.";
    pimpl_->inicializado = false;
    return false;
#endif
}

// ── detectarVoz ────────────────────────────────────────────────────────────────────

bool VadSilero::detectarVoz(const std::vector<float>& amostras) {
    if (amostras.empty())
        return false;

#if TRANSCRITOR_TEM_ONNX
    // Modo neural: requer modelo carregado E pelo menos uma janela completa.
    // Janelas menores que kJanela não têm contexto suficiente para o LSTM →
    // recaem no fallback RMS para não introduzir um buraco de detecção.
    if (pimpl_->inicializado && pimpl_->session && amostras.size() >= kJanela) {
        bool vozNoFrame = false;
        // Processa em sub-blocos de kJanela; sobra (< kJanela) é descartada — o
        // estado LSTM já carrega o contexto temporal das janelas anteriores.
        for (size_t off = 0; off + kJanela <= amostras.size(); off += kJanela) {
            const float prob = pimpl_->inferirJanela(amostras.data() + off);
            if (prob < 0.0f) {
                // Erro de inferência: degrada para RMS neste bloco.
                return pimpl_->aplicarHangover(calcularRms(amostras) > kRmsThreshold);
            }
            if (prob > kThresholdProb) {
                vozNoFrame = true;
                break; // basta uma sub-janela com voz
            }
        }
        return pimpl_->aplicarHangover(vozNoFrame);
    }
#endif

    // Fallback RMS (sem modelo, build sem ONNX, ou janela curta).
    return pimpl_->aplicarHangover(calcularRms(amostras) > kRmsThreshold);
}

// ── estaInicializado ──────────────────────────────────────────────────────────────

bool VadSilero::estaInicializado() const {
    return pimpl_->inicializado;
}
