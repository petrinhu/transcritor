#pragma once

#include <QString>
#include <cstdint>

#if defined(HAS_VULKAN)
#include <vulkan/vulkan.h>
#else
// Opaque handle se Vulkan não disponível
using VkPhysicalDevice = void*;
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
    [[nodiscard]] static bool ehDispositivoSoftware(uint32_t vendorID,
                                                    int deviceType,
                                                    const QString& deviceName);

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
    qint64 detectarVramVulkan(const VkPhysicalDevice& dev) const;

    Backend backend_ = Backend::CPU;
    QString vendor_;        // "NVIDIA" | "AMD" | "Intel" | ""
    QString nome_gpu_;      // Nome completo do dispositivo Vulkan selecionado
    qint64 vram_disponivel_ = 0; // MB (0 se sem GPU)
};
