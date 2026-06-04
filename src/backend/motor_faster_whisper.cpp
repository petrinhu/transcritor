#include "backend/motor_faster_whisper.hpp"
#include <QString>
#include <QDebug>
#include <QDir>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <fftw3.h>

#ifdef HAS_FASTER_WHISPER
#include <ctranslate2/models/whisper.h>
#include <ctranslate2/storage_view.h>
#include <ctranslate2/types.h>
#endif

// ── Constantes do pipeline Whisper ───────────────────────────────────────────
static constexpr int    kSampleRate  = 16000;
static constexpr int    kChunkLen    = 30;                          // segundos
static constexpr int    kNSamples    = kSampleRate * kChunkLen;     // 480 000
static constexpr int    kNFft        = 400;
static constexpr int    kHopLen      = 160;
static constexpr int    kNMels       = 80;
static constexpr int    kNFreqs      = kNFft / 2 + 1;              // 201
static constexpr int    kNFrames     = 3000;
static constexpr float  kFMax        = 8000.0f;
static constexpr float  kFMin        = 0.0f;

// ── Mel filterbank ────────────────────────────────────────────────────────────
// Escala O'Shaughnessy: mel = 1127 * ln(1 + f/700)
static float hzToMel(float hz) {
    return 1127.0f * std::log(1.0f + hz / 700.0f);
}
static float melToHz(float mel) {
    return 700.0f * (std::exp(mel / 1127.0f) - 1.0f);
}

// Computa 80 × 201 filtros triangulares (norm=None, htk=False, igual ao librosa)
static std::vector<float> construirFiltrosMel() {
    std::vector<float> filters(kNMels * kNFreqs, 0.0f);

    float melMin = hzToMel(kFMin);
    float melMax = hzToMel(kFMax);

    // kNMels + 2 pontos igualmente espaçados em Mel
    std::vector<float> melPts(kNMels + 2);
    for (int i = 0; i < kNMels + 2; ++i)
        melPts[i] = melMin + static_cast<float>(i) * (melMax - melMin) / (kNMels + 1);

    // Converter para índices de bin FFT
    std::vector<int> bins(kNMels + 2);
    for (int i = 0; i < kNMels + 2; ++i)
        bins[i] = static_cast<int>(
            std::floor((kNFft + 1) * melToHz(melPts[i]) / kSampleRate));

    for (int m = 0; m < kNMels; ++m) {
        int lo  = bins[m];
        int ctr = bins[m + 1];
        int hi  = bins[m + 2];

        for (int k = lo; k < ctr && k < kNFreqs; ++k) {
            if (ctr != lo)
                filters[m * kNFreqs + k] = static_cast<float>(k - lo) / (ctr - lo);
        }
        for (int k = ctr; k < hi && k < kNFreqs; ++k) {
            if (hi != ctr)
                filters[m * kNFreqs + k] = static_cast<float>(hi - k) / (hi - ctr);
        }
    }
    return filters;
}

struct MotorFasterWhisper::Impl {
    std::string caminho_;
    QString     prompt_;
    bool        carregado_ = false;
    std::mutex  mutex_;

    // Mel filterbank pré-computado (construído uma vez no ctor)
    std::vector<float> melFilters_;   // kNMels × kNFreqs

    // FFTW3 single-precision plan (reusado a cada frame)
    // fftwf_complex = float[2], incompatível com std::vector — alocar via fftwf_malloc
    std::vector<float> fftBuf_;    // kNFft
    fftwf_complex*     fftOut_ = nullptr;  // kNFreqs, FFTW-aligned
    fftwf_plan fftPlan_ = nullptr;

    // Janela de Hann periódica (kNFft amostras)
    std::vector<float> hannWin_;

#ifdef HAS_FASTER_WHISPER
    std::unique_ptr<ctranslate2::models::Whisper> modelo_;
#endif

    // melFilters_ na init list (useInitializationList): construirFiltrosMel() é
    // função livre que só usa constantes do pipeline — não depende de outros membros.
    Impl()
        : melFilters_(construirFiltrosMel())
    {
        // Janela de Hann periódica: w[n] = 0.5*(1 - cos(2π*n/N))
        hannWin_.resize(kNFft);
        for (int n = 0; n < kNFft; ++n)
            hannWin_[n] = 0.5f * (1.0f - std::cos(2.0f * M_PI * n / kNFft));

        fftBuf_.resize(kNFft, 0.0f);
        fftOut_ = static_cast<fftwf_complex*>(
            fftwf_malloc(sizeof(fftwf_complex) * kNFreqs));

        fftPlan_ = fftwf_plan_dft_r2c_1d(kNFft,
                                          fftBuf_.data(),
                                          fftOut_,
                                          FFTW_ESTIMATE | FFTW_PRESERVE_INPUT);
    }

    ~Impl() {
        if (fftPlan_) fftwf_destroy_plan(fftPlan_);
        if (fftOut_)  fftwf_free(fftOut_);
    }

    // Converte amostras PCM float32 → log-mel spectrogram kNMels × kNFrames
    // Segue exatamente librosa.stft(center=True) + faster-whisper log_mel_spectrogram()
    std::vector<float> computarMel(const std::vector<float>& amostras) {
        // 1. Trim/pad para kNSamples
        std::vector<float> audio(kNSamples, 0.0f);
        size_t copiar = std::min(amostras.size(), static_cast<size_t>(kNSamples));
        std::copy(amostras.begin(), amostras.begin() + static_cast<ptrdiff_t>(copiar), audio.begin());

        // 2. Reflect-pad kNFft/2 = 200 amostras em cada extremo (center=True)
        const int pad = kNFft / 2;
        std::vector<float> padded(kNSamples + 2 * pad, 0.0f);
        // lado esquerdo: reflexão dos primeiros 'pad' elementos
        for (int i = 0; i < pad; ++i)
            padded[pad - 1 - i] = audio[i + 1];   // reflect: índices 1..pad
        std::copy(audio.begin(), audio.end(), padded.begin() + pad);
        // lado direito: reflexão dos últimos 'pad' elementos
        for (int i = 0; i < pad; ++i)
            padded[pad + kNSamples + i] = audio[kNSamples - 2 - i]; // reflect

        // 3. Potência espectral: kNFrames × kNFreqs
        std::vector<float> powerSpec(kNFrames * kNFreqs, 0.0f);
        for (int t = 0; t < kNFrames; ++t) {
            int offset = t * kHopLen;
            // Aplica janela de Hann e copia para buffer FFT
            for (int k = 0; k < kNFft; ++k)
                fftBuf_[k] = padded[offset + k] * hannWin_[k];

            fftwf_execute(fftPlan_);

            for (int k = 0; k < kNFreqs; ++k) {
                float re = fftOut_[k][0];  // NOLINT
                float im = fftOut_[k][1];  // NOLINT
                powerSpec[t * kNFreqs + k] = re * re + im * im;
            }
        }

        // 4. Aplicar filtros Mel (80 × 201) sobre espectro (kNFrames × 201)
        // resultado: kNMels × kNFrames (Mel-major, como CTranslate2 espera)
        std::vector<float> mel(kNMels * kNFrames, 0.0f);
        for (int m = 0; m < kNMels; ++m) {
            const float* filt = melFilters_.data() + m * kNFreqs;
            for (int t = 0; t < kNFrames; ++t) {
                float s = 0.0f;
                const float* ps = powerSpec.data() + t * kNFreqs;
                for (int k = 0; k < kNFreqs; ++k)
                    s += filt[k] * ps[k];
                mel[m * kNFrames + t] = s;
            }
        }

        // 5. log10 + normalização Whisper
        float maxVal = -1e10f;
        for (float& v : mel) {
            v = std::log10(std::max(v, 1e-10f));
            maxVal = std::max(maxVal, v);
        }
        for (float& v : mel) {
            v = std::max(v, maxVal - 8.0f);
            v = (v + 4.0f) / 4.0f;
        }

        return mel;  // shape logicamente [kNMels, kNFrames] = [80, 3000]
    }
};

MotorFasterWhisper::MotorFasterWhisper()
    : pimpl_(std::make_unique<Impl>()) {}

MotorFasterWhisper::~MotorFasterWhisper() = default;

bool MotorFasterWhisper::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty()) return false;
    if (!QDir(caminho).exists()) {
        qWarning() << "MotorFasterWhisper: diretório não encontrado:" << caminho;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

#ifdef HAS_FASTER_WHISPER
    try {
        ctranslate2::models::ModelConfig cfg;
        cfg.compute_type = ctranslate2::ComputeType::FLOAT32;

        pimpl_->modelo_ = std::make_unique<ctranslate2::models::Whisper>(
            caminho.toStdString(),
            ctranslate2::Device::CPU,
            /*device_index=*/0,
            ctranslate2::ComputeType::DEFAULT,
            /*inter_threads=*/1,
            /*intra_threads=*/0
        );
        pimpl_->caminho_ = caminho.toStdString();
        pimpl_->carregado_ = true;
        qDebug() << "MotorFasterWhisper: modelo CTranslate2 carregado:" << caminho;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "MotorFasterWhisper: erro ao carregar modelo:" << e.what();
        pimpl_->carregado_ = false;
        return false;
    }
#else
    Q_UNUSED(caminho)
    qWarning() << "MotorFasterWhisper: compilado sem HAS_FASTER_WHISPER — modelo não carregado.";
    return false;
#endif
}

bool MotorFasterWhisper::modeloCarregado() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->carregado_;
}

std::optional<IMotorTranscricao::ResultadoTranscricao>
MotorFasterWhisper::transcrever(IAudioFrame&& frame, const QString& idioma) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

    if (!pimpl_->carregado_ || frame.pcm.empty()) return std::nullopt;

    // ID-13 (ADR-0004): computarMel consome const std::vector<float>& (fora do escopo
    // do ID-13). Espelhamos o pcm num SecureVec local (ZeroingAllocator, primitiva da
    // Foundation — sem violar camadas) e passamos seu .data()/.size(); o frame original
    // é zerado por RAII ao fim. computarMel recebe um std::vector temporário derivado.
    const std::vector<float> amostras(frame.pcm.begin(), frame.pcm.end());

#ifdef HAS_FASTER_WHISPER
    try {
        // Computa log-mel spectrogram: shape [80, 3000]
        std::vector<float> mel = pimpl_->computarMel(amostras);

        // CTranslate2 espera batch dimension: shape [1, 80, 3000]
        ctranslate2::StorageView features(
            {1L, static_cast<long>(kNMels), static_cast<long>(kNFrames)},
            mel.data(),
            ctranslate2::Device::CPU
        );

        // Monta prompt de idioma para transcrição sem timestamps
        QString langTag = "<|" + idioma + "|>";
        std::vector<std::vector<std::string>> prompts = {{
            "<|startoftranscript|>",
            langTag.toStdString(),
            "<|transcribe|>",
            "<|notimestamps|>"
        }};
        if (!pimpl_->prompt_.isEmpty())
            prompts[0].push_back(pimpl_->prompt_.toStdString());

        ctranslate2::models::WhisperOptions opts;
        opts.beam_size = 1;   // greedy — latência mínima para uso médico em tempo real
        opts.max_length = 448;

        auto results = pimpl_->modelo_->generate(features, prompts, opts);

        if (results.empty() || results[0].sequences.empty()) return std::nullopt;

        // Decodifica tokens; ignora tokens especiais (<|...|>)
        QString texto;
        for (const auto& token : results[0].sequences[0]) {
            if (!token.empty() && token.front() != '<')
                texto += QString::fromStdString(token);
        }

        float confianca = 1.0f;
        if (!results[0].sequences_scores.empty() && !results[0].sequences_scores[0].empty())
            confianca = std::exp(results[0].sequences_scores[0][0]);

        return ResultadoTranscricao{texto.trimmed(), std::clamp(confianca, 0.0f, 1.0f)};
    } catch (const std::exception& e) {
        qCritical() << "MotorFasterWhisper: erro na inferência:" << e.what();
        return std::nullopt;
    }
#else
    Q_UNUSED(idioma)
    qWarning() << "MotorFasterWhisper: compilado sem HAS_FASTER_WHISPER.";
    return std::nullopt;
#endif
}

void MotorFasterWhisper::definirPromptInicial(const QString& prompt) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->prompt_ = prompt;
}

QString MotorFasterWhisper::backendAtivo() const {
    return "faster-whisper/ctranslate2";
}
