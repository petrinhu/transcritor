#pragma once

#include <QString>
#include <cstdint>

#if defined(HAS_VULKAN)
#include <vulkan/vulkan.h>
#else
// Opaque handles se Vulkan não disponível
using VkPhysicalDevice = void*;
using VkInstance = void*;
#endif

/**
 * @class DetectorGPU
 * @brief Detecta GPU disponível e backend de aceleração
 *
 * Camada: Middleware
 * Responsabilidade: CUDA / Vulkan / CPU auto-detect com identificação de vendor
 *                   (NVIDIA/AMD/Intel) e preferência por GPU discreta.
 */
class DetectorGPU {
public:
    enum class Backend { CPU, CUDA, Vulkan };

    DetectorGPU();
    ~DetectorGPU() = default;

    /**
     * @brief Classifica um dispositivo Vulkan como rasterizador por SOFTWARE.
     *
     * Lógica pura (sem Vulkan real) — testável dado props já lidos. Um
     * dispositivo de software (Mesa llvmpipe/lavapipe) NÃO é uma GPU: rodar
     * inferência nele é mais lento que CPU. Classificado como NÃO-GPU para
     * forçar fallback CPU.
     *
     * @param vendorID    VkPhysicalDeviceProperties::vendorID (0x10005 = Mesa).
     * @param deviceType  VkPhysicalDeviceType numérico (1 = CPU em Vulkan).
     * @param deviceName  VkPhysicalDeviceProperties::deviceName.
     * @return true se for rasterizador por software (→ fallback CPU).
     */
    [[nodiscard]] static bool ehDispositivoSoftware(uint32_t vendorID, int deviceType,
                                                    const QString& deviceName);

    /**
     * @brief Calcula a VRAM LIVRE (MB) a partir de budget/usage do heap + headroom.
     *
     * Lógica PURA (sem Vulkan real) — testável dado bytes já lidos. Centraliza a
     * regra de segurança do fix ID-307:
     *
     *  - Caminho preferido (extensão VK_EXT_memory_budget disponível): a VRAM livre
     *    é `budget - usage`. Aplica-se ainda HEADROOM_VRAM_MB como margem de segurança
     *    (a VRAM livre flutua com o compositor entre a medição e o whisper_init).
     *  - Fallback (extensão ausente, `budgetBytes == 0`): usa
     *    `totalBytes * FRACAO_FALLBACK` (conservador, NÃO a total cheia) — nunca
     *    superestima a livre.
     *
     * @param budgetBytes  heapBudget do heap DEVICE_LOCAL (0 = sem extensão → fallback).
     * @param usageBytes   heapUsage do heap DEVICE_LOCAL (ignorado no fallback).
     * @param totalBytes   heap.size (total do heap) — base do fallback.
     * @return VRAM livre estimada em MB, já com headroom/fração aplicados (nunca < 0).
     */
    [[nodiscard]] static qint64 calcularVramLivreMb(quint64 budgetBytes, quint64 usageBytes,
                                                    quint64 totalBytes);

    /**
     * @brief Margem de segurança (MB) subtraída da VRAM livre medida via budget.
     *
     * A VRAM livre flutua com o compositor (KDE/Plasma realoca VRAM entre a medição
     * e o `whisper_init`). Reservar essa margem absorve a variação e evita o OOM do
     * ggml_vulkan (que crasha internamente, sem retornar nullptr graciosamente).
     */
    static constexpr qint64 HEADROOM_VRAM_MB = 512;

    /**
     * @brief Fração do heap total usada como estimativa de livre quando a extensão
     *        VK_EXT_memory_budget NÃO está disponível (fallback conservador).
     */
    static constexpr double FRACAO_FALLBACK = 0.65;

    [[nodiscard]] Backend getBackend() const { return backend_; }
    [[nodiscard]] QString getNomeBackend() const;
    [[nodiscard]] bool temSuporteGpu() const { return backend_ != Backend::CPU; }

    // Detecção forçada (útil para config e testes)
    void forcarBackend(Backend b);

    // VRAM e RAM disponível (MB; 0 se sem GPU)
    [[nodiscard]] qint64 getVramDisponivel() const { return vram_disponivel_; }
    [[nodiscard]] qint64 getRamDisponivel() const;

private:
    void detectar();
    qint64 detectarVramVulkan(const VkPhysicalDevice& dev, VkInstance instance) const;

    Backend backend_ = Backend::CPU;
    QString vendor_;             // "NVIDIA" | "AMD" | "Intel" | ""
    QString nome_gpu_;           // Nome completo do dispositivo Vulkan selecionado
    qint64 vram_disponivel_ = 0; // MB (0 se sem GPU)
};
