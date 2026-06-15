#pragma once

#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IWhisperPool.hpp"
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
     * @brief Margem de VRAM (MB) reservada para o overhead de inferência do whisper_full,
     *        ALÉM do tamanho do modelo. Derivada dos buffers de uma inferência large-v3:
     *        kv self (~84MB) + kv cross (~252MB) + compute buffers conv/encode/cross/decode
     *        (~360MB) + headroom de fragmentação do alocador Vulkan ≈ 1500MB.
     *        Para large-v3 (~3094MB) em 4GB: 3094 + 1500 = 4594 > 4096 → PrecisaCpu.
     */
    static constexpr int OVERHEAD_INFERENCIA_MB = 1500;

    /**
     * @brief Avalia se um modelo de tamanho `modelo_mb` roda na GPU com `vram_mb` de VRAM.
     *
     * Lógica PURA (sem GPU real) — consultável pela UI antes de gravar (ID-306).
     * Regra: exige `modelo_mb + OVERHEAD_INFERENCIA_MB <= vram_mb` para GpuOk.
     *  - vram_mb <= 0 (sem GPU detectada)         → NaoCabe (força CPU).
     *  - modelo_mb > vram_mb                       → NaoCabe.
     *  - modelo_mb + overhead > vram_mb            → PrecisaCpu.
     *  - caso contrário                            → GpuOk.
     */
    [[nodiscard]] static AjusteModelo avaliarModeloNaGpu(int modelo_mb, int vram_mb);

    MotorWhisper();
    // Construtor de injeção para testes: pool pré-criado, carregarModelo() valida path.
    explicit MotorWhisper(IWhisperPool* pool_injetado);
    ~MotorWhisper() override;

    /**
     * @brief Força criação do pool em CPU (use_gpu=false) na próxima carga de modelo.
     *
     * Usado pelo fallback automático de VRAM e pela UI (ID-306, "Usar na CPU").
     * Tem efeito apenas no construtor default (pool auto-criado); ignorado quando
     * um pool foi injetado. Aplicar ANTES de carregarModelo().
     */
    void forcarCpu(bool ativo);

    // IMotorTranscricao
    bool carregarModelo(const QString& caminho) override;
    bool modeloCarregado() const override;
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& frame,
                                                    const QString& idioma = "pt") override;
    void definirPromptInicial(const QString& prompt) override;
    QString backendAtivo() const override;

    // Métodos extras do adapter (não expostos pela interface)
    void descarregarModelo();
    std::optional<QString> transcreverArquivo(const QString& caminhoArquivo,
                                              const QString& idioma = "pt");
    std::vector<std::pair<int64_t, QString>> obterSegmentos() const;

private:
    struct Impl;
    std::unique_ptr<Impl> pimpl_;
};
