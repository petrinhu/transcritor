#ifndef DETECTOR_GPU_HPP
#define DETECTOR_GPU_HPP

#include <QString>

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

#endif // DETECTOR_GPU_HPP
