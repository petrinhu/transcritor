#include "backend/segmentador_pyannote.hpp"

#include <QDebug>
#include <QFile>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <mutex>
#include <vector>

#include <openssl/crypto.h>  // ID-138: OPENSSL_cleanse do PCM biométrico (LGPD art. 11)
#include <onnxruntime/onnxruntime_cxx_api.h>

// FFTW3 single-precision. Em ambiente normal sempre presente (PkgConfig::FFTW3F).
// Fallback DFT ingênuo (O(n²)) só p/ casos sem FFTW3 (compilação mínima de testes).
#if __has_include(<fftw3.h>)
#  include <fftw3.h>
#  define TEM_FFTW3 1
#else
#  define TEM_FFTW3 0
#endif

#ifndef M_PI
#  define M_PI 3.14159265358979323846
#endif

/**
 * @file segmentador_pyannote.cpp
 * @brief Implementação C++ pura (zero Python) de pyannote/segmentation-3.0 em ONNX.
 *
 * Pipeline (4 partes):
 *   1. Log-mel spectrogram (FFTW3 r2c) — janela de 5s, 80 mel bins, hop 10ms.
 *   2. Inferência ONNX Runtime — logits Powerset [1, 7, T].
 *   3. Powerset decoder — argmax por frame → (speaker_mask, overlap) + median filter.
 *   4. Sliding window — desliza janela de 5s, faz merge entre janelas, frames → ms.
 */

namespace {

// ── Parâmetros do front-end acústico (pyannote/segmentation-3.0) ───────────────
constexpr int   kSampleRate   = 16000;
constexpr int   kJanelaSeg    = 5;                          // segundos por janela
constexpr int   kJanelaSamp   = kSampleRate * kJanelaSeg;   // 80 000 samples
constexpr int   kHopLen       = 160;                        // 10 ms @ 16 kHz
constexpr int   kFrameLen     = 400;                        // 25 ms @ 16 kHz
constexpr int   kNFft         = 512;                        // power-of-2 acima de 400
constexpr int   kNFreqs       = kNFft / 2 + 1;              // 257
constexpr int   kNMels        = 80;
constexpr float kFMin         = 0.0f;
constexpr float kFMax         = static_cast<float>(kSampleRate) / 2.0f;  // Nyquist 8000

// Número de frames numa janela de 5s com hop 10ms. T = floor((N - frame)/hop) + 1.
// (80000 - 400)/160 + 1 = 498 + 1 = 498. pyannote produz ~T frames; usamos o valor
// derivado da geometria do STFT e deixamos o ONNX validar a dimensão temporal.
constexpr int   kNFramesJanela = (kJanelaSamp - kFrameLen) / kHopLen + 1;  // 498

constexpr int   kMedianWin     = 5;   // suavização anti-flicker (frames, ímpar)

// ── Classes Powerset (pyannote/segmentation-3.0, powerset de 2 falantes) ───────
// Mapeamento classe → (speaker_mask 2 bits, overlap). A versão 3.0 expõe 7 classes:
//   0: silêncio            mask 0b00, overlap false
//   1: speaker A           mask 0b01, overlap false
//   2: speaker B           mask 0b10, overlap false
//   3: A + B (overlap)     mask 0b11, overlap true
//   4..6: variantes/padding → tratadas como silêncio (sem efeito no turno)
struct ClassePowerset {
    uint8_t mask;
    bool    overlap;
};
constexpr std::array<ClassePowerset, 7> kPowerset = {{
    {0b00, false},  // 0 silence
    {0b01, false},  // 1 A
    {0b10, false},  // 2 B
    {0b11, true},   // 3 A+B
    {0b00, false},  // 4 (silence fallback)
    {0b00, false},  // 5 (silence fallback)
    {0b00, false},  // 6 (silence fallback)
}};
constexpr int kNClasses = static_cast<int>(kPowerset.size());

// ── Escala Mel (O'Shaughnessy, htk=False, igual ao motor_faster_whisper) ───────
float hzToMel(float hz)  { return 1127.0f * std::log(1.0f + hz / 700.0f); }
float melToHz(float mel) { return 700.0f * (std::exp(mel / 1127.0f) - 1.0f); }

std::vector<float> construirFiltrosMel() {
    std::vector<float> filters(static_cast<size_t>(kNMels) * kNFreqs, 0.0f);
    const float melMin = hzToMel(kFMin);
    const float melMax = hzToMel(kFMax);

    std::vector<float> melPts(kNMels + 2);
    for (int i = 0; i < kNMels + 2; ++i)
        melPts[i] = melMin + static_cast<float>(i) * (melMax - melMin) / (kNMels + 1);

    std::vector<int> bins(kNMels + 2);
    for (int i = 0; i < kNMels + 2; ++i)
        bins[i] = static_cast<int>(
            std::floor((kNFft + 1) * melToHz(melPts[i]) / kSampleRate));

    for (int m = 0; m < kNMels; ++m) {
        const int lo = bins[m], ctr = bins[m + 1], hi = bins[m + 2];
        for (int k = lo; k < ctr && k < kNFreqs; ++k)
            if (ctr != lo && k >= 0)
                filters[static_cast<size_t>(m) * kNFreqs + k] =
                    static_cast<float>(k - lo) / (ctr - lo);
        for (int k = ctr; k < hi && k < kNFreqs; ++k)
            if (hi != ctr && k >= 0)
                filters[static_cast<size_t>(m) * kNFreqs + k] =
                    static_cast<float>(hi - k) / (hi - ctr);
    }
    return filters;
}

// Janela de Hamming periódica: w[n] = 0.54 - 0.46*cos(2π n / N).
std::vector<float> construirHamming(int n) {
    std::vector<float> w(n);
    for (int i = 0; i < n; ++i)
        w[i] = 0.54f - 0.46f * std::cos(2.0f * static_cast<float>(M_PI) * i / n);
    return w;
}

}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
struct SegmentadorPyannote::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "Pyannote"};
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memoryInfo =
        Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    bool inicializado = false;

    std::vector<float> melFilters_;  // kNMels × kNFreqs
    std::vector<float> hamming_;     // kFrameLen

    // FFTW3 single-precision: plano r2c reusado por frame. fftwf_complex = float[2].
    std::vector<float> fftBuf_;            // kNFft (frame com zero-pad até nFft)
#if TEM_FFTW3
    fftwf_complex* fftOut_ = nullptr;      // kNFreqs, FFTW-aligned
    fftwf_plan     fftPlan_ = nullptr;
#endif

    // melFilters_/hamming_ na init list (useInitializationList): construirFiltrosMel()
    // e construirHamming() são funções livres que só usam constantes — não dependem de
    // outros membros. Ordem da lista segue a ordem de declaração (melFilters_, hamming_).
    Impl()
        : melFilters_(construirFiltrosMel())
        , hamming_(construirHamming(kFrameLen))
    {
        fftBuf_.assign(kNFft, 0.0f);
#if TEM_FFTW3
        fftOut_ = static_cast<fftwf_complex*>(fftwf_malloc(sizeof(fftwf_complex) * kNFreqs));
        fftPlan_ = fftwf_plan_dft_r2c_1d(
            kNFft, fftBuf_.data(), fftOut_, FFTW_ESTIMATE | FFTW_PRESERVE_INPUT);
#endif
    }

    ~Impl() {
#if TEM_FFTW3
        if (fftPlan_) fftwf_destroy_plan(fftPlan_);
        if (fftOut_)  fftwf_free(fftOut_);
#endif
    }

    // ── PARTE 1: log-mel spectrogram de UMA janela de 5s ──────────────────────
    // janela: ponteiro p/ kJanelaSamp amostras (já recortadas/zeropadded).
    // Retorna tensor [kNMels, T] (mel-major) em layout linear; T = nFrames.
    std::vector<float> computarMel(const float* janela, int nSamples, int& nFramesOut) {
        const int nFrames = (nSamples - kFrameLen) / kHopLen + 1;
        nFramesOut = nFrames > 0 ? nFrames : 0;
        if (nFrames <= 0) return {};

        std::vector<float> powerSpec(static_cast<size_t>(nFrames) * kNFreqs, 0.0f);

        for (int t = 0; t < nFrames; ++t) {
            const int offset = t * kHopLen;
            // janela Hamming sobre kFrameLen amostras; resto do fftBuf_ fica zero-pad.
            for (int k = 0; k < kFrameLen; ++k)
                fftBuf_[k] = janela[offset + k] * hamming_[k];
            for (int k = kFrameLen; k < kNFft; ++k)
                fftBuf_[k] = 0.0f;

#if TEM_FFTW3
            fftwf_execute(fftPlan_);
            for (int k = 0; k < kNFreqs; ++k) {
                const float re = fftOut_[k][0];  // NOLINT
                const float im = fftOut_[k][1];  // NOLINT
                powerSpec[static_cast<size_t>(t) * kNFreqs + k] = re * re + im * im;
            }
#else
            // Fallback DFT ingênuo O(n²) — só compilação sem FFTW3.
            for (int k = 0; k < kNFreqs; ++k) {
                float re = 0.0f, im = 0.0f;
                for (int n = 0; n < kNFft; ++n) {
                    const float ang = -2.0f * static_cast<float>(M_PI) * k * n / kNFft;
                    re += fftBuf_[n] * std::cos(ang);
                    im += fftBuf_[n] * std::sin(ang);
                }
                powerSpec[static_cast<size_t>(t) * kNFreqs + k] = re * re + im * im;
            }
#endif
        }

        // Filtros Mel → [kNMels, nFrames], depois log.
        std::vector<float> mel(static_cast<size_t>(kNMels) * nFrames, 0.0f);
        for (int m = 0; m < kNMels; ++m) {
            const float* filt = melFilters_.data() + static_cast<size_t>(m) * kNFreqs;
            for (int t = 0; t < nFrames; ++t) {
                float s = 0.0f;
                const float* ps = powerSpec.data() + static_cast<size_t>(t) * kNFreqs;
                for (int k = 0; k < kNFreqs; ++k) s += filt[k] * ps[k];
                mel[static_cast<size_t>(m) * nFrames + t] = std::log(std::max(s, 1e-10f));
            }
        }
        return mel;
    }

    // ── PARTE 2: inferência ONNX de UMA janela → logits [kNClasses, T] ────────
    // mel: [kNMels, nFrames]. Retorna logits linearizados [nClassesOut, nFramesOut].
    std::vector<float> inferir(const std::vector<float>& mel, int nFrames,
                               int& nClassesOut, int& nFramesOut) {
        nClassesOut = 0;
        nFramesOut  = 0;
        if (!session || mel.empty()) return {};
        try {
            const std::array<int64_t, 3> inputShape = {1, kNMels, nFrames};
            Ort::Value inputTensor = Ort::Value::CreateTensor<float>(
                memoryInfo, const_cast<float*>(mel.data()), mel.size(),
                inputShape.data(), inputShape.size());

            const char* inputNames[]  = {"mel_spectrogram"};
            const char* outputNames[] = {"logits"};

            auto outputs = session->Run(Ort::RunOptions{nullptr}, inputNames,
                                        &inputTensor, 1, outputNames, 1);
            if (outputs.empty()) return {};

            auto info = outputs.front().GetTensorTypeAndShapeInfo();
            const auto shape = info.GetShape();  // esperado [1, C, T] ou [1, T, C]
            const float* data = outputs.front().GetTensorMutableData<float>();
            const size_t count = info.GetElementCount();

            // Normaliza p/ layout [C, T] independente de o modelo ser [1,C,T] ou [1,T,C].
            int dim1 = shape.size() >= 2 ? static_cast<int>(shape[shape.size() - 2]) : 0;
            int dim2 = shape.size() >= 1 ? static_cast<int>(shape[shape.size() - 1]) : 0;
            if (dim1 <= 0 || dim2 <= 0) return {};

            std::vector<float> logits(count);
            if (dim2 == kNClasses || (dim1 != kNClasses && dim2 <= kNClasses)) {
                // layout [T, C] → transpor p/ [C, T]
                const int T = dim1, C = dim2;
                logits.resize(static_cast<size_t>(C) * T);
                for (int t = 0; t < T; ++t)
                    for (int c = 0; c < C; ++c)
                        logits[static_cast<size_t>(c) * T + t] =
                            data[static_cast<size_t>(t) * C + c];
                nClassesOut = C;
                nFramesOut  = T;
            } else {
                // layout [C, T] já no formato desejado
                const int C = dim1, T = dim2;
                std::memcpy(logits.data(), data, count * sizeof(float));
                nClassesOut = C;
                nFramesOut  = T;
            }
            return logits;
        } catch (const std::exception& e) {
            qCritical() << "SegmentadorPyannote: erro na inferência ONNX:" << e.what();
            return {};
        }
    }
};

// ─────────────────────────────────────────────────────────────────────────────
SegmentadorPyannote::SegmentadorPyannote() : pimpl_(std::make_unique<Impl>()) {}
SegmentadorPyannote::~SegmentadorPyannote() = default;

bool SegmentadorPyannote::inicializar(const QString& caminhoModelo) {
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qWarning() << "SegmentadorPyannote: modelo não encontrado em" << caminhoModelo
                   << "— usando fallback trivial (1 segmento).";
        return false;
    }
    try {
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(1);
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        pimpl_->session = std::make_unique<Ort::Session>(
            pimpl_->env, caminhoModelo.toUtf8().constData(), opts);
        pimpl_->inicializado = true;
        qDebug() << "SegmentadorPyannote: ONNX pyannote/segmentation-3.0 carregado.";
        return true;
    } catch (const std::exception& e) {
        qCritical() << "SegmentadorPyannote: erro ao carregar ONNX:" << e.what();
        pimpl_->session.reset();
        pimpl_->inicializado = false;
        return false;
    }
}

bool SegmentadorPyannote::estaInicializado() const {
    return pimpl_ && pimpl_->inicializado && pimpl_->session != nullptr;
}

namespace {

// ── PARTE 3 (helper): argmax por frame + median filter de classe ──────────────
// logits: [nClasses, nFrames]. Retorna classe vencedora por frame (suavizada).
std::vector<int> decodeClasses(const std::vector<float>& logits,
                               int nClasses, int nFrames) {
    std::vector<int> cls(nFrames, 0);
    for (int t = 0; t < nFrames; ++t) {
        int best = 0;
        float bestVal = logits[static_cast<size_t>(0) * nFrames + t];
        for (int c = 1; c < nClasses; ++c) {
            const float v = logits[static_cast<size_t>(c) * nFrames + t];
            if (v > bestVal) { bestVal = v; best = c; }
        }
        cls[t] = best;
    }

    // Median filter de janela kMedianWin (moda numa janela pequena de classes discretas).
    if (nFrames >= kMedianWin) {
        std::vector<int> suav(cls);
        const int half = kMedianWin / 2;
        for (int t = half; t < nFrames - half; ++t) {
            std::array<int, kNClasses> hist{};
            for (int j = -half; j <= half; ++j) hist[cls[t + j]]++;
            int moda = cls[t], mx = -1;
            for (int c = 0; c < kNClasses; ++c)
                if (hist[c] > mx) { mx = hist[c]; moda = c; }
            suav[t] = moda;
        }
        cls.swap(suav);
    }
    return cls;
}

// Converte índice de frame (dentro da janela) → offset absoluto em ms.
int64_t frameParaMs(int frame, int64_t janelaInicioMs) {
    // centro do frame: offset_samples = frame*hop + frame_len/2
    const double samples = static_cast<double>(frame) * kHopLen + kFrameLen / 2.0;
    return janelaInicioMs + static_cast<int64_t>(samples * 1000.0 / kSampleRate);
}

// Agrupa frames de mesma máscara de falante em SegmentoFalante (uma janela).
// Para overlap (mask 0b11) emite o falante dominante marcado overlap=true.
void agruparSegmentos(const std::vector<int>& cls, int64_t janelaInicioMs,
                      std::vector<SegmentoFalante>& out) {
    auto maskDe = [](int c) -> ClassePowerset {
        return (c >= 0 && c < kNClasses) ? kPowerset[c] : ClassePowerset{0, false};
    };
    int t = 0;
    const int n = static_cast<int>(cls.size());
    while (t < n) {
        const ClassePowerset cur = maskDe(cls[t]);
        int t2 = t;
        while (t2 + 1 < n && cls[t2 + 1] == cls[t]) ++t2;

        if (cur.mask != 0) {  // ignora silêncio
            // falante representante: bit mais baixo setado (A preferido em overlap)
            const int falante = (cur.mask & 0b01) ? 0 : 1;
            SegmentoFalante seg;
            seg.inicioMs = frameParaMs(t, janelaInicioMs);
            seg.fimMs    = frameParaMs(t2 + 1, janelaInicioMs);
            seg.falante  = falante;
            seg.overlap  = cur.overlap;
            out.push_back(seg);
        }
        t = t2 + 1;
    }
}

// ── PARTE 4 (helper): merge de segmentos sobrepostos entre janelas ────────────
// Estratégia: ordena por início; funde adjacentes do mesmo falante que se tocam/
// sobrepõem (gap ≤ 1 frame). Em conflito temporal entre falantes distintos, mantém
// ambos (o overlap real é sinalizado por seg.overlap, não por colisão de janela).
std::vector<SegmentoFalante> mergeSegmentos(std::vector<SegmentoFalante> segs) {
    if (segs.empty()) return segs;
    std::sort(segs.begin(), segs.end(),
              [](const SegmentoFalante& a, const SegmentoFalante& b) {
                  if (a.inicioMs != b.inicioMs) return a.inicioMs < b.inicioMs;
                  return a.falante < b.falante;
              });
    const int64_t kGapMs = (kHopLen * 1000) / kSampleRate;  // tolerância 1 hop (10ms)
    std::vector<SegmentoFalante> out;
    out.push_back(segs.front());
    for (size_t i = 1; i < segs.size(); ++i) {
        SegmentoFalante& last = out.back();
        const SegmentoFalante& cur = segs[i];
        if (cur.falante == last.falante && cur.inicioMs <= last.fimMs + kGapMs) {
            last.fimMs   = std::max(last.fimMs, cur.fimMs);
            last.overlap = last.overlap || cur.overlap;
        } else {
            out.push_back(cur);
        }
    }
    return out;
}

}  // namespace

std::vector<SegmentoFalante> SegmentadorPyannote::segmentar(
    const std::vector<float>& pcm, int sampleRate, int janelaStrideMs) {

    if (pcm.empty()) return {};

    const int64_t duracaoMs =
        static_cast<int64_t>(pcm.size()) * 1000 / std::max(sampleRate, 1);

    // Fallback trivial: sem modelo → 1 segmento cobrindo tudo (falante 0 = médico).
    if (!estaInicializado()) {
        return {SegmentoFalante{0, duracaoMs, 0, false}};
    }

    // Cópia de trabalho para zerar com OPENSSL_cleanse ao final (PCM = biométrico).
    // Reamostragem real (sampleRate != 16k) é responsabilidade do normalizador a
    // montante; aqui assumimos 16 kHz e operamos sobre a cópia diretamente.
    std::vector<float> trabalho = pcm;
    auto cleanseTrabalho = [&trabalho]() {
        if (!trabalho.empty())
            OPENSSL_cleanse(trabalho.data(), trabalho.size() * sizeof(float));
    };

    const int strideSamp =
        std::max(1, (std::max(janelaStrideMs, 1) * kSampleRate) / 1000);
    const int64_t total = static_cast<int64_t>(trabalho.size());

    std::vector<SegmentoFalante> bruto;

    for (int64_t inicio = 0; inicio < total; inicio += strideSamp) {
        // Recorta/zeropad uma janela de 5s.
        std::vector<float> janela(kJanelaSamp, 0.0f);
        const int64_t disp = std::min<int64_t>(kJanelaSamp, total - inicio);
        if (disp <= 0) break;
        std::copy(trabalho.begin() + inicio,
                  trabalho.begin() + inicio + disp, janela.begin());

        int nFramesMel = 0;
        std::vector<float> mel = pimpl_->computarMel(janela.data(), kJanelaSamp, nFramesMel);
        // zera a janela local (também é PCM biométrico)
        OPENSSL_cleanse(janela.data(), janela.size() * sizeof(float));
        if (mel.empty()) continue;

        int nClasses = 0, nFramesOut = 0;
        std::vector<float> logits = pimpl_->inferir(mel, nFramesMel, nClasses, nFramesOut);
        if (logits.empty() || nClasses <= 0 || nFramesOut <= 0) continue;

        std::vector<int> cls = decodeClasses(logits, nClasses, nFramesOut);
        const int64_t janelaInicioMs =
            inicio * 1000 / kSampleRate;
        agruparSegmentos(cls, janelaInicioMs, bruto);

        // Última janela já alcançou o fim do áudio → encerra.
        if (inicio + kJanelaSamp >= total) break;
    }

    cleanseTrabalho();

    std::vector<SegmentoFalante> resultado = mergeSegmentos(std::move(bruto));

    // Clamp ao fim real do áudio (frames podem extrapolar pelo centro do último frame).
    for (auto& s : resultado) {
        if (s.fimMs > duracaoMs) s.fimMs = duracaoMs;
        if (s.inicioMs < 0)      s.inicioMs = 0;
    }

    // Se a inferência não produziu nada útil, degrada para 1 segmento (médico).
    if (resultado.empty())
        resultado.push_back(SegmentoFalante{0, duracaoMs, 0, false});

    return resultado;
}
