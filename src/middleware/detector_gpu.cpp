#include "middleware/detector_gpu.hpp"
#include <QDebug>

DetectorGPU::DetectorGPU() : backend_(Backend::CPU) {
    detectar();
}

void DetectorGPU::detectar() {
    // TODO: Implementar detecção real
    // 1. Verificar CUDA via nvidia-smi ou /proc/driver/nvidia
    // 2. Verificar Vulkan via vulkaninfo
    // 3. Fallback CPU
    
#if defined(HAS_CUDA)
    backend_ = Backend::CUDA;
    qDebug() << "DetectorGPU: CUDA detectado";
#elif defined(HAS_VULKAN)
    backend_ = Backend::Vulkan;
    qDebug() << "DetectorGPU: Vulkan detectado";
#else
    backend_ = Backend::CPU;
    qDebug() << "DetectorGPU: CPU (sem GPU)";
#endif
}

QString DetectorGPU::getNomeBackend() const {
    switch (backend_) {
        case Backend::CUDA:  return "NVIDIA CUDA";
        case Backend::Vulkan: return "AMD Vulkan (ROCm)";
        case Backend::CPU:   return "CPU";
    }
    return "Desconhecido";
}

void DetectorGPU::forcarBackend(Backend b) {
    backend_ = b;
    qDebug() << "DetectorGPU: Backend forçado para" << getNomeBackend();
}
