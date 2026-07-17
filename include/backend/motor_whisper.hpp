#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IWhisperPool.hpp"
#include "middleware/perfil_engine.hpp"
#include <QString>
#include <memory>
#include <optional>
#include <vector>

/**
 * @brief Adapter: implementação concreta de IMotorTranscricao via whisper.cpp
 *
 * Camada: Backend
 * Responsabilidade única: inferência STT usando whisper.cpp
 * Depende de: IMotorTranscricao (port definido em Foundation)
 */
class MotorWhisper : public IMotorTranscricao {
public:
    /**
     * @brief Resultado da avaliação "este modelo cabe na GPU?".
     *
     * Contrato consultado pela UI (ID-306) ANTES de gravar:
     *  - GpuOk     : modelo + overhead de inferência cabem na VRAM → roda na GPU.
     *  - PrecisaCpu: modelo cabe na VRAM mas o overhead de inferência (kv-cache +
     *                compute buffers) estouraria → roda na CPU (lento, mas seguro).
     *  - NaoCabe   : nem o modelo sozinho cabe na VRAM → CPU obrigatório.
     */
    enum class AjusteModelo { GpuOk, PrecisaCpu, NaoCabe };

    /**
     * @brief [DEPRECADO ID-313] Overhead de inferência FIXO (MB).
     *
     * Substituído pelo overhead PROPORCIONAL ao modelo (PerfilEngine::vramNecessariaMb):
     * o valor fixo penalizava tiny/base (precisam ~378MB) e era cego ao engine. Mantido
     * apenas como custo-por-slot conservador no WhisperContextPool (capacidade de pool),
     * onde o número fixo ainda é uma cota segura por contexto. NÃO usar em decisões novas
     * de GPU-vs-CPU — usar PerfilEngine.
     */
    [[deprecated(
        "ID-313: use PerfilEngine::vramNecessariaMb (overhead proporcional)")]] static constexpr int
        OVERHEAD_INFERENCIA_MB = 1500;

    /**
     * @brief Avalia se um modelo de `modelo_mb` roda na GPU com `vram_mb` de VRAM.
     *
     * Lógica PURA (sem GPU real) — consultável pela UI antes de gravar (ID-306).
     * Overhead PROPORCIONAL ao modelo via `PerfilEngine` (ID-313): exige
     * `perfil.vramNecessariaMb(modelo_mb) <= vram_mb` para GpuOk.
     *  - vram_mb <= 0 (sem GPU detectada) ou modelo_mb <= 0 → NaoCabe (força CPU).
     *  - modelo_mb > vram_mb                                 → NaoCabe.
     *  - vramNecessaria(modelo) > vram_mb                    → PrecisaCpu.
     *  - caso contrário                                      → GpuOk.
     *
     * O overload sem perfil usa `PerfilEngine::whisperPadrao()` (engine ativo hoje).
     */
    [[nodiscard]] static AjusteModelo avaliarModeloNaGpu(int modelo_mb, int vram_mb,
                                                         const PerfilEngine& perfil);
    [[nodiscard]] static AjusteModelo avaliarModeloNaGpu(int modelo_mb, int vram_mb);

    /**
     * @brief Snapshot read-only da configuração de decodificação do whisper.cpp.
     *
     * Exposto para teste (`tdd_*`): os params reais do whisper_full_params não são
     * inspecionáveis sem rodar inferência (precisa de modelo). Este getter projeta os
     * pontos que controlam QUALIDADE (sampling/beam) sem carregar modelo.
     *
     * Campos:
     *  - usaBeamSearch    : true se a estratégia é WHISPER_SAMPLING_BEAM_SEARCH.
     *  - beamSize         : beam_search.beam_size (válido só quando usaBeamSearch).
     *  - bestOf           : greedy.best_of (mantido para fallback/diagnóstico).
     *  - noContext        : params_.no_context (true = anti-hallucination loop; ID-380).
     *  - suppressBlank    : params_.suppress_blank (paridade com o gabarito dsnote).
     *  - suppressNonSpeech: params_.suppress_nst (remove "[música]" etc.; o gabarito
     *                       dsnote usa uma API mais antiga do whisper.cpp onde este
     *                       campo se chama suppress_non_speech_tokens — mesma semântica).
     *  - audioCtx         : params_.audio_ctx (janela de contexto do encoder, em frames).
     *  - nThreads         : params_.n_threads (threads de decode, teto de 4 — ID-380).
     */
    struct ConfigDecodificacao {
        bool usaBeamSearch = false;
        int beamSize = 0;
        int bestOf = 0;
        bool noContext = true;
        bool suppressBlank = false;
        bool suppressNonSpeech = false;
        int audioCtx = 0;
        int nThreads = 0;
    };

    /**
     * @brief Resolve o idioma efetivo passado ao whisper.cpp (pura, testável).
     *
     * Regra: pt-BR é o default fixo do produto (transcrição médica PT-BR). O auto-detect
     * do Whisper (`""`/`"auto"`/nullptr) erra em trechos curtos (~3s do chunking atual),
     * então qualquer entrada vazia/ "auto" resolve para "pt". Idioma explícito é respeitado.
     *
     *  - ""      → "pt"
     *  - "auto"  → "pt"
     *  - "en"    → "en" (respeita escolha explícita)
     */
    [[nodiscard]] static QString resolverIdioma(const QString& idioma);

    /**
     * @brief Política pura de `n_threads` do whisper.cpp (ID-380).
     *
     * `whisper_full_default_params()` já aplica `min(4, hardware_concurrency())` como
     * default da lib — esta função explicita esse teto e adiciona o FLOOR de 1: quando
     * `hardwareConcurrency == 0` (retorno legal de `std::thread::hardware_concurrency()`
     * quando a implementação não consegue detectar), a lib usaria 0 threads, o que trava
     * o decode. `std::max(1u, ...)` garante ao menos 1 thread nesse caso degenerado.
     *
     * Extraída como função estática pura (sem GPU/hardware real) para ser testável de
     * forma determinística, independente do `hardware_concurrency()` da máquina que
     * roda os testes.
     */
    [[nodiscard]] static int calcularNThreads(unsigned hardwareConcurrency);

    MotorWhisper();
    // Construtor de injeção para testes: pool pré-criado, carregarModelo() valida path.
    explicit MotorWhisper(IWhisperPool* pool_injetado);
    ~MotorWhisper() override;

    /** Snapshot da config de decodificação (sampling/beam) — para teste/diagnóstico. */
    [[nodiscard]] ConfigDecodificacao configDecodificacao() const;

    /**
     * @brief Força criação do pool em CPU (use_gpu=false) na próxima carga de modelo.
     *
     * Usado pelo fallback automático de VRAM e pela UI (ID-306, "Usar na CPU").
     * Tem efeito apenas no construtor default (pool auto-criado); ignorado quando
     * um pool foi injetado. Aplicar ANTES de carregarModelo().
     */
    void forcarCpu(bool ativo);

    // IMotorTranscricao — override de definirPreferenciaDispositivo (ID-361):
    // delega a forcarCpu para manter o comportamento existente quando Foundation
    // chama a porta polimórfica em vez do cast direto.
    void definirPreferenciaDispositivo(bool forcarCpu) override;

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    // Métodos extras do adapter (não expostos pela interface)
    // IMotorTranscricao: descarregarModelo() virou membro não-puro da porta (W-M2 T9)
    // — override explícito para casar exatamente a assinatura (void, sem args, não-const).
    void descarregarModelo() override;
    std::optional<QString> transcreverArquivo(const QString& caminhoArquivo,
                                              const QString& idioma = "pt");
    std::vector<std::pair<int64_t, QString>> obterSegmentos() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
