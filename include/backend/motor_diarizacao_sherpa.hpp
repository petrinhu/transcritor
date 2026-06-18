#pragma once

#include "foundation/IDiarizadorLote.hpp"
#include "utils/settings_keys.hpp"
#include <QString>
#include <memory>
#include <vector>

/**
 * @file motor_diarizacao_sherpa.hpp
 * @brief Adapter: IDiarizadorLote via sherpa-onnx OfflineSpeakerDiarization.
 *
 * Camada: Backend (R2-T2). Implementa diarização em LOTE (pós-gravação, estilo
 * whisperX) usando sherpa_onnx::cxx::OfflineSpeakerDiarization:
 *   - segmentação:  pyannote/segmentation-3.0 ONNX (kSegmentacaoNome)
 *   - embedding:    CAM++ 192-dim ONNX (kEmbeddingNome)
 *   - clustering:   FastClustering (threshold = kThresholdClustering)
 *
 * Substitui o motor de diarização caseiro per-segmento (MotorDiarizacaoPyannoteCpp),
 * que over-segmentava — cada fala virava uma pessoa nova. Aqui o clustering é GLOBAL
 * sobre todo o áudio: separa vozes de forma consistente (provado pelo spike
 * 2026-06-16, que separou 2 vozes em 0,1,0,1 com os modelos reais desta máquina).
 *
 * ── Rotulagem pessoa_x por ORDEM DE PRIMEIRA APARIÇÃO (não-negociável) ────────
 * O `int speaker` cru do sherpa é um id de cluster ARBITRÁRIO (não respeita a
 * ordem temporal). diarizar() o re-mapeia: ordena os clusters por
 * min(start) e atribui "pessoa_0" ao que aparece mais cedo, "pessoa_1" ao próximo,
 * etc. Clustering não-supervisionado puro — SEM "MEDICO", o usuário renomeia depois.
 *
 * ── GPU (CUDA) + fallback CPU ─────────────────────────────────────────────────
 * provider="cuda" por padrão; o onnxruntime cai p/ CPU silenciosamente se o CUDA
 * falhar. Diarização em lote roda a ~5.3× tempo-real na CPU — aceitável para o
 * processamento pós-stop (espelha a política do MotorSherpaWhisper). definirCpu()
 * força provider="cpu" antes da 1ª diarização (testes / hardware sem GPU).
 *
 * ── Compilação ────────────────────────────────────────────────────────────────
 * Requer HAS_SHERPA_ONNX (via -DWITH_SHERPA_ONNX=ON). Sem a flag, é um stub:
 * diarizar() devolve vetor vazio e loga um aviso (mesmo padrão do MotorSherpaWhisper:
 * um engine não-compilado nunca "funciona em silêncio").
 *
 * ── LGPD ──────────────────────────────────────────────────────────────────────
 * PCM recebido como SecureVec; cópia plaintext interna (exigida pela API C do
 * sherpa, que pede const float* contíguo) é zerada (OPENSSL_cleanse) em TODOS os
 * caminhos de saída via RAII.
 */
class MotorDiarizacaoSherpa : public IDiarizadorLote {
public:
    MotorDiarizacaoSherpa();
    ~MotorDiarizacaoSherpa() override;

    MotorDiarizacaoSherpa(const MotorDiarizacaoSherpa&) = delete;
    MotorDiarizacaoSherpa& operator=(const MotorDiarizacaoSherpa&) = delete;
    MotorDiarizacaoSherpa(MotorDiarizacaoSherpa&&) = delete;
    MotorDiarizacaoSherpa& operator=(MotorDiarizacaoSherpa&&) = delete;

    // ─── IDiarizadorLote ──────────────────────────────────────────────────────
    [[nodiscard]] std::vector<SegmentoFalante> diarizar(const SecureVec<float>& pcm16k,
                                                        int sampleRate) const override;

    // ─── Contrato de layout dos modelos (FONTE ÚNICA DA VERDADE) ──────────────
    // Os 2 arquivos ONNX vivem no diretório de modelos do app (AppConfigLocation
    // + "/models"), com os MESMOS nomes que o catálogo (GerenciadorModelos) baixa e
    // que o MotorDiarizacaoPyannoteCpp já lê. Mantê-los como constantes públicas
    // permite que os testes e a Foundation concordem sobre os nomes (DRY).
    static constexpr const char* kEmbeddingNome = "diarizacao.onnx"; // CAM++ 192-dim
    static constexpr const char* kSegmentacaoNome = "pyannote-segmentation-3.0.onnx";

    /// Threshold do FastClustering (validado pelo spike: separa 2 vozes em 0/1).
    static constexpr float kThresholdClustering = 0.5f;

    // Nr de falantes default da consulta (medico + paciente). Configuravel em
    // QSettings[SK::kDiarizacaoNFalantes] (2 a 4: + acompanhantes). num_clusters fixo
    // torna a diarizacao DETERMINISTICA (anti over-cluster: auto deu 87 p/ 2 pessoas).
    // Alias para SK::kDiarizacaoNFalantesDefault -- fonte unica da verdade.
    static constexpr int kFalantesDefault = SK::kDiarizacaoNFalantesDefault;

    // Diarizacao em lote roda em CPU multi-thread: MEDIDO ~2x mais rapido que CUDA
    // para estes modelos pequenos (pyannote 6MB + CAM++ 28MB) E libera a VRAM (4GB)
    // para o whisper (sem contencao). Teto de 8 threads.
    static constexpr int kMaxThreadsDiarizacao = 8;

    // Filtros de duração mínima (segundos) — defaults OFICIAIS da sherpa-onnx
    // (offline-speaker-diarization.py: min_duration_on=0.3, min_duration_off=0.5).
    // Removem micro-segmentos espúrios (respiração, ruído curto) que inflam o
    // clustering em fala contínua/ruidosa (over-clustering, ID-330). Medição em 2
    // fixtures de 2 vozes confirmou: restaurá-los não altera a contagem correta
    // (2 falantes) e adiciona robustez. threshold MANTIDO em 0.5 — subir p/ >=0.8
    // funde 2 vozes em 1 (under-cluster), clinicamente pior.
    static constexpr float kMinDuracaoOn = 0.3f;
    static constexpr float kMinDuracaoOff = 0.5f;

    /**
     * @brief true se o binário foi compilado com sherpa-onnx (HAS_SHERPA_ONNX).
     *
     * Consulta de capacidade COMPILE-TIME: o composition root/UI não deve oferecer
     * a diarização em lote se ela não foi compilada — senão o resultado volta vazio
     * em silêncio (mesmo princípio do MotorSherpaWhisper::compiladoComSherpa).
     */
    [[nodiscard]] static constexpr bool compiladoComSherpa() {
#ifdef HAS_SHERPA_ONNX
        return true;
#else
        return false;
#endif
    }

    /**
     * @brief Diretório canônico dos modelos ONNX (AppConfigLocation + "/models").
     *
     * Mesmo diretório de MotorDiarizacaoPyannoteCpp/GerenciadorModelos. Estático e
     * sem I/O pesado — testável e usado por modelosPresentes().
     */
    [[nodiscard]] static QString diretorioModelos();

    /**
     * @brief true se os 2 modelos (embedding + segmentação) existem em disco.
     *
     * Só QFile::exists — sem carregar. Os testes usam isto para QSKIP gracioso
     * quando os modelos estão ausentes (CI headless). Disponível SEMPRE (independe
     * de HAS_SHERPA_ONNX).
     */
    [[nodiscard]] static bool modelosPresentes();

    /**
     * @brief Reservado para compatibilidade com testes/CI; atualmente sem efeito
     * sobre o provider da diarizacao em lote, pois ela SEMPRE roda em CPU
     * (kMaxThreadsDiarizacao threads) por decisao de performance medida:
     * CPU 8-threads bate CUDA 2x para estes modelos pequenos E libera a VRAM para
     * o whisper. O membro forcarCpu_ e este metodo sao mantidos para nao quebrar
     * call sites existentes.
     */
    void definirCpu(bool forcarCpu);

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
