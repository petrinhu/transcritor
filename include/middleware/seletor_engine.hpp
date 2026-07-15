#pragma once

#include <QString>
#include <functional>

/**
 * @class SeletorEngine
 * @brief Escolhe o engine STT por VENDOR de GPU — lógica PURA, engine-aware (R1.4).
 *
 * Camada: Middleware. Lógica 100% pura (sem Qt widgets, sem Vulkan, sem QSettings,
 * sem o EngineRegistry concreto) → testável sem hardware/GPU real. Separada do
 * RecomendadorModelo de propósito (SRP): aquele recomenda o MODELO por VRAM; este
 * recomenda o ENGINE por vendor. São responsabilidades distintas.
 *
 * Política pós-ID-380 (decisão do líder, 2026-07-08 — supersede a política antiga
 * da reescrita sherpa-onnx): o whisper.cpp (beam search) é o default para TODO
 * vendor, incluindo NVIDIA. Motivo: a auditoria de diarização mono-mic mediu CER
 * 3x pior no decode do sherpa-onnx (0.81 vs 0.25) porque o decoder é GREEDY-ONLY
 * por design (issue #671 dos mantenedores — definitivo, não é bug a corrigir). O
 * ganho de RTF do caminho CUDA/sherpa não paga essa perda de qualidade.
 *   - NVIDIA  → "whisper" (era "whisper-sherpa" antes do ID-380).
 *   - AMD     → "whisper"        (whisper.cpp/Vulkan já cobre AMD).
 *   - Intel   → "whisper"        (whisper.cpp/Vulkan).
 *   - sem GPU → "whisper"        (whisper.cpp é leve em CPU).
 *   - outro   → "whisper".
 *
 * `kEngineSherpa` NÃO foi removido: continua registrado e pode ser escolhido via
 * override EXPLÍCITO do usuário (ver `selecionar()`) — por exemplo para quem
 * quiser experimentar o caminho CUDA sabendo do trade-off de qualidade. Ele
 * também segue em uso noutro caminho de código (diarização/embeddings CAM++ via
 * `MotorDiarizacaoSherpa`), que é INDEPENDENTE deste seletor de engine STT.
 *
 * C4 (auditoria, herdado): NUNCA recomendar um engine não-compilado/não-registrado
 * — ele transcreveria vazio em silêncio. Por isso `recomendarPorVendor`/`selecionar`
 * recebem um predicado de disponibilidade (`EngineDisponivel`); hoje ele não afeta
 * mais a recomendação por vendor (sempre "whisper", que é sempre registrado), mas
 * `selecionar()` ainda o usa para validar o override do usuário.
 *
 * Override do usuário: a recomendação por vendor é o DEFAULT. Uma escolha EXPLÍCITA
 * persistida (QSettings[ai/engine]) que aponte para um engine EXISTENTE é respeitada
 * (não sobrescrevemos decisão consciente); se for inadequada ao hardware, é marcada
 * para o chamador logar um aviso — mas NÃO é trocada. Override apontando para engine
 * inexistente é ignorado (cai na recomendação por vendor).
 */
class SeletorEngine {
public:
    /**
     * @brief Vendor de GPU normalizado (independe de string/driver).
     *
     * `Nenhum` = sem GPU (CPU). `Outro` = GPU real porém não-NVIDIA/AMD/Intel
     * (ex.: ARM/Qualcomm/fallback "GPU_0x...") — tratada como sem aceleração CUDA.
     */
    enum class Vendor { Nvidia, Amd, Intel, Nenhum, Outro };

    /// Predicado: "este engine existe e pode ser criado?" (espelha
    /// IEngineFactory::temEngine). Injetado para manter a lógica pura/testável.
    using EngineDisponivel = std::function<bool(const QString&)>;

    /// Resultado de selecionar(): a key escolhida + por que (para logging/UX).
    struct Resultado {
        QString engine;                  ///< key do engine a usar (sempre disponível).
        bool overrideRespeitado = false; ///< true se a escolha explícita do usuário foi mantida.
        bool overrideInadequado = false; ///< true se o override é válido mas ruim p/ o hardware.
    };

    /**
     * @brief Mapeia a string de vendor do DetectorGPU para o enum (pura).
     *
     * Case-insensitive. "" (DetectorGPU zera vendor_ em CPU) → Nenhum. "NVIDIA"/
     * "AMD"/"Intel" → o respectivo; qualquer outra string não-vazia → Outro.
     */
    [[nodiscard]] static Vendor mapearVendor(const QString& vendor);

    /**
     * @brief Engine recomendado para um vendor. Pós-ID-380: sempre "whisper".
     *
     * TODO vendor (incluindo NVIDIA) → "whisper" (beam search, whisper.cpp). O
     * sherpa-onnx deixou de ser recomendado por default (CER 3x pior, decoder
     * greedy-only sem beam search — issue #671 dos mantenedores, definitivo).
     * `vendor`/`disponivel` permanecem na assinatura por compat com `selecionar()`
     * e com os testes, mas não influenciam mais o resultado. Determinístico, sem
     * efeitos colaterais.
     *
     * @param vendor     vendor normalizado da GPU ativa (não influencia mais o resultado).
     * @param disponivel predicado de disponibilidade de engine (não influencia mais o resultado).
     * @return sempre a key de "whisper" (o engine default, sempre registrado).
     */
    [[nodiscard]] static QString recomendarPorVendor(Vendor vendor,
                                                     const EngineDisponivel& disponivel);

    /**
     * @brief Política completa: respeita override explícito; senão recomenda por vendor.
     *
     * @param overrideUsuario valor de QSettings[ai/engine] (vazio/"auto" = sem escolha).
     * @param vendor          vendor normalizado da GPU ativa.
     * @param disponivel      predicado de disponibilidade de engine (registry).
     * @return Resultado com a key efetiva e os flags de diagnóstico.
     */
    [[nodiscard]] static Resultado selecionar(const QString& overrideUsuario, Vendor vendor,
                                              const EngineDisponivel& disponivel);

    /// Sentinela: valor de override que significa "automático / recomendar".
    static constexpr const char* kEngineAuto = "auto";
    /// Engine default sempre presente (piso de fallback).
    static constexpr const char* kEngineWhisper = "whisper";
    /// Engine acelerado NVIDIA/CUDA (registrado só sob HAS_SHERPA_ONNX).
    static constexpr const char* kEngineSherpa = "whisper-sherpa";
};
