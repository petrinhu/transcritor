#include "backend/motor_whisper.hpp"
#include "backend/whisper_context_pool.hpp"
#include "middleware/detector_gpu.hpp"
#include "whisper.h"
#include <QDebug>
#include <QFile>
#include <algorithm>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// ── Impl (pimpl) ─────────────────────────────────────────────────────────────

struct MotorWhisper::Impl {
    IWhisperPool* pool = nullptr;                  // non-owning
    std::unique_ptr<WhisperContextPool> ownedPool; // dono quando auto-criado
    whisper_full_params params_;                   // template; copiado por chamada
    std::string promptBuffer_;                     // template; copiado por chamada
    std::vector<std::pair<int64_t, QString>> segmentos;
    std::mutex segmentos_mutex;
    std::mutex config_mutex;
    QString backend = "CPU";
    bool forcarCpu_ = false; // fallback de VRAM / opção UI "Usar na CPU" (ID-305/306)

    // params_ na init list (useInitializationList): defaults de BEAM SEARCH do whisper.cpp;
    // os campos abaixo sobrescrevem pontos específicos do template.
    //
    // Sampling = BEAM SEARCH (paridade de qualidade com o Speech Note/FasterWhisper):
    // explora múltiplas hipóteses por passo em vez de fixar o token mais provável (greedy),
    // recuperando trechos onde o melhor token local não leva à melhor frase global. Custo:
    // ~beam_size× mais compute no decoder — aceitável no chunking atual e seguro (não muda
    // contrato nem layout). beam_size=5 espelha o default do FasterWhisper do dsnote.
    Impl() : params_(whisper_full_default_params(WHISPER_SAMPLING_BEAM_SEARCH)) {
        params_.print_progress = false;
        params_.print_special = false;
        params_.print_realtime = false;
        params_.print_timestamps = true;
        params_.translate = false;
        // no_context = true: NÃO condicionar no texto anterior. O comentário antigo
        // ("chunking atual de ~3s fixos") estava desatualizado — o chunking hoje é
        // VAD-driven até o teto (kTetoMs), não mais fixo em 3s. Mesmo assim mantemos
        // no_context=true por ora: condition_on_previous_text é fonte CONHECIDA de
        // hallucination loop (o modelo repete o tail do contexto anterior), e o
        // gabarito (dsnote) usa false. Virar para false é experimento MEDIDO do
        // ID-385/W23 — decisão do líder ID-380 pede trocar um parâmetro por vez para
        // poder atribuir causa a cada mudança; não fazemos os dois juntos aqui.
        params_.no_context = true;
        params_.single_segment = false;
        params_.max_tokens = 0;
        // audio_ctx = 1500 espelha o gabarito (dsnote/whisper_engine.cpp:658) — janela
        // de contexto do encoder em frames de 20ms (1500 = 30s, o teto nativo do
        // whisper.cpp). Antes ficava 0 (= usa o default interno do whisper.cpp, que
        // também é 0/full context — mas deixamos explícito para não depender do
        // default silencioso da lib).
        params_.audio_ctx = 1500;
        // suppress_blank / suppress_nst: paridade com o gabarito (dsnote :645-646,
        // que usa uma API mais antiga do whisper.cpp onde este 2º campo se chama
        // suppress_non_speech_tokens — mesma semântica). Suprime tokens de
        // silêncio/blank e tokens de "eventos" não-fala do vocabulário Whisper
        // (ex.: "[música]", "(risos)") — ruído comum em transcrição médica gravada
        // em ambiente de consultório.
        params_.suppress_blank = true;
        params_.suppress_nst = true;
        // n_threads explícito: paridade com o gabarito (dsnote :648-650). O teto de 4 JÁ
        // é o default interno de whisper_full_default_params() (confirmado na fonte
        // vendorizada, whisper.cpp:5919) — esta linha explicita esse mesmo teto (em vez
        // de depender do default silencioso da lib) e adiciona o FLOOR de 1, que o
        // default da lib NÃO tem: se hardware_concurrency()==0 (retorno legal quando a
        // implementação não detecta), min(4,0)==0 travaria o decode. Ver
        // MotorWhisper::calcularNThreads (política pura, testada isoladamente).
        params_.n_threads = MotorWhisper::calcularNThreads(std::thread::hardware_concurrency());

        // Beam search width (struct exata do whisper.cpp: params_.beam_search.beam_size).
        // best_of (struct greedy) mantido coerente para o caso de fallback de temperatura
        // interno do whisper.cpp, que pode recair em amostragem.
        params_.beam_search.beam_size = 5;
        params_.greedy.best_of = 5;

        DetectorGPU detector;
        backend = detector.getNomeBackend();
    }
};

// ── Construtores ──────────────────────────────────────────────────────────────

MotorWhisper::MotorWhisper() : pimpl_(std::make_unique<Impl>()) {}

MotorWhisper::MotorWhisper(IWhisperPool* pool_injetado) : pimpl_(std::make_unique<Impl>()) {
    pimpl_->pool = pool_injetado;
}

MotorWhisper::~MotorWhisper() = default;

// ── resolverIdioma (pura) ─────────────────────────────────────────────────────
// pt-BR é o default fixo do produto. Auto-detect ("" / "auto" / nullptr) erra em
// trechos curtos de ~3s — força "pt". Idioma explícito (ex.: "en") é respeitado.
QString MotorWhisper::resolverIdioma(const QString& idioma) {
    const QString t = idioma.trimmed();
    if (t.isEmpty() || t.compare("auto", Qt::CaseInsensitive) == 0)
        return QStringLiteral("pt");
    return t;
}

// ── calcularNThreads (pura) ───────────────────────────────────────────────────
// Teto de 4 (paridade com o gabarito/default da lib) + floor de 1 (proteção contra
// hardware_concurrency()==0). Ver comentário em Impl::Impl() para o racional completo.
int MotorWhisper::calcularNThreads(unsigned hardwareConcurrency) {
    return static_cast<int>(std::min(4u, std::max(1u, hardwareConcurrency)));
}

// ── configDecodificacao (snapshot read-only para teste/diagnóstico) ───────────
MotorWhisper::ConfigDecodificacao MotorWhisper::configDecodificacao() const {
    std::lock_guard lock(pimpl_->config_mutex);
    ConfigDecodificacao c;
    c.usaBeamSearch = (pimpl_->params_.strategy == WHISPER_SAMPLING_BEAM_SEARCH);
    c.beamSize = pimpl_->params_.beam_search.beam_size;
    c.bestOf = pimpl_->params_.greedy.best_of;
    c.noContext = pimpl_->params_.no_context;
    c.suppressBlank = pimpl_->params_.suppress_blank;
    c.suppressNonSpeech = pimpl_->params_.suppress_nst;
    c.audioCtx = pimpl_->params_.audio_ctx;
    c.nThreads = pimpl_->params_.n_threads;
    return c;
}

// ── avaliarModeloNaGpu (consulta da UI — ID-306) ──────────────────────────────

MotorWhisper::AjusteModelo MotorWhisper::avaliarModeloNaGpu(int modelo_mb, int vram_mb,
                                                            const PerfilEngine& perfil) {
    // Sem GPU detectada (ou VRAM desconhecida) → CPU obrigatório.
    if (vram_mb <= 0 || modelo_mb <= 0)
        return AjusteModelo::NaoCabe;
    // Nem o modelo sozinho cabe na VRAM.
    if (modelo_mb > vram_mb)
        return AjusteModelo::NaoCabe;
    // Modelo cabe, mas o overhead PROPORCIONAL de inferência (kv-cache + compute,
    // escala com o tamanho) estouraria → CPU (ID-313). tiny deixa de carregar a
    // penalidade de large que o overhead fixo impunha.
    if (perfil.vramNecessariaMb(modelo_mb) > vram_mb)
        return AjusteModelo::PrecisaCpu;
    return AjusteModelo::GpuOk;
}

MotorWhisper::AjusteModelo MotorWhisper::avaliarModeloNaGpu(int modelo_mb, int vram_mb) {
    return avaliarModeloNaGpu(modelo_mb, vram_mb, PerfilEngine::whisperPadrao());
}

// ── forcarCpu / definirPreferenciaDispositivo ─────────────────────────────────

void MotorWhisper::forcarCpu(bool ativo) {
    pimpl_->forcarCpu_ = ativo;
}

// ID-361: override da porta polimórfica — Foundation chama via IMotorTranscricao.
void MotorWhisper::definirPreferenciaDispositivo(bool ativo) {
    forcarCpu(ativo);
}

// ── carregarModelo ────────────────────────────────────────────────────────────

bool MotorWhisper::carregarModelo(const QString& caminhoModelo) {
    if (caminhoModelo.isEmpty() || !QFile::exists(caminhoModelo)) {
        qCritical() << "MotorWhisper: Caminho do modelo inválido:" << caminhoModelo;
        return false;
    }

    // Construtor de injeção: pool pré-criado externamente; path validado acima mas não
    // vinculado ao pool (pool foi construído com seu próprio path). Retorna saúde do pool.
    if (pimpl_->pool)
        return pimpl_->pool->saudavel();

    // Construtor default: cria o pool agora com base na VRAM disponível
    descarregarModelo();

    DetectorGPU detector;
    const int vram_mb = static_cast<int>(detector.getVramDisponivel());
    const int modelo_mb = static_cast<int>(QFile(caminhoModelo).size() / (1024 * 1024));

    // ── Decisão GPU vs CPU (fix ID-305 / overhead proporcional ID-313) ────────
    // O crash original na RTX 3050 (4GB) com large-v3 (~3GB) foi OOM de VRAM: o
    // modelo cabia, mas a kv-cache da inferência não. Exigimos margem para o overhead
    // de inferência PROPORCIONAL ao modelo (PerfilEngine::vramNecessariaMb, ID-313).
    // Se não couber → CPU (lento, mas funciona) em vez de estourar a VRAM e crashar.
    bool usarCpu = pimpl_->forcarCpu_;
    if (!usarCpu) {
        const PerfilEngine perfil = PerfilEngine::whisperPadrao();
        const AjusteModelo ajuste = avaliarModeloNaGpu(modelo_mb, vram_mb, perfil);
        if (ajuste != AjusteModelo::GpuOk) {
            usarCpu = true;
            qWarning() << "MotorWhisper: modelo" << modelo_mb << "MB + overhead"
                       << (perfil.vramNecessariaMb(modelo_mb) - modelo_mb) << "MB não cabem em"
                       << vram_mb << "MB de VRAM — usando CPU (fallback ID-305/313)";
        }
    }

    pimpl_->ownedPool = std::make_unique<WhisperContextPool>(caminhoModelo.toStdString(), vram_mb,
                                                             modelo_mb, /*forcar_cpu=*/usarCpu);
    pimpl_->pool = pimpl_->ownedPool.get();

    // Backend reportado reflete a decisão real (CPU no fallback, mesmo com GPU presente).
    if (usarCpu)
        pimpl_->backend = "CPU (Processamento por Software)";

    const bool ok = pimpl_->pool->saudavel();
    if (ok)
        qDebug() << "MotorWhisper: Pool criado —" << pimpl_->pool->capacidade()
                 << "slots. Backend:" << backendAtivo();
    else
        qCritical() << "MotorWhisper: Falha ao criar pool de contextos Whisper";
    return ok;
}

// ── descarregarModelo ─────────────────────────────────────────────────────────

void MotorWhisper::descarregarModelo() {
    pimpl_->pool = nullptr;
    pimpl_->ownedPool.reset(); // WhisperContextPool::~dtor faz whisper_free por slot
    std::lock_guard lock(pimpl_->segmentos_mutex);
    pimpl_->segmentos.clear();
}

// ── modeloCarregado ───────────────────────────────────────────────────────────

bool MotorWhisper::modeloCarregado() const {
    return pimpl_->pool && pimpl_->pool->saudavel();
}

// ── transcrever ───────────────────────────────────────────────────────────────

std::optional<MotorWhisper::ResultadoTranscricao> MotorWhisper::transcrever(IAudioFrame&& frame,
                                                                            const QString& idioma) {
    // ID-13 (ADR-0004): a transcrição é dona temporária do quadro; ao retornar, o
    // pcm (SecureVec) é zerado por RAII. Lemos as amostras direto do SecureVec.
    const auto& amostras = frame.pcm;

    if (!modeloCarregado()) {
        qWarning() << "MotorWhisper: transcrever chamado sem modelo carregado";
        return std::nullopt;
    }

    // Adquire slot do pool — bloqueante até timeout_ms
    auto guard = pimpl_->pool->acquire(/*timeout_ms=*/100);
    if (!guard) {
        qWarning() << "MotorWhisper: timeout ao adquirir slot do pool";
        return std::nullopt;
    }

    // Retorno rápido para áudio vazio (guard liberado pelo destrutor ao retornar)
    if (amostras.empty())
        return ResultadoTranscricao{"", 1.0f};

    auto* ctx = static_cast<whisper_context*>(guard->ctxRaw());

    // Cópias locais — thread-safe: cada chamada tem sua própria stack.
    // Idioma resolvido aqui: pt-BR default fixo (auto-detect erra em chunks de ~3s).
    std::string localIdioma = resolverIdioma(idioma).toStdString();
    std::string localPrompt;
    whisper_full_params localParams{};
    {
        std::lock_guard lock(pimpl_->config_mutex);
        localPrompt = pimpl_->promptBuffer_;
        localParams = pimpl_->params_;
    }
    localParams.language = localIdioma.c_str();
    localParams.initial_prompt = localPrompt.empty() ? nullptr : localPrompt.c_str();

    if (whisper_full(ctx, localParams, amostras.data(), static_cast<int>(amostras.size())) != 0) {
        guard->marcarDoente();
        qCritical() << "MotorWhisper: Falha na inferência whisper_full";
        return std::nullopt;
    }

    // Coleta resultados do contexto local ao slot.
    // ID-59: a confiança é a MÉDIA das probabilidades de TODOS os tokens não-especiais
    // de toda a transcrição (acumulação global, não média-de-médias por segmento — esta
    // última enviesa segmentos curtos). Probabilidade do token j no segmento i via
    // whisper_full_get_token_p (esta versão do whisper.cpp não expõe ...token_prob).
    // Tokens especiais (timestamp/SOT/EOT/idioma) têm id < 0 ou id > 50256 nos modelos
    // multilíngues (vocab base = índices 0..50256) e são excluídos para não diluir a média.
    constexpr int TOKEN_ESPECIAL_MAX = 50256; // último token "normal" do vocabulário Whisper

    std::vector<std::pair<int64_t, QString>> segmentosLocais;
    QString textoCompleto;
    float somaProbabilidade = 0.0f;
    int totalTokensValidos = 0;

    const int n_segmentos = whisper_full_n_segments(ctx);
    for (int i = 0; i < n_segmentos; ++i) {
        const char* texto = whisper_full_get_segment_text(ctx, i);

        const int n_tokens = whisper_full_n_tokens(ctx, i);
        for (int j = 0; j < n_tokens; ++j) {
            const whisper_token id = whisper_full_get_token_id(ctx, i, j);
            if (id < 0 || id > TOKEN_ESPECIAL_MAX) // pula tokens especiais
                continue;
            somaProbabilidade += whisper_full_get_token_p(ctx, i, j);
            ++totalTokensValidos;
        }

        const int64_t t0 = whisper_full_get_segment_t0(ctx, i) * 10;
        QString seg = QString::fromUtf8(texto).trimmed();
        segmentosLocais.emplace_back(t0, seg);

        if (!seg.isEmpty()) {
            if (!textoCompleto.isEmpty())
                textoCompleto += " ";
            textoCompleto += seg;
        }
    }

    // Sem nenhum token válido → fallback neutro 0.5 (nem confiante, nem descartável).
    const float confiancaMedia = (totalTokensValidos > 0)
                                     ? (somaProbabilidade / static_cast<float>(totalTokensValidos))
                                     : 0.5f;

    {
        std::lock_guard lock(pimpl_->segmentos_mutex);
        pimpl_->segmentos = std::move(segmentosLocais);
    }

    return ResultadoTranscricao{textoCompleto, confiancaMedia};
}

// ── obterSegmentos ────────────────────────────────────────────────────────────

std::vector<std::pair<int64_t, QString>> MotorWhisper::obterSegmentos() const {
    std::lock_guard lock(pimpl_->segmentos_mutex);
    return pimpl_->segmentos;
}

// ── backendAtivo ──────────────────────────────────────────────────────────────

QString MotorWhisper::backendAtivo() const {
    return pimpl_->backend;
}

// ── definirPromptInicial ──────────────────────────────────────────────────────

void MotorWhisper::definirPromptInicial(const QString& prompt) {
    std::lock_guard lock(pimpl_->config_mutex);
    if (prompt.isEmpty())
        pimpl_->promptBuffer_.clear();
    else
        pimpl_->promptBuffer_ = prompt.toStdString();
    qDebug() << "MotorWhisper: Prompt inicial configurado.";
}
