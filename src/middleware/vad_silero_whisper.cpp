#include "middleware/vad_silero_whisper.hpp"

#include "foundation/audio_constants.hpp"
#include "middleware/processador_vad.hpp"

#include <QDebug>
#include <QFile>
#include <QtGlobal>

#include <algorithm> // std::max
#include <cstdint>   // int64_t
#include <vector>

#include <whisper.h>

/**
 * @file vad_silero_whisper.cpp
 * @brief Implementação do VAD Silero nativo do whisper.cpp (ID-323 F2).
 *
 * Camada: Middleware
 */

namespace {
bool debugAudioAtivo() {
    static const bool ativo = qEnvironmentVariableIsSet("TRANSCRITOR_DEBUG_AUDIO");
    return ativo;
}

// ─── RAII para os handles C de whisper_vad ────────────────────────────────────
// whisper_vad_context* e whisper_vad_segments* são raw do C; encapsulamos em
// unique_ptr com deleter custom para garantir whisper_vad_free / _free_segments
// em qualquer caminho de saída (retorno normal OU exceção).
struct VadContextDeleter {
    void operator()(whisper_vad_context* c) const noexcept {
        if (c)
            whisper_vad_free(c);
    }
};
using VadContextPtr = std::unique_ptr<whisper_vad_context, VadContextDeleter>;

struct VadSegmentsDeleter {
    void operator()(whisper_vad_segments* s) const noexcept {
        if (s)
            whisper_vad_free_segments(s);
    }
};
using VadSegmentsPtr = std::unique_ptr<whisper_vad_segments, VadSegmentsDeleter>;

// Tuning MÉDICO dos whisper_vad_params (ID-323 F2). Parte do default Silero e
// ajusta: silêncio mínimo maior (não cortar no meio de pausa natural da fala
// médica) e padding generoso (não decapitar o início de palavra). Como o uso é
// só GATE (há fala? sim/não), os params de duração são tolerantes — preferimos
// falso-positivo barato (whisper transcreve silêncio → texto vazio filtrado a
// jusante) a falso-negativo (perder fala). Mesma filosofia clínica do ID-311.
whisper_vad_params paramsMedicos() {
    whisper_vad_params p = whisper_vad_default_params();
    p.min_silence_duration_ms = 250; // pausa < 250 ms não encerra a fala
    p.speech_pad_ms = 100;           // 100 ms de folga antes/depois (não cortar palavra)
    return p;
}
} // namespace

struct VadSileroWhisper::Impl {
    VadContextPtr ctx;       // nullptr → operando em fallback
    ProcessadorVAD fallback; // RMS híbrido do ID-311; sempre construído e inicializado
    whisper_vad_params params = paramsMedicos();

    Impl() { fallback.inicializar(audio::kSampleRate); }
};

VadSileroWhisper::VadSileroWhisper(const std::string& caminhoModelo, bool usarGpu)
    : pimpl_(std::make_unique<Impl>()) {
    if (caminhoModelo.empty() || !QFile::exists(QString::fromStdString(caminhoModelo))) {
        qWarning() << "VadSileroWhisper: modelo VAD ausente em"
                   << QString::fromStdString(caminhoModelo) << "→ fallback ProcessadorVAD (RMS)";
        return; // fallback
    }

    auto cparams = whisper_vad_default_context_params();
    // ID-323 F2 (fix smoke-test): VAD SEMPRE em CPU. O LSTM do Silero NÃO roda no
    // backend ggml-vulkan da whisper.cpp v1.8.6 — com use_gpu=true o boot aborta em
    // whisper_vad_init_context ("whisper_backend_init_gpu: no GPU found" →
    // ggml_abort "pre-allocated tensor in buffer Vulkan0 cannot run the operation").
    // E o modelo é minúsculo (0.88 MB): CPU é instantâneo e não disputa VRAM com o
    // STT (que segue na GPU). `usarGpu` é mantido na assinatura por compat, ignorado.
    (void) usarGpu;
    cparams.use_gpu = false;
    // n_threads default da lib é adequado; o VAD é leve frente ao STT.

    whisper_vad_context* raw =
        whisper_vad_init_from_file_with_params(caminhoModelo.c_str(), cparams);
    if (!raw) {
        qWarning() << "VadSileroWhisper: falha ao carregar modelo VAD"
                   << QString::fromStdString(caminhoModelo) << "→ fallback ProcessadorVAD (RMS)";
        return; // fallback
    }
    pimpl_->ctx.reset(raw);
    qInfo() << "VadSileroWhisper: modelo VAD Silero carregado (CPU — ggml-vulkan não roda o LSTM)";
}

VadSileroWhisper::~VadSileroWhisper() = default;

bool VadSileroWhisper::modeloCarregado() const {
    return pimpl_->ctx != nullptr;
}

bool VadSileroWhisper::detectarVoz(const std::vector<float>& amostras) {
    if (!pimpl_->ctx)
        return pimpl_->fallback.detectarVoz(amostras);
    // Para o adaptador, detectarVoz e temVozNoBloco têm a mesma semântica neural
    // (há fala no bloco?). O Silero fatia internamente; não há ganho em distinguir.
    return temVozNoBloco(amostras);
}

bool VadSileroWhisper::temVozNoBloco(const std::vector<float>& amostras) {
    // Sem modelo: degradação graciosa para o gate RMS fatiado do ID-311.
    if (!pimpl_->ctx)
        return pimpl_->fallback.temVozNoBloco(amostras);

    if (amostras.empty())
        return false;

    // whisper_vad_segments_from_samples roda detect_speech + agrupa em segmentos
    // segundo os params (silêncio/padding). Retorna nullptr em falha de inferência
    // → tratamos como "sem decisão" e caímos no fallback RMS (nunca crasha o gate).
    whisper_vad_segments* segsRaw = whisper_vad_segments_from_samples(
        pimpl_->ctx.get(), pimpl_->params, amostras.data(), static_cast<int>(amostras.size()));
    if (!segsRaw) {
        qWarning() << "VadSileroWhisper: inferência VAD retornou nullptr → fallback RMS no bloco";
        return pimpl_->fallback.temVozNoBloco(amostras);
    }
    VadSegmentsPtr segs(segsRaw); // RAII: whisper_vad_free_segments garantido

    const int n = whisper_vad_segments_n_segments(segs.get());

    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] VadSileroWhisper: amostras=" << amostras.size()
                          << "segmentos_fala=" << n << "=> retorno=" << (n >= 1);
    }

    return n >= 1;
}

bool VadSileroWhisper::temEnergiaDeFala(const std::vector<float>& amostras) {
    // R1.7: gate por-bloco SEMPRE por energia RMS, NUNCA pelo LSTM neural. O
    // whisper_vad não forma segmento sobre os ~70–100 ms de um bloco de captura
    // (medido: 0 segmentos sobre 100 ms vs 2 sobre 11 s do mesmo áudio) → usá-lo
    // como gate por-bloco trava o despacho do pipeline (houveFala nunca vira true).
    // O ProcessadorVAD interno (fallback) está sempre inicializado a 16 kHz e faz o
    // gate RMS fatiado do ID-311 — confiável já em ~100 ms. Reusamos esse detector
    // independentemente de o contexto neural ter carregado (sem duplicar o RMS aqui).
    return pimpl_->fallback.temVozNoBloco(amostras);
}

std::vector<SegmentoFala> VadSileroWhisper::segmentosFala(const std::vector<float>& amostras) {
    // Sem modelo: degradação graciosa para o fatiamento RMS do ProcessadorVAD.
    if (!pimpl_->ctx)
        return pimpl_->fallback.segmentosFala(amostras);

    if (amostras.empty())
        return {};

    whisper_vad_segments* segsRaw = whisper_vad_segments_from_samples(
        pimpl_->ctx.get(), pimpl_->params, amostras.data(), static_cast<int>(amostras.size()));
    if (!segsRaw) {
        qWarning()
            << "VadSileroWhisper: inferência VAD retornou nullptr → fallback RMS (segmentos)";
        return pimpl_->fallback.segmentosFala(amostras);
    }
    VadSegmentsPtr segs(segsRaw); // RAII: whisper_vad_free_segments garantido

    const int n = whisper_vad_segments_n_segments(segs.get());
    std::vector<SegmentoFala> out;
    out.reserve(static_cast<std::size_t>(std::max(0, n)));
    for (int i = 0; i < n; ++i) {
        // whisper_vad_segments_get_segment_t0/t1 retornam CENTISEGUNDOS (samples_to_cs
        // em whisper.cpp; o log da lib divide por 100 p/ exibir segundos). ms = cs*10.
        const float t0cs = whisper_vad_segments_get_segment_t0(segs.get(), i);
        const float t1cs = whisper_vad_segments_get_segment_t1(segs.get(), i);
        out.push_back(
            {static_cast<int64_t>(t0cs * 10.0f + 0.5f), static_cast<int64_t>(t1cs * 10.0f + 0.5f)});
    }

    if (debugAudioAtivo()) {
        qInfo().noquote() << "[DEBUG_AUDIO] VadSileroWhisper::segmentosFala: amostras="
                          << amostras.size() << "segmentos=" << out.size();
    }
    return out;
}

// ─── Fábrica de seleção (composition root) ───────────────────────────────────
std::unique_ptr<IProcessadorVAD>
criarVadParaPipeline(const std::string& caminhoModeloVad, bool usarGpu,
                     const std::function<bool(const std::string&)>& existeArquivo) {
    // Predicado default: existência real em disco. Injetável p/ teste (sem .bin).
    const auto existe = existeArquivo
                            ? existeArquivo
                            : std::function<bool(const std::string&)>([](const std::string& p) {
                                  return QFile::exists(QString::fromStdString(p));
                              });

    if (!caminhoModeloVad.empty() && existe(caminhoModeloVad)) {
        // Modelo presente: VadSileroWhisper (que ainda assim cai em fallback
        // interno se a carga neural falhar por arquivo corrompido).
        return std::make_unique<VadSileroWhisper>(caminhoModeloVad, usarGpu);
    }

    // Modelo ausente: ProcessadorVAD direto (RMS híbrido do ID-311), já inicializado.
    auto p = std::make_unique<ProcessadorVAD>();
    p->inicializar(audio::kSampleRate);
    return p;
}
