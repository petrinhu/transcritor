#include "backend/motor_sherpa_whisper.hpp"
#include "foundation/audio_constants.hpp"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <mutex>
#include <string>

#ifdef HAS_SHERPA_ONNX
#include "sherpa-onnx/c-api/cxx-api.h"
#include <QProcess>
#include <QStringList>
#include <cstdint>
#endif

// ── Nomes canônicos dos arquivos do tarball sherpa-onnx-whisper-large-v3 ──────
// R1.6: a FONTE DA VERDADE migrou para o header (MotorSherpaWhisper::kEncoderNome
// etc.) — adapter, Foundation e catálogo a compartilham (DRY). Aliases locais só
// para legibilidade do código de inferência abaixo.
// (ver docs/specs/2026-06-16-spike-sherpa-resultado.md §5.1 e engines.json R1.2)
namespace {
constexpr const char* kEncoderNome = MotorSherpaWhisper::kEncoderNome;
constexpr const char* kDecoderNome = MotorSherpaWhisper::kDecoderNome;
constexpr const char* kTokensNome = MotorSherpaWhisper::kTokensNome;
} // namespace

// ── Impl (pimpl) ──────────────────────────────────────────────────────────────

struct MotorSherpaWhisper::Impl {
    mutable std::mutex mutex_;
    QString prompt_;
    bool carregado_ = false;
    bool forcarCpu_ = false; // toggle "Usar na CPU" (ID-305/306) — aplicado na carga
    // Backend efetivo reportado por backendAtivo(). "GPU"/"CPU" pós-carga; antes
    // disso, identificação do engine para tooltip/diagnóstico.
    QString backend_ = "sherpa-onnx (não carregado)";

#ifdef HAS_SHERPA_ONNX
    // OfflineRecognizer é MoveOnly (RAII sobre o handle C). optional para permitir
    // recarregar/descarregar. O handle real é válido quando .Get() != nullptr.
    std::optional<sherpa_onnx::cxx::OfflineRecognizer> recognizer_;
#endif
};

#ifdef HAS_SHERPA_ONNX
namespace {

// Mede a VRAM usada (MiB) na 1ª GPU NVIDIA via nvidia-smi. É exatamente a forma
// como o spike (§2.3) provou execução na GPU: o processo aparece como compute-app
// e a VRAM sobe ao carregar o modelo. Aqui usamos a métrica agregada da GPU
// (memory.used), medida ANTES e DEPOIS do Create, para inferir o provider EFETIVO
// sem linkar NVML. Retorna -1 se nvidia-smi não existe / falha (GPU não-NVIDIA,
// CI headless) — nesse caso a detecção por delta é inconclusiva (tratada no caller).
int vramUsadaMiB() {
    QProcess p;
    p.start(QStringLiteral("nvidia-smi"),
            {QStringLiteral("--query-gpu=memory.used"),
             QStringLiteral("--format=csv,noheader,nounits"), QStringLiteral("--id=0")});
    // Timeout curto: nvidia-smi é I/O de driver; não pode travar o boot do engine.
    if (!p.waitForStarted(2000))
        return -1;
    if (!p.waitForFinished(3000)) {
        p.kill();
        p.waitForFinished(500);
        return -1;
    }
    if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0)
        return -1;
    bool ok = false;
    const QString out = QString::fromLatin1(p.readAllStandardOutput()).trimmed();
    // Pode vir multilinha (múltiplas GPUs) mesmo com --id=0 em alguns drivers; 1ª linha.
    const QString primeira = out.split('\n', Qt::SkipEmptyParts).value(0).trimmed();
    const int mib = primeira.toInt(&ok);
    return ok ? mib : -1;
}

// Localiza os 3 arquivos do modelo a partir do `caminho` informado (diretório OU
// um dos .onnx). Preenche enc/dec/tok com paths absolutos existentes; retorna
// false se algum faltar. NÃO faz I/O pesado — só QFileInfo/QDir.
bool resolverArquivosModelo(const QString& caminho, QString& enc, QString& dec, QString& tok) {
    QFileInfo info(caminho);
    QDir dir;
    if (info.isDir()) {
        dir = QDir(caminho);
    } else if (info.isFile()) {
        dir = info.absoluteDir(); // .onnx → diretório-pai
    } else {
        return false;
    }
    enc = dir.absoluteFilePath(QString::fromLatin1(kEncoderNome));
    dec = dir.absoluteFilePath(QString::fromLatin1(kDecoderNome));
    tok = dir.absoluteFilePath(QString::fromLatin1(kTokensNome));
    // R1.6: presença = mesma autoridade que a Foundation usa (modeloExisteNoDisco).
    return MotorSherpaWhisper::modeloPresenteEm(dir.absolutePath());
}

} // namespace
#endif // HAS_SHERPA_ONNX

// ── Construtores ────────────────────────────────────────────────────────────────

MotorSherpaWhisper::MotorSherpaWhisper() : pimpl_(std::make_unique<Impl>()) {}
MotorSherpaWhisper::~MotorSherpaWhisper() = default;

// ── modeloPresenteEm (R1.6) — checagem de layout, disponível SEMPRE ───────────
// Autoridade única da "presença do modelo": os 3 arquivos nativos existem em `dir`.
// Compilado COM ou SEM HAS_SHERPA_ONNX (a Foundation a usa para resolverCaminho/
// modeloExisteNoDisco e os testes de contrato rodam sem GPU). Sem I/O pesado.
bool MotorSherpaWhisper::modeloPresenteEm(const QString& dir) {
    if (dir.isEmpty())
        return false;
    const QFileInfo info(dir);
    if (!info.isDir())
        return false; // o subdir do modelo precisa existir como diretório
    const QDir d(dir);
    return QFile::exists(d.absoluteFilePath(QString::fromLatin1(kEncoderNome))) &&
           QFile::exists(d.absoluteFilePath(QString::fromLatin1(kDecoderNome))) &&
           QFile::exists(d.absoluteFilePath(QString::fromLatin1(kTokensNome)));
}

// ── resolverIdioma (pura) — espelha MotorWhisper ──────────────────────────────

QString MotorSherpaWhisper::resolverIdioma(const QString& idioma) {
    const QString t = idioma.trimmed();
    if (t.isEmpty() || t.compare("auto", Qt::CaseInsensitive) == 0)
        return QStringLiteral("pt");
    return t;
}

// ── ID-345: clampAmostras30s (pura) — guard contra a truncagem silenciosa ─────
//
// O whisper sherpa processa só os PRIMEIROS 30 s e descarta o resto SILENCIOSAMENTE
// (offline-recognizer-whisper-impl.h). 30 s @ 16 kHz mono = 480000 amostras. Cortar > 30 s
// aqui, com um qWarning no caller, torna a perda VISÍVEL (defense-in-depth).
namespace {
// 30 s a 16 kHz mono -- o teto duro do whisper sherpa.
// kSampleRate: fonte unica da verdade em audio_constants.hpp (audio::kSampleRate).
constexpr size_t kMaxAmostras30s =
    static_cast<size_t>(30) * static_cast<size_t>(audio::kSampleRate); // 480000
} // namespace

size_t MotorSherpaWhisper::clampAmostras30s(size_t n) {
    return (n > kMaxAmostras30s) ? kMaxAmostras30s : n;
}

// ── definirPreferenciaDispositivo ─────────────────────────────────────────────

void MotorSherpaWhisper::definirPreferenciaDispositivo(bool forcarCpu) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->forcarCpu_ = forcarCpu;
}

// ── carregarModelo ────────────────────────────────────────────────────────────

bool MotorSherpaWhisper::carregarModelo(const QString& caminho) {
    if (caminho.isEmpty())
        return false;

#ifdef HAS_SHERPA_ONNX
    QString enc, dec, tok;
    if (!resolverArquivosModelo(caminho, enc, dec, tok)) {
        qWarning() << "MotorSherpaWhisper: modelo não localizável em" << caminho
                   << "— esperado diretório (ou .onnx) com" << kEncoderNome << "+" << kDecoderNome
                   << "+" << kTokensNome;
        return false;
    }

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);

    using namespace sherpa_onnx::cxx;
    OfflineRecognizerConfig config;
    config.model_config.whisper.encoder = enc.toStdString();
    config.model_config.whisper.decoder = dec.toStdString();
    config.model_config.whisper.language = resolverIdioma(QStringLiteral("pt")).toStdString();
    config.model_config.whisper.task = "transcribe";
    config.model_config.tokens = tok.toStdString();
    config.model_config.num_threads = 4;
    // Política GPU-first com fallback CPU detectado (R-1 do spike): pede "cuda" salvo
    // toggle explícito de CPU. Se o CUDA falhar, o ORT cai p/ CPU — detectamos abaixo.
    const bool pediuGpu = !pimpl_->forcarCpu_;
    config.model_config.provider = pediuGpu ? "cuda" : "cpu";

    // Mede a VRAM ANTES de criar o recognizer (só relevante se pedimos GPU).
    const int vramAntes = pediuGpu ? vramUsadaMiB() : -1;

    OfflineRecognizer rec = OfflineRecognizer::Create(config);
    if (rec.Get() == nullptr) {
        qCritical() << "MotorSherpaWhisper: OfflineRecognizer::Create falhou (handle nulo) —"
                    << "modelos/libs inválidos para" << caminho;
        pimpl_->carregado_ = false;
        return false;
    }

    // ── Detecção do provider EFETIVO (GPU vs fallback CPU silencioso) ──────────
    // O ORT NÃO informa pela API CXX se aceitou o CUDAExecutionProvider; ele apenas
    // cai p/ CPU se não conseguir. Inferimos pela VRAM: carregar large-v3 INT8 na
    // GPU sobe a VRAM em ~vários GB (pico 3.2-3.8 GB no spike). Um delta material
    // (> limiar conservador) ⇒ rodou na GPU; delta ~0 ⇒ caiu p/ CPU.
    QString backendEfetivo;
    if (!pediuGpu) {
        backendEfetivo = QStringLiteral("CPU");
    } else if (vramAntes < 0) {
        // Sem nvidia-smi (GPU não-NVIDIA / CI): detecção inconclusiva. Reportamos o
        // que foi PEDIDO com marca de incerteza e logamos — não afirmamos GPU falsa.
        backendEfetivo = QStringLiteral("GPU (não verificado: nvidia-smi indisponível)");
        qWarning() << "MotorSherpaWhisper: provider=cuda pedido, mas nvidia-smi indisponível —"
                   << "não foi possível confirmar execução na GPU (pode ter caído p/ CPU).";
    } else {
        const int vramDepois = vramUsadaMiB();
        // Limiar conservador: o encoder INT8 sozinho tem 732 MB; exigimos um salto
        // claramente acima de ruído de outras apps. 256 MiB separa "carregou na GPU"
        // de "fallback CPU" (que não toca a VRAM) com folga.
        constexpr int kLimiarVramMiB = 256;
        const int delta = (vramDepois >= 0) ? (vramDepois - vramAntes) : -1;
        if (delta >= kLimiarVramMiB) {
            backendEfetivo = QStringLiteral("GPU");
            qInfo() << "MotorSherpaWhisper: rodando na GPU (CUDA) — VRAM +" << delta << "MiB";
        } else {
            backendEfetivo = QStringLiteral("CPU (fallback de CUDA)");
            qWarning() << "MotorSherpaWhisper: provider=cuda PEDIDO mas o onnxruntime caiu para"
                       << "CPU (VRAM Δ" << delta << "MiB <" << kLimiarVramMiB
                       << "). Inferência ~6x mais lenta (RTF ~2.0). Verifique libs CUDA/cuDNN"
                       << "e VRAM livre — ver docs/RUNTIME_GPU.md.";
        }
    }

    pimpl_->recognizer_.emplace(std::move(rec));
    pimpl_->carregado_ = true;
    pimpl_->backend_ = QStringLiteral("sherpa-onnx whisper-large-v3 (%1)").arg(backendEfetivo);
    qInfo() << "MotorSherpaWhisper: modelo carregado —" << pimpl_->backend_ << "(" << caminho
            << ")";
    return true;
#else
    qWarning() << "MotorSherpaWhisper: compilado sem HAS_SHERPA_ONNX — modelo não carregado.";
    return false;
#endif
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorSherpaWhisper::modeloCarregado() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->carregado_;
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<IMotorTranscricao::ResultadoTranscricao>
MotorSherpaWhisper::transcrever(IAudioFrame&& frame, const QString& idioma) {
    // ID-13 (ADR-0004): somos donos temporários do quadro; ao retornar, o pcm
    // (SecureVec, ZeroingAllocator) é zerado por RAII, inclusive em exceção.
    // Lemos as amostras DIRETO do SecureVec — sem copiar para std::vector comum
    // (lição de segurança da auditoria: PCM de voz é dado biométrico/LGPD).
    const SecureVec<float>& amostras = frame.pcm;

    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    if (!pimpl_->carregado_)
        return std::nullopt;

#ifdef HAS_SHERPA_ONNX
    if (!pimpl_->recognizer_ || pimpl_->recognizer_->Get() == nullptr)
        return std::nullopt;

    // Áudio vazio → texto vazio (não é erro). Coerente com MotorWhisper.
    if (amostras.empty())
        return ResultadoTranscricao{QString(), 1.0f};

    Q_UNUSED(idioma); // o idioma é fixado no modelo em carregarModelo() (Whisper ONNX
                      // do sherpa exige language na config do recognizer, não por chamada).
    try {
        using namespace sherpa_onnx::cxx;
        OfflineStream stream = pimpl_->recognizer_->CreateStream();
        // ID-345: o whisper sherpa TRUNCA áudio > 30 s SILENCIOSAMENTE. Guard
        // defensivo (defense-in-depth): clampa para os primeiros 30 s e LOGA — perda
        // VISÍVEL, nunca silenciosa. Na prática NÃO dispara: o teto de chunking da
        // Foundation (kTetoMs ≤ 28 s) já despacha janelas abaixo de 30 s. Mantém o
        // contrato (retorna ResultadoTranscricao); processa só os 30 s iniciais.
        const size_t nProc = clampAmostras30s(amostras.size());
        if (nProc < amostras.size()) {
            qWarning().noquote()
                << "MotorSherpaWhisper: janela de"
                << QString::number(static_cast<double>(amostras.size()) /
                                       static_cast<double>(audio::kSampleRate),
                                   'f', 1)
                << "s > 30 s — o whisper sherpa trunca; processando só os primeiros 30 s "
                   "(ver ID-345)";
        }
        // sample_rate fixo 16 kHz mono (contrato do pipeline / IAudioFrame default).
        // amostras.data() é const float* contíguo do SecureVec — passado direto (só os
        // primeiros nProc são consumidos pelo recognizer).
        stream.AcceptWaveform(audio::kSampleRate, amostras.data(), static_cast<int32_t>(nProc));
        pimpl_->recognizer_->Decode(&stream);
        const OfflineRecognizerResult r = pimpl_->recognizer_->GetResult(&stream);
        // O sherpa entrega texto UTF-8 decodificado diretamente.
        // Confianca nao e exposta pela API do sherpa → neutro 1.0.
        return ResultadoTranscricao{QString::fromStdString(r.text).trimmed(), 1.0f};
    } catch (const std::exception& e) {
        qCritical() << "MotorSherpaWhisper: erro na inferência:" << e.what();
        return std::nullopt;
    }
#else
    Q_UNUSED(idioma);
    return std::nullopt;
#endif
}

// ── definirPromptInicial ──────────────────────────────────────────────────────

void MotorSherpaWhisper::definirPromptInicial(const QString& prompt) {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    pimpl_->prompt_ = prompt;
    // NOTA: o Whisper ONNX do sherpa-onnx (OfflineWhisperModelConfig) não expõe
    // initial_prompt na CXX API desta versão (1.13.3). Guardamos para uso futuro
    // (hotwords/SetConfig) sem quebrar o contrato da porta.
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorSherpaWhisper::backendAtivo() const {
    std::lock_guard<std::mutex> lk(pimpl_->mutex_);
    return pimpl_->backend_;
}
