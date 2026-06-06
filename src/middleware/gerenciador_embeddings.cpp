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
#include <onnxruntime/onnxruntime_cxx_api.h>  // ID-139: extração real ECAPA-TDNN
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>

// ID-139: FFTW3 single-precision para o front-end log-mel (mesma pipeline do
// SegmentadorPyannote). Fallback DFT O(n²) só para compilação sem FFTW3.
#if __has_include(<fftw3.h>)
#  include <fftw3.h>
#  define TEM_FFTW3 1
#else
#  define TEM_FFTW3 0
#endif

#ifndef M_PI
#  define M_PI 3.14159265358979323846
#endif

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

// ── F3/ID-288: front-end acústico fbank ESTILO KALDI (kaldi-native-fbank) ────────
//
// ATENÇÃO: este featurizer NÃO compartilha mais a pipeline log-mel do
// SegmentadorPyannote (src/backend/segmentador_pyannote.cpp). A divergência é
// INTENCIONAL: o segmentador alimenta pyannote/segmentation-3.0 (outra spec de mel),
// enquanto este alimenta modelos de SPEAKER EMBEDDING (CAM++/WeSpeaker/pyannote-onnx)
// que exigem fbank Kaldi 80-dim TIME-MAJOR + CMN global. Misturar as duas pipelines
// degradaria o embedding silenciosamente (risco clínico). Paridade numérica do front-end
// é travada por tests/test_embeddings_fbank.cpp contra gabarito kaldi-native-fbank.
//
// Spec TRAVADA (fbank Kaldi 80-dim):
//   16 kHz mono, frame 25 ms (400), shift 10 ms (160), n_fft 512 (round_to_power_of_two).
//   dither 0, snip_edges false, use_energy false, remove_dc_offset true, preemphasis 0.97.
//   janela POVEY, escala mel HTK/Kaldi, use_power true, log fbank true.
//   high_freq = -400 (=> Nyquist-400 = 7600 Hz), low_freq = 20 (default Kaldi).
//   CMN GLOBAL mean-only aplicado sobre [T,80] ao final.
constexpr int   kSampleRate = 16000;
constexpr int   kHopLen     = 160;                 // frame_shift 10 ms @ 16 kHz
constexpr int   kFrameLen   = 400;                 // frame_length 25 ms @ 16 kHz
constexpr int   kNFft       = 512;                 // round_to_power_of_two(400)
constexpr int   kNFreqs     = kNFft / 2 + 1;       // 257
constexpr int   kNMels      = 80;
constexpr float kPreemph    = 0.97f;               // preemph_coeff
constexpr float kLowFreq    = 20.0f;               // low_freq default Kaldi
constexpr float kHighFreq   = static_cast<float>(kSampleRate) / 2.0f - 400.0f;  // high_freq=-400 → 7600 Hz

// ── Escala Mel HTK/Kaldi (mel = 1127 ln(1 + f/700)); NÃO slaney ─────────────────
// Os mel banks do Kaldi mapeiam Hz→mel (hzToMel) para cada bin de FFT; a inversa
// (melToHz) é mantida por simetria/documentação da escala, não usada na construção.
float hzToMel(float hz)  { return 1127.0f * std::log(1.0f + hz / 700.0f); }
[[maybe_unused]] float melToHz(float mel) { return 700.0f * (std::exp(mel / 1127.0f) - 1.0f); }

/**
 * @brief Mel filterbanks no estilo Kaldi (MelBanks), triangular no DOMÍNIO MEL.
 *
 * Diferença chave vs. a versão antiga (que casava bins no eixo de Hz): o Kaldi
 * constrói os triângulos LINEARES no eixo MEL e mapeia cada bin de FFT pela sua
 * frequência central (fft_bin_width = sample_rate / n_fft). Bins fora de [low,high]
 * recebem peso 0. Esta geometria é a que kaldi-native-fbank usa — exigida p/ paridade.
 */
std::vector<float> construirFiltrosMel() {
    std::vector<float> filters(static_cast<size_t>(kNMels) * kNFreqs, 0.0f);

    const float melLow  = hzToMel(kLowFreq);
    const float melHigh = hzToMel(kHighFreq);
    const float melStep = (melHigh - melLow) / static_cast<float>(kNMels + 1);
    const float fftBinWidth = static_cast<float>(kSampleRate) / static_cast<float>(kNFft);

    for (int m = 0; m < kNMels; ++m) {
        const float leftMel   = melLow + static_cast<float>(m) * melStep;
        const float centerMel = melLow + static_cast<float>(m + 1) * melStep;
        const float rightMel  = melLow + static_cast<float>(m + 2) * melStep;
        for (int k = 0; k < kNFreqs; ++k) {
            const float hz  = fftBinWidth * static_cast<float>(k);
            const float mel = hzToMel(hz);
            float w = 0.0f;
            if (mel > leftMel && mel < rightMel) {
                if (mel <= centerMel)
                    w = (mel - leftMel) / (centerMel - leftMel);
                else
                    w = (rightMel - mel) / (rightMel - centerMel);
            }
            filters[static_cast<size_t>(m) * kNFreqs + k] = w;
        }
    }
    return filters;
}

/**
 * @brief Janela POVEY do Kaldi: w[i] = (0.5 - 0.5 cos(2π i/(N-1)))^0.85.
 *
 * Substitui a Hamming periódica antiga. É a janela default do kaldi-native-fbank
 * (window_type="povey") — necessária para a paridade do featurizer de speaker.
 */
std::vector<float> construirJanelaPovey(int n) {
    std::vector<float> w(n);
    const float twoPi = 2.0f * static_cast<float>(M_PI);
    for (int i = 0; i < n; ++i) {
        const float base = 0.5f - 0.5f * std::cos(twoPi * static_cast<float>(i)
                                                   / static_cast<float>(n - 1));
        w[i] = std::pow(base, 0.85f);
    }
    return w;
}

/**
 * @brief ID-271: grava o blob biométrico (já em float) cifrado no path indicado.
 *
 * Núcleo de I/O compartilhado pelos dois overloads de salvarEmbeddingMedico — a
 * lógica de cifra + permissões 0600 + carimbo de data de criação vive aqui uma só
 * vez (DRY). Mantém o contrato fail-secure de ID-146 (sem cripto => não grava) e o
 * zeroing de ID-175 (todo plaintext biométrico em RAM é zerado em todos os caminhos).
 *
 * @return Ok(void) em sucesso (inclui embedding vazio: nada a gravar, não é erro);
 *         unexpected(motivo) se a cifra ou a abertura/escrita do arquivo falhou.
 */
std::expected<void, QString> gravarEmbeddingCifrado(const std::vector<float>& embedding,
                                                    const QString& caminho,
                                                    ICriptografia* cripto) {
    // ID-146: dado biométrico (voice fingerprint) — cifra obrigatória.
    if (!cripto) {
        qCritical() << "GerenciadorEmbeddings: gravarEmbeddingCifrado sem cripto — abortando (fail-secure)";
        return std::unexpected(QStringLiteral("cripto ausente (fail-secure)"));
    }
    if (embedding.empty()) {
        return {};  // nada a persistir — não é erro.
    }

    QByteArray rawBytes(reinterpret_cast<const char*>(embedding.data()),
                        static_cast<int>(embedding.size() * sizeof(float)));
    // ID-175: rawBytes/base64 são cópias em claro do voice fingerprint (PII/biométrico).
    // Zeramos ambos com OPENSSL_cleanse em todos os caminhos de saída — o blob cifrado
    // (*enc) pode persistir, mas o plaintext nunca sobrevive em RAM.
    QByteArray base64 = rawBytes.toBase64();
    auto enc = cripto->criptografarTexto(QString::fromLatin1(base64));
    cleanseByteArray(base64);
    if (!enc) {
        qCritical() << "GerenciadorEmbeddings: criptografia falhou";
        cleanseByteArray(rawBytes);
        return std::unexpected(QStringLiteral("criptografia do template biométrico falhou"));
    }

    QFile arquivo(caminho);
    if (!arquivo.open(QIODevice::WriteOnly)) {
        qWarning() << "GerenciadorEmbeddings: falha ao salvar embedding médico";
        cleanseByteArray(rawBytes);
        return std::unexpected(QStringLiteral("falha de I/O ao gravar template biométrico"));
    }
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

    cleanseByteArray(rawBytes);
    return {};
}
}  // namespace

// ─────────────────────────────────────────────────────────────────────────────
// ID-139: estado ONNX + front-end log-mel encapsulado (PIMPL).
struct GerenciadorEmbeddings::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_WARNING, "Embeddings"};
    std::unique_ptr<Ort::Session> session;
    Ort::MemoryInfo memoryInfo =
        Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);

    // Nomes reais dos tensores do grafo (descobertos em inicializarONNX) — o export
    // ECAPA do speechbrain costuma usar "feats"/"embedding", mas variantes diferem.
    std::string inputName;
    std::string outputName;

    // true se o input do modelo é fbank [1, T, 80] (F3/ID-288, time-major); false se é
    // waveform crua [1, T]. Auto-detectado pela rank/dim do input tensor em inicializarONNX.
    bool inputEhMel = true;
    int  embeddingDim = 512;  // detectado da shape do output (192 ECAPA / 512 variantes)

    std::vector<float> melFilters_;  // kNMels × kNFreqs
    std::vector<float> janela_;      // kFrameLen (Povey)
    std::vector<float> fftBuf_;      // kNFft (frame + zero-pad)
#if TEM_FFTW3
    fftwf_complex* fftOut_  = nullptr;
    fftwf_plan     fftPlan_ = nullptr;
#endif

    // melFilters_/janela_ na init list (useInitializationList): construirFiltrosMel()
    // e construirJanelaPovey() são funções livres que só usam constantes — não dependem
    // de outros membros. Ordem da lista segue a ordem de declaração (melFilters_, janela_).
    Impl()
        : melFilters_(construirFiltrosMel())
        , janela_(construirJanelaPovey(kFrameLen))
    {
        fftBuf_.assign(kNFft, 0.0f);
#if TEM_FFTW3
        fftOut_  = static_cast<fftwf_complex*>(
            fftwf_malloc(sizeof(fftwf_complex) * kNFreqs));
        fftPlan_ = fftwf_plan_dft_r2c_1d(
            kNFft, fftBuf_.data(), fftOut_, FFTW_ESTIMATE | FFTW_PRESERVE_INPUT);
#endif
    }

    ~Impl() {
#if TEM_FFTW3
        if (fftPlan_) fftwf_destroy_plan(fftPlan_);
        if (fftOut_)  fftwf_free(fftOut_);
#endif
        // ID-139/LGPD: zera buffers de trabalho que tocaram PCM/mel biométrico.
        if (!fftBuf_.empty())
            OPENSSL_cleanse(fftBuf_.data(), fftBuf_.size() * sizeof(float));
    }

    // ── Geometria de frame do Kaldi com snip_edges=false ────────────────────────
    // num_frames = (num_samples + shift/2) / shift  (inteiro). O frame f começa no
    // sample  f*shift + shift/2 - window/2  (pode ser < 0). Amostras fora de [0,N)
    // são obtidas por REFLEXÃO nas bordas (mesmo padding do Kaldi feature-window).
    static int numFramesSnipEdgesFalse(int nSamples) {
        if (nSamples <= 0) return 0;
        return (nSamples + kHopLen / 2) / kHopLen;
    }

    // Índice de amostra refletido nas bordas (Kaldi): idx<0 → -idx-1 ; idx>=N → 2N-idx-1.
    // Aplicado repetidamente cobre janelas mais largas que o sinal (defensivo).
    static float amostraRefletida(const float* sinal, int nSamples, int idx) {
        while (idx < 0 || idx >= nSamples) {
            if (idx < 0)        idx = -idx - 1;
            if (idx >= nSamples) idx = 2 * nSamples - idx - 1;
        }
        return sinal[idx];
    }

    /**
     * @brief Fbank Kaldi 80-dim do áudio completo, layout TIME-MAJOR [T, 80] (+ CMN global).
     *
     * Por frame (ordem do Kaldi): extrai janela com reflexão → remove_dc_offset (subtrai
     * média da janela) → preemphasis 0.97 → janela POVEY → FFT power spectrum → mel banks
     * (use_power) → log. Ao final aplica CMN GLOBAL mean-only sobre [T,80].
     * Retorna vetor TIME-MAJOR (frame externo, mel bin interno) — casa o feeding ONNX
     * [1, T, 80] e o gabarito kaldi-native-fbank.
     */
    std::vector<float> computarFbank(const float* sinal, int nSamples, int& nFramesOut) {
        const int nFrames = numFramesSnipEdgesFalse(nSamples);
        nFramesOut = nFrames > 0 ? nFrames : 0;
        if (nFrames <= 0) return {};

        // feats TIME-MAJOR: linha t (frame), coluna d (mel bin).
        std::vector<float> feats(static_cast<size_t>(nFrames) * kNMels, 0.0f);
        std::vector<float> frame(kFrameLen, 0.0f);  // janela de trabalho (PCM de voz)

        for (int t = 0; t < nFrames; ++t) {
            // Início do frame (snip_edges=false): pode ser negativo → reflexão.
            const int start = t * kHopLen + kHopLen / 2 - kFrameLen / 2;
            for (int k = 0; k < kFrameLen; ++k)
                frame[k] = amostraRefletida(sinal, nSamples, start + k);

            // remove_dc_offset: subtrai a média da janela (Kaldi faz ANTES da preemphasis).
            float media = 0.0f;
            for (int k = 0; k < kFrameLen; ++k) media += frame[k];
            media /= static_cast<float>(kFrameLen);
            for (int k = 0; k < kFrameLen; ++k) frame[k] -= media;

            // preemphasis (Kaldi, in-place, de trás p/ frente; índice 0 usa o próprio x[0]):
            //   x[i] -= coeff * x[i-1]  (i = N-1..1) ; x[0] -= coeff * x[0].
            for (int k = kFrameLen - 1; k > 0; --k)
                frame[k] -= kPreemph * frame[k - 1];
            frame[0] -= kPreemph * frame[0];

            // janela POVEY + zero-pad até n_fft.
            for (int k = 0; k < kFrameLen; ++k) fftBuf_[k] = frame[k] * janela_[k];
            for (int k = kFrameLen; k < kNFft; ++k) fftBuf_[k] = 0.0f;

            // power spectrum.
            std::array<float, kNFreqs> power{};
#if TEM_FFTW3
            fftwf_execute(fftPlan_);
            for (int k = 0; k < kNFreqs; ++k) {
                const float re = fftOut_[k][0];  // NOLINT
                const float im = fftOut_[k][1];  // NOLINT
                power[k] = re * re + im * im;     // use_power=true
            }
#else
            for (int k = 0; k < kNFreqs; ++k) {
                float re = 0.0f, im = 0.0f;
                for (int n = 0; n < kNFft; ++n) {
                    const float ang = -2.0f * static_cast<float>(M_PI) * k * n / kNFft;
                    re += fftBuf_[n] * std::cos(ang);
                    im += fftBuf_[n] * std::sin(ang);
                }
                power[k] = re * re + im * im;
            }
#endif
            // mel banks + log (use_log_fbank=true). Floor evita log(0).
            float* row = feats.data() + static_cast<size_t>(t) * kNMels;
            for (int m = 0; m < kNMels; ++m) {
                const float* filt = melFilters_.data() + static_cast<size_t>(m) * kNFreqs;
                float s = 0.0f;
                for (int k = 0; k < kNFreqs; ++k) s += filt[k] * power[k];
                row[m] = std::log(std::max(s, std::numeric_limits<float>::epsilon()));
            }
        }

        // CMN GLOBAL mean-only: feats[:,d] -= mean_t(feats[:,d]).
        for (int d = 0; d < kNMels; ++d) {
            double soma = 0.0;
            for (int t = 0; t < nFrames; ++t)
                soma += feats[static_cast<size_t>(t) * kNMels + d];
            const float md = static_cast<float>(soma / static_cast<double>(nFrames));
            for (int t = 0; t < nFrames; ++t)
                feats[static_cast<size_t>(t) * kNMels + d] -= md;
        }

        // ID-139/LGPD: frame deriva do PCM de voz — zera antes de soltar.
        OPENSSL_cleanse(frame.data(), frame.size() * sizeof(float));
        return feats;
    }
};

GerenciadorEmbeddings::GerenciadorEmbeddings()
    : pimpl_(std::make_unique<Impl>()) {}

GerenciadorEmbeddings::~GerenciadorEmbeddings() {
    // ID-175: zeroing de TODO dado biométrico (voice fingerprint) antes de o heap
    // ser liberado. O destrutor implícito apenas destruía os std::vector, deixando
    // os bytes recuperáveis em RAM/swap (LGPD art. 11).
    zeroarVetorFloat(embeddingMedico_);
    for (auto& s : falantes_) {
        zeroarVetorFloat(s.embedding);
    }
    falantes_.clear();
    // pimpl_ destruído aqui (tipo completo) → libera sessão ONNX + plano FFTW.
}

bool GerenciadorEmbeddings::inicializarONNX(const QString& caminhoModelo) {
    // Não-fatal: ausência de modelo mantém o modo stub (contrato de ID-164).
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qWarning() << "GerenciadorEmbeddings: modelo ECAPA não encontrado em"
                   << caminhoModelo << "— mantendo modo stub.";
        return false;
    }
    try {
        Ort::SessionOptions opts;
        opts.SetIntraOpNumThreads(1);
        opts.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
        pimpl_->session = std::make_unique<Ort::Session>(
            pimpl_->env, caminhoModelo.toUtf8().constData(), opts);

        Ort::AllocatorWithDefaultOptions alloc;

        // Nomes reais dos tensores (export ECAPA varia: "feats"/"input"/"wav" etc.).
        auto inName  = pimpl_->session->GetInputNameAllocated(0, alloc);
        auto outName = pimpl_->session->GetOutputNameAllocated(0, alloc);
        pimpl_->inputName  = inName.get();
        pimpl_->outputName = outName.get();

        // Auto-detecção do tipo de input pela rank da shape:
        //   rank 3 [1, 80, T] → log-mel ; rank 2 [1, T] → waveform crua.
        auto inInfo  = pimpl_->session->GetInputTypeInfo(0);
        auto inShape = inInfo.GetTensorTypeAndShapeInfo().GetShape();
        pimpl_->inputEhMel = (inShape.size() >= 3);

        // Auto-detecção da dimensão do embedding pela última dim do output
        // (ECAPA padrão = 192; variantes resnet/xvector = 512). Dim dinâmica (-1)
        // → fallback 192 (padrão speechbrain VoxCeleb).
        auto outInfo  = pimpl_->session->GetOutputTypeInfo(0);
        auto outShape = outInfo.GetTensorTypeAndShapeInfo().GetShape();
        int dimDet = -1;
        if (!outShape.empty()) {
            const int64_t last = outShape.back();
            if (last > 0) dimDet = static_cast<int>(last);
            else if (outShape.size() >= 2 && outShape[outShape.size() - 2] > 0)
                dimDet = static_cast<int>(outShape[outShape.size() - 2]);
        }
        pimpl_->embeddingDim = (dimDet > 0) ? dimDet : 192;

        qDebug() << "GerenciadorEmbeddings: ECAPA-TDNN carregado. input="
                 << QString::fromStdString(pimpl_->inputName)
                 << (pimpl_->inputEhMel ? "(mel)" : "(waveform)")
                 << "output=" << QString::fromStdString(pimpl_->outputName)
                 << "dim=" << pimpl_->embeddingDim;
        return true;
    } catch (const std::exception& e) {
        qCritical() << "GerenciadorEmbeddings: erro ao carregar ECAPA ONNX:" << e.what();
        pimpl_->session.reset();
        return false;
    }
}

bool GerenciadorEmbeddings::onnxCarregado() const noexcept {
    return pimpl_ && pimpl_->session != nullptr;
}

std::vector<float> GerenciadorEmbeddings::extrairEmbedding(const std::vector<float>& audio) const {
    // MODO STUB: sem modelo → contrato de ID-164 (512 zeros). Não loga PCM (LGPD).
    //
    // ID-288/F5 — NOTA de dimensão: o modelo real de produção (CAM++ advanced) tem
    // dim 192, não 512. Mantemos o stub em 512 DE PROPÓSITO: (1) o teste ID-164
    // (tdd_*ExtraiEmbedding*) fixa o contrato {empty | 512} para o caminho stub;
    // (2) o stub NUNCA participa de comparação real — similaridade() é fail-safe a
    // size-mismatch (retorna 0); (3) a dimensão real (192) só vale quando a sessão
    // ONNX está carregada (ramo abaixo, lê a shape do grafo). Trocar para 192 aqui
    // quebraria o teste sem ganho funcional. Inconsistência consciente e inócua.
    if (!pimpl_ || !pimpl_->session) {
        qDebug() << "GerenciadorEmbeddings: extrairEmbedding (stub, sem modelo)";
        return std::vector<float>(512, 0.0f);
    }
    if (audio.empty()) return {};

    try {
        Ort::Value inputTensor{nullptr};
        std::vector<int64_t> inputShape;
        std::vector<float>   mel;   // mantém vivo o buffer enquanto o tensor o referencia
        int nFrames = 0;

        if (pimpl_->inputEhMel) {
            // F3/ID-288: front-end fbank Kaldi TIME-MAJOR [1, T, 80] (não mais [1,80,T]).
            // O buffer é montado time-major (frame externo, bin interno); a shape ONNX
            // espelha esse layout — casar a shape SEM casar o layout é o bug clássico.
            mel = pimpl_->computarFbank(audio.data(),
                                        static_cast<int>(audio.size()), nFrames);
            if (mel.empty() || nFrames <= 0) {
                // Áudio menor que um frame (25ms) → sem features. Devolve vazio.
                return {};
            }
            inputShape = {1, nFrames, kNMels};
            inputTensor = Ort::Value::CreateTensor<float>(
                pimpl_->memoryInfo, mel.data(), mel.size(),
                inputShape.data(), inputShape.size());
        } else {
            // Waveform crua [1, T_samples] — o modelo computa o front-end internamente.
            inputShape = {1, static_cast<int64_t>(audio.size())};
            inputTensor = Ort::Value::CreateTensor<float>(
                pimpl_->memoryInfo, const_cast<float*>(audio.data()), audio.size(),
                inputShape.data(), inputShape.size());
        }

        const char* inputNames[]  = {pimpl_->inputName.c_str()};
        const char* outputNames[] = {pimpl_->outputName.c_str()};

        auto outputs = pimpl_->session->Run(
            Ort::RunOptions{nullptr}, inputNames, &inputTensor, 1, outputNames, 1);

        // ID-139/LGPD: o mel deriva do PCM de voz — zera assim que a inferência o consumiu.
        if (!mel.empty())
            OPENSSL_cleanse(mel.data(), mel.size() * sizeof(float));

        if (outputs.empty()) return {};

        float* outData = outputs.front().GetTensorMutableData<float>();
        const size_t outCount = outputs.front().GetTensorTypeAndShapeInfo().GetElementCount();
        if (outCount == 0) return {};

        std::vector<float> embedding(outData, outData + outCount);

        // Normalização L2 → vetor unitário (cosine similarity vira produto interno).
        const float normaSq = std::inner_product(
            embedding.begin(), embedding.end(), embedding.begin(), 0.0f);
        const float norma = std::sqrt(normaSq);
        if (norma > 1e-6f) {
            for (float& v : embedding) v /= norma;
        }
        return embedding;
    } catch (const std::exception& e) {
        qCritical() << "GerenciadorEmbeddings: erro na inferência ECAPA:" << e.what();
        return {};
    }
}

std::vector<float> GerenciadorEmbeddings::extrairEmbedding(const IAudioFrame& frame) const {
    // ADR-0004: lê o PCM direto do SecureVec. Copia para vector<float> contíguo
    // (a inferência precisa de buffer mutável/contíguo); a cópia é zerada no fim.
    if (frame.pcm.empty()) {
        // Mantém o contrato de modo stub mesmo para frame vazio sem modelo.
        return extrairEmbedding(std::vector<float>{});
    }
    std::vector<float> copia(frame.pcm.begin(), frame.pcm.end());
    std::vector<float> emb = extrairEmbedding(copia);
    // ID-175/LGPD art.11: a cópia do PCM biométrico não pode sobreviver em heap.
    OPENSSL_cleanse(copia.data(), copia.size() * sizeof(float));
    return emb;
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

std::vector<float> GerenciadorEmbeddings::computarFbankParaTeste(
    const std::vector<float>& pcm, int& tOut) const {
    // F3/ID-288: ponto de acesso controlado ao featurizer fbank (PIMPL privado) para o
    // teste de paridade contra o gabarito kaldi-native-fbank. Devolve [T,80] time-major
    // já com CMN global (mesma saída que alimenta o ONNX no ramo inputEhMel).
    tOut = 0;
    if (!pimpl_ || pcm.empty()) return {};
    return pimpl_->computarFbank(pcm.data(), static_cast<int>(pcm.size()), tOut);
}

std::expected<void, QString> GerenciadorEmbeddings::salvarEmbeddingMedico(ICriptografia* cripto) {
    // ID-271: overload CANÔNICO — usa o MESMO path que revogarEmbeddingMedico() consome,
    // fechando a divergência salvar-aqui/revogar-ali. Antes de gravar, migra um eventual
    // template em path legado (read-after-write, padrão ID-169).
    const QString canonico = caminhoEmbeddingMedico();

    // ── Migração de path legado (ID-271, padrão read-after-write de ID-169) ──────────
    // Se uma versão antiga gravou o template num caminho divergente (registrado em
    // SK::kEmbeddingPathLegado), movemos para o canônico de forma idempotente e segura:
    //   1. copia legado → canônico;
    //   2. READ-AFTER-WRITE: relê o canônico e confirma byte-a-byte antes de apagar;
    //   3. só então remove o legado e limpa a chave.
    // Falha em qualquer etapa => preserva o legado (fail-secure: dado não é perdido).
    {
        QSettings settings;
        const QString legado = settings.value(SK::kEmbeddingPathLegado).toString();
        if (!legado.isEmpty() && legado != canonico && QFile::exists(legado)) {
            QFile origem(legado);
            QByteArray blob;
            if (origem.open(QIODevice::ReadOnly)) {
                blob = origem.readAll();
                origem.close();
            }
            if (blob.isEmpty()) {
                qWarning() << "GerenciadorEmbeddings: template legado ilegível/vazio — migração ignorada";
            } else {
                QFile destino(canonico);
                bool gravou = false;
                if (destino.open(QIODevice::WriteOnly)) {
                    // ID-274 (CWE-732): mesmo 0600 do template canônico.
                    destino.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                    gravou = (destino.write(blob) == blob.size());
                    destino.close();
                }

                // READ-AFTER-WRITE: confirma que o canônico tem exatamente o blob legado.
                bool confirmado = false;
                if (gravou) {
                    QFile verif(canonico);
                    if (verif.open(QIODevice::ReadOnly)) {
                        confirmado = (verif.readAll() == blob);
                        verif.close();
                    }
                }

                if (confirmado) {
                    // Só agora é seguro apagar o legado e limpar a âncora de migração.
                    if (!QFile::remove(legado)) {
                        qWarning() << "GerenciadorEmbeddings: template migrado mas falha ao remover legado";
                    }
                    settings.remove(SK::kEmbeddingPathLegado);
                    settings.sync();
                    qInfo() << "GerenciadorEmbeddings: template biométrico migrado para path canônico (ID-271)";
                } else {
                    // Fail-secure: não removemos o legado se o canônico não confere.
                    qCritical() << "GerenciadorEmbeddings: read-after-write da migração falhou — legado preservado";
                }
                // blob é o template CIFRADO (não é plaintext biométrico), mas zeramos
                // por higiene defensiva já que é dado sensível em RAM.
                cleanseByteArray(blob);
            }
        }
    }

    // Grava o template atual em RAM no path canônico (núcleo compartilhado).
    return gravarEmbeddingCifrado(embeddingMedico_, canonico, cripto);
}

void GerenciadorEmbeddings::salvarEmbeddingMedico(const QString& caminho, ICriptografia* cripto) {
    // ID-271: overload DEPRECIADO mantido para compatibilidade. Delega ao núcleo
    // compartilhado; o resultado é descartado para preservar a assinatura void original.
    (void) gravarEmbeddingCifrado(embeddingMedico_, caminho, cripto);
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
