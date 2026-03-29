#ifndef DETECTOR_GPU_HPP
#define DETECTOR_GPU_HPP

#include <QString>

/**
 * @class DetectorGPU
 * @brief Detecta GPU disponível e backend de aceleração
 * 
 * Camada: Middleware
 * Responsabilidade: CUDA / Vulkan / CPU auto-detect
 */
class DetectorGPU {
public:
    enum class Backend { CPU, CUDA, Vulkan };
    
    DetectorGPU();
    ~DetectorGPU() = default;
    
    [[nodiscard]] Backend getBackend() const { return backend_; }
    [[nodiscard]] QString getNomeBackend() const;
    [[nodiscard]] bool temSuporteGpu() const { return backend_ != Backend::CPU; }
    
    // Detecção forçada (útil para config)
    void forcarBackend(Backend b);

private:
    void detectar();
    Backend backend_;
};

#endif // DETECTOR_GPU_HPP
