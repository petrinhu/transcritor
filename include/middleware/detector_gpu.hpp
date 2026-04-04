#ifndef DETECTOR_GPU_HPP
#define DETECTOR_GPU_HPP

#include <QString>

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

private:
    void detectar();

    Backend backend_ = Backend::CPU;
    QString vendor_;   // "NVIDIA" | "AMD" | "Intel" | ""
    QString nome_gpu_; // Nome completo do dispositivo Vulkan selecionado
};

#endif // DETECTOR_GPU_HPP
