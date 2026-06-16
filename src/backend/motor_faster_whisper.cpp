#include "backend/motor_faster_whisper.hpp"
#include "utils/fft_real.hpp" // A1/ADR-0006: FFT r2c via pocketfft (BSD-3), ex-FFTW3F
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#ifdef HAS_FASTER_WHISPER
#include <ctranslate2/models/whisper.h>
#include <ctranslate2/storage_view.h>
#include <ctranslate2/types.h>
#endif

// ── Constantes do pipeline Whisper ───────────────────────────────────────────
static constexpr int kSampleRate = 16000;
static constexpr int kChunkLen = 30;                      // segundos
static constexpr int kNSamples = kSampleRate * kChunkLen; // 480 000
static constexpr int kNFft = 400;
static constexpr int kHopLen = 160;
// ID-131b: n_mels é derivado do modelo (large-v3 = 128; large-v2/medium/base = 80).
// kNMelsMax dimensiona o filterbank pré-computado; o valor efetivo (nMels_) é
// lido do preprocessor_config.json em carregarModelo().
static constexpr int kNMelsMax = 128;
static constexpr int kNMelsDefault = 80;
static constexpr int kNFreqs = kNFft / 2 + 1; // 201
static constexpr int kNFrames = 3000;
static constexpr float kFMax = 8000.0f;
static constexpr float kFMin = 0.0f;

// ── Byte-level BPE decode (GPT-2 / Whisper) ──────────────────────────────────
// O tokenizer do Whisper mapeia cada byte UTF-8 do texto para um code point unicode
// "imprimível" via a tabela bytes_to_unicode (Radford et al., GPT-2). Para recuperar
// o texto é preciso reverter esse mapa: code point unicode → byte original, depois
// interpretar a sequência de bytes como UTF-8.
namespace {

// Constrói o mapa inverso { code point unicode → byte (0..255) } da tabela
// bytes_to_unicode do GPT-2.
//
// bs = ['!'..'~'] + ['¡'..'¬'] + ['®'..'ÿ']   (bytes já "imprimíveis", mapeados pra si)
// para cada byte b 0..255 não presente em bs: bs.append(b); cs.append(256 + n); n++
// resultado direto = { byte → code point }; aqui devolvemos o INVERSO.
const std::unordered_map<uint32_t, uint8_t>& mapaUnicodeParaByte() {
    static const std::unordered_map<uint32_t, uint8_t> mapa = [] {
        std::array<bool, 256> incluido{}; // byte já tem code point "natural"?
        std::vector<uint8_t> bs;          // bytes na ordem de construção
        std::vector<uint32_t> cs;         // code points correspondentes

        auto adicionarRange = [&](uint32_t lo, uint32_t hi) {
            for (uint32_t c = lo; c <= hi; ++c) {
                bs.push_back(static_cast<uint8_t>(c));
                cs.push_back(c);
                incluido[c] = true;
            }
        };
        // Os três ranges "imprimíveis" do GPT-2: '!'..'~', '¡'..'¬', '®'..'ÿ'.
        adicionarRange(static_cast<uint32_t>('!'), static_cast<uint32_t>('~')); // 33..126
        adicionarRange(0xA1, 0xAC);                                             // ¡..¬
        adicionarRange(0xAE, 0xFF);                                             // ®..ÿ

        // Bytes restantes ganham code points 256, 257, … na ordem crescente do byte.
        uint32_t n = 0;
        for (uint32_t b = 0; b < 256; ++b) {
            if (!incluido[b]) {
                bs.push_back(static_cast<uint8_t>(b));
                cs.push_back(256 + n);
                ++n;
            }
        }

        std::unordered_map<uint32_t, uint8_t> inverso;
        inverso.reserve(256);
        for (size_t i = 0; i < bs.size(); ++i)
            inverso.emplace(cs[i], bs[i]); // code point → byte
        return inverso;
    }();
    return mapa;
}

} // namespace

// ── Mel filterbank ────────────────────────────────────────────────────────────
// Escala O'Shaughnessy: mel = 1127 * ln(1 + f/700)
static float hzToMel(float hz) {
    return 1127.0f * std::log(1.0f + hz / 700.0f);
}
static float melToHz(float mel) {
    return 700.0f * (std::exp(mel / 1127.0f) - 1.0f);
}

// Computa nMels × 201 filtros triangulares (norm=None, htk=False, igual ao librosa).
// nMels deriva do modelo (80 ou 128): large-v3 usa 128 mel bins.
static std::vector<float> construirFiltrosMel(int nMels) {
    std::vector<float> filters(static_cast<size_t>(nMels) * kNFreqs, 0.0f);

    float melMin = hzToMel(kFMin);
    float melMax = hzToMel(kFMax);

    // nMels + 2 pontos igualmente espaçados em Mel
    std::vector<float> melPts(nMels + 2);
    for (int i = 0; i < nMels + 2; ++i)
        melPts[i] = melMin + static_cast<float>(i) * (melMax - melMin) / (nMels + 1);

    // Converter para índices de bin FFT
    std::vector<int> bins(nMels + 2);
    for (int i = 0; i < nMels + 2; ++i)
        bins[i] = static_cast<int>(std::floor((kNFft + 1) * melToHz(melPts[i]) / kSampleRate));

    for (int m = 0; m < nMels; ++m) {
        int lo = bins[m];
        int ctr = bins[m + 1];
        int hi = bins[m + 2];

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
    QString prompt_;
    bool carregado_ = false;
    std::mutex mutex_;

    // ID-131b: n_mels efetivo do modelo (80 ou 128). Padrão 80; redefinido em
    // carregarModelo() pela leitura do preprocessor_config.json. O filterbank é
    // reconstruído quando muda.
    int nMels_ = kNMelsDefault;
    // Backend efetivo após carregar (para backendAtivo()): "cuda" | "cpu".
    QString deviceAtivo_ = "cpu";
    QString computeAtivo_; // "int8_float16" | "int8" | ...

    // Mel filterbank pré-computado (reconstruído quando nMels_ muda)
    std::vector<float> melFilters_; // nMels_ × kNFreqs

    // FFT r2c (pocketfft, BSD-3): reusada a cada frame. A entrada (fftBuf_) NÃO é
    // destruída — equivale ao antigo FFTW_PRESERVE_INPUT.
    std::vector<float> fftBuf_; // kNFft
    utils::FftReal<float> fft_{static_cast<std::size_t>(kNFft)};

    // Janela de Hann periódica (kNFft amostras)
    std::vector<float> hannWin_;

#ifdef HAS_FASTER_WHISPER
    std::unique_ptr<ctranslate2::models::Whisper> modelo_;
#endif

    // melFilters_ na init list: construirFiltrosMel() é função livre. Inicia com o
    // padrão (80); carregarModelo() reconstrói com nMels_ do modelo se diferir.
    Impl() : melFilters_(construirFiltrosMel(kNMelsDefault)) {
        // Janela de Hann periódica: w[n] = 0.5*(1 - cos(2π*n/N))
        hannWin_.resize(kNFft);
        for (int n = 0; n < kNFft; ++n)
            hannWin_[n] = 0.5f * (1.0f - std::cos(2.0f * M_PI * n / kNFft));

        fftBuf_.resize(kNFft, 0.0f);
    }

    ~Impl() = default;

    // Converte amostras PCM float32 → log-mel spectrogram kNMels × kNFrames
    // Segue exatamente librosa.stft(center=True) + faster-whisper log_mel_spectrogram()
    std::vector<float> computarMel(const std::vector<float>& amostras) {
        // 1. Trim/pad para kNSamples
        std::vector<float> audio(kNSamples, 0.0f);
        size_t copiar = std::min(amostras.size(), static_cast<size_t>(kNSamples));
        std::copy(amostras.begin(), amostras.begin() + static_cast<ptrdiff_t>(copiar),
                  audio.begin());

        // 2. Reflect-pad kNFft/2 = 200 amostras em cada extremo (center=True)
        const int pad = kNFft / 2;
        std::vector<float> padded(kNSamples + 2 * pad, 0.0f);
        // lado esquerdo: reflexão dos primeiros 'pad' elementos
        for (int i = 0; i < pad; ++i)
            padded[pad - 1 - i] = audio[i + 1]; // reflect: índices 1..pad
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

            fft_.execute(fftBuf_.data());

            for (int k = 0; k < kNFreqs; ++k) {
                float re = fft_.real(k);
                float im = fft_.imag(k);
                powerSpec[t * kNFreqs + k] = re * re + im * im;
            }
        }

        // 4. Aplicar filtros Mel (nMels_ × 201) sobre espectro (kNFrames × 201)
        // resultado: nMels_ × kNFrames (Mel-major, como CTranslate2 espera)
        std::vector<float> mel(static_cast<size_t>(nMels_) * kNFrames, 0.0f);
        for (int m = 0; m < nMels_; ++m) {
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

        return mel; // shape logicamente [nMels_, kNFrames] (ex.: [128, 3000] no large-v3)
    }
};

#ifdef HAS_FASTER_WHISPER
namespace {
// ID-131b: lê feature_size (n_mels) do preprocessor_config.json do modelo.
// large-v3 = 128; large-v2/medium/base/small = 80. Fallback 80 se ausente.
int lerNMelsDoModelo(const QString& dirModelo) {
    const QString cfgPath = QDir(dirModelo).filePath("preprocessor_config.json");
    QFile f(cfgPath);
    if (!f.open(QIODevice::ReadOnly))
        return kNMelsDefault;
    const QByteArray bytes = f.readAll();
    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return kNMelsDefault;
    const QJsonValue v = doc.object().value("feature_size");
    if (!v.isDouble())
        return kNMelsDefault;
    const int n = v.toInt(kNMelsDefault);
    return (n == 80 || n == 128) ? n : kNMelsDefault;
}
} // namespace
#endif

MotorFasterWhisper::MotorFasterWhisper() : pimpl_(std::make_unique<Impl>()) {}

MotorFasterWhisper::~MotorFasterWhisper() = default;

QString MotorFasterWhisper::decodificarBpeBytes(const std::vector<std::string>& tokens) {
    // 1. Concatena tokens BPE crus, ignorando os especiais (<|...|>). Um token
    //    especial começa com '<' e termina com '>' (ex.: "<|startoftranscript|>").
    //    O resultado é uma string UTF-8 de code points byte-encoded (Ġ, etc.).
    std::string concatenado;
    for (const auto& token : tokens) {
        if (token.empty())
            continue;
        if (token.front() == '<' && token.back() == '>')
            continue; // token especial — não faz parte do texto
        concatenado += token;
    }

    // 2. Itera por CODE POINT (não por byte): a string concatenada é UTF-8 com code
    //    points > 127 (Ġ = U+0120, etc.). Usar QString resolve a decodificação UTF-8
    //    e expõe os code points via toUcs4().
    const QString comoUnicode =
        QString::fromUtf8(concatenado.c_str(), static_cast<int>(concatenado.size()));
    const QVector<uint32_t> codePoints = comoUnicode.toUcs4();

    // 3. Reverte cada code point para o byte original via o mapa inverso, montando
    //    a sequência de bytes do texto. Code points fora da tabela (256 entradas) são
    //    ignorados defensivamente — não devem ocorrer em saída válida do tokenizer.
    const auto& inverso = mapaUnicodeParaByte();
    std::string bytes;
    bytes.reserve(static_cast<size_t>(codePoints.size()));
    for (const uint32_t cp : codePoints) {
        const auto it = inverso.find(cp);
        if (it != inverso.end())
            bytes.push_back(static_cast<char>(it->second));
    }

    // 4. A sequência de bytes é o texto UTF-8 original (acentos e espaços corretos).
    return QString::fromUtf8(bytes.c_str(), static_cast<int>(bytes.size()));
}

bool MotorFasterWhisper::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty())
        return false;
    if (!QDir(caminho).exists()) {
        qWarning() << "MotorFasterWhisper: diretório não encontrado:" << caminho;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

#ifdef HAS_FASTER_WHISPER
    // ── ID-131b: derivar n_mels do modelo (large-v3 = 128) ────────────────────
    const int nMels = lerNMelsDoModelo(caminho);
    if (nMels != pimpl_->nMels_) {
        pimpl_->nMels_ = nMels;
        pimpl_->melFilters_ = construirFiltrosMel(nMels);
    }
    qDebug() << "MotorFasterWhisper: n_mels do modelo =" << nMels;

    const std::string path = caminho.toStdString();

    // ── Política GPU-first com fallback automático (espelha o SPIKE ID-131b) ───
    // 1) Tenta CUDA com compute_type int8_float16 — OBRIGATÓRIO na RTX 3050 4GB
    //    (float16 = OOM ~3.4GB; int8_float16 = ~2.2GB; qualidade indistinguível,
    //    é o que o Speech Note usa). A libct2-CUDA do wheel faz dlopen lazy das
    //    libs CUDA 12 / cuDNN 9 — o LD_LIBRARY_PATH deve apontá-las (ver docs).
    // 2) Qualquer falha (sem GPU, sem libs CUDA no runtime, OOM no init) →
    //    fallback CPU com int8. CT2 lança std::exception nesses casos; o catch
    //    captura e tenta CPU. Se CPU também falhar, retorna false.
    struct Tentativa {
        ctranslate2::Device device;
        ctranslate2::ComputeType compute;
        const char* deviceTag = nullptr;
        const char* computeTag = nullptr;
    };
    const Tentativa tentativas[] = {
        {ctranslate2::Device::CUDA, ctranslate2::ComputeType::INT8_FLOAT16, "cuda", "int8_float16"},
        {ctranslate2::Device::CPU, ctranslate2::ComputeType::INT8, "cpu", "int8"},
    };

    for (const auto& t : tentativas) {
        try {
            pimpl_->modelo_ = std::make_unique<ctranslate2::models::Whisper>(
                path, t.device, t.compute,
                /*device_indices=*/std::vector<int>{0},
                /*tensor_parallel=*/false);
            pimpl_->caminho_ = path;
            pimpl_->carregado_ = true;
            pimpl_->deviceAtivo_ = QString::fromLatin1(t.deviceTag);
            pimpl_->computeAtivo_ = QString::fromLatin1(t.computeTag);
            qInfo() << "MotorFasterWhisper: modelo carregado em" << t.deviceTag << "/"
                    << t.computeTag << "—" << caminho;
            return true;
        } catch (const std::exception& e) {
            qWarning() << "MotorFasterWhisper: falha ao carregar em" << t.deviceTag << "/"
                       << t.computeTag << ":" << e.what()
                       << (t.device == ctranslate2::Device::CUDA ? "— tentando CPU…" : "");
        }
    }

    qCritical() << "MotorFasterWhisper: não foi possível carregar o modelo (CUDA e CPU falharam):"
                << caminho;
    pimpl_->carregado_ = false;
    return false;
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

    if (!pimpl_->carregado_ || frame.pcm.empty())
        return std::nullopt;

    // ID-13 (ADR-0004): computarMel consome const std::vector<float>& (fora do escopo
    // do ID-13). Espelhamos o pcm num SecureVec local (ZeroingAllocator, primitiva da
    // Foundation — sem violar camadas) e passamos seu .data()/.size(); o frame original
    // é zerado por RAII ao fim. computarMel recebe um std::vector temporário derivado.
    const std::vector<float> amostras(frame.pcm.begin(), frame.pcm.end());

#ifdef HAS_FASTER_WHISPER
    try {
        // Computa log-mel spectrogram: shape [nMels_, 3000] (128 no large-v3)
        std::vector<float> mel = pimpl_->computarMel(amostras);

        // CTranslate2 espera batch dimension: shape [1, nMels_, 3000].
        // A StorageView de entrada é sempre CPU (Device::CPU); CT2 a copia para a
        // GPU internamente quando o modelo está em CUDA. Não casar nMels_ com o
        // modelo dá "expected shape (1,128,3000)" no large-v3 — daí derivar de config.
        ctranslate2::StorageView features(
            {1L, static_cast<long>(pimpl_->nMels_), static_cast<long>(kNFrames)}, mel.data(),
            ctranslate2::Device::CPU);

        // Monta prompt de idioma para transcrição sem timestamps
        QString langTag = "<|" + idioma + "|>";
        std::vector<std::vector<std::string>> prompts = {
            {"<|startoftranscript|>", langTag.toStdString(), "<|transcribe|>", "<|notimestamps|>"}};
        if (!pimpl_->prompt_.isEmpty())
            prompts[0].push_back(pimpl_->prompt_.toStdString());

        ctranslate2::models::WhisperOptions opts;
        opts.beam_size = 1; // greedy — latência mínima para uso médico em tempo real
        opts.max_length = 448;

        // CT2 v4.7.1: generate() é assíncrono — retorna std::vector<std::future<...>>.
        // O .get() bloqueia até a inferência terminar (e re-lança exceções do worker,
        // capturadas pelo catch abaixo).
        auto futures = pimpl_->modelo_->generate(features, prompts, opts);
        if (futures.empty())
            return std::nullopt;

        const ctranslate2::models::WhisperGenerationResult result = futures[0].get();

        if (result.sequences.empty())
            return std::nullopt;

        // Decodifica os tokens BPE byte-level (GPT-2/Whisper) → texto legível.
        // Concatenar os tokens crus produziria lixo (ex.: "ĠPacienteĠdo", "ção"→"Ã§Ã£o");
        // decodificarBpeBytes() reverte o mapa bytes_to_unicode e re-decodifica UTF-8,
        // além de descartar os tokens especiais (<|...|>).
        const QString texto = decodificarBpeBytes(result.sequences[0]);

        float confianca = 1.0f;
        if (result.has_scores())
            confianca = std::exp(result.scores[0]);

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
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    if (!pimpl_->carregado_)
        return "faster-whisper/ctranslate2";
    // Ex.: "faster-whisper/ctranslate2 (cuda/int8_float16)"
    return QStringLiteral("faster-whisper/ctranslate2 (%1/%2)")
        .arg(pimpl_->deviceAtivo_, pimpl_->computeAtivo_);
}
