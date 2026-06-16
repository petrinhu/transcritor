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
 * Política da reescrita sherpa-onnx (decisão do líder):
 *   - NVIDIA  → "whisper-sherpa" (sherpa-onnx/CUDA, engine novo acelerado) — DESDE QUE
 *               compilado/registrado (HAS_SHERPA_ONNX). Senão degrada para "whisper".
 *   - AMD     → "whisper"        (whisper.cpp/Vulkan já cobre AMD).
 *   - Intel   → "whisper"        (whisper.cpp/Vulkan).
 *   - sem GPU → "whisper"        (whisper.cpp é leve em CPU; sherpa-CUDA não acelera).
 *   - outro   → "whisper"        (fail-safe: só a NVIDIA tem o caminho CUDA do sherpa).
 *
 * C4 (auditoria): NUNCA recomendar um engine não-compilado/não-registrado — ele
 * transcreveria vazio em silêncio. Por isso `recomendarPorVendor`/`selecionar`
 * recebem um predicado de disponibilidade (`EngineDisponivel`) e só devolvem keys
 * que ele aprova.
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
     * @brief Engine recomendado para um vendor, respeitando a disponibilidade.
     *
     * NVIDIA → "whisper-sherpa" SE `disponivel("whisper-sherpa")`; senão "whisper".
     * Demais vendors → "whisper". Determinístico, sem efeitos colaterais.
     *
     * @param vendor     vendor normalizado da GPU ativa.
     * @param disponivel predicado de disponibilidade de engine (registry).
     * @return a key recomendada (garantidamente uma que `disponivel` aprova, com
     *         "whisper" como piso — o engine default sempre registrado).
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
