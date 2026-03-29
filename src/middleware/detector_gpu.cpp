#include "middleware/detector_gpu.hpp"
#include <QDebug>

DetectorGPU::DetectorGPU() : backend_(Backend::CPU) {
    detectar();
}

void DetectorGPU::detectar() {
    // Detecção baseada nas macros definidas no CMakeLists.txt
    // HAS_CUDA e HAS_VULKAN são definidos via find_package no CMake
    
#if defined(HAS_CUDA)
    backend_ = Backend::CUDA;
    qDebug() << "DetectorGPU: Aceleração NVIDIA CUDA detectada.";
#elif defined(HAS_VULKAN)
    backend_ = Backend::Vulkan;
    qDebug() << "DetectorGPU: Aceleração Vulkan (AMD/Universal) detectada.";
#else
    backend_ = Backend::CPU;
    qDebug() << "DetectorGPU: Nenhuma aceleração por hardware detectada. Usando CPU.";
#endif
}

QString DetectorGPU::getNomeBackend() const {
    switch (backend_) {
        case Backend::CUDA:   return "NVIDIA CUDA";
        case Backend::Vulkan: return "Vulkan (AMD/Universal)";
        case Backend::CPU:    return "Processamento por CPU";
    }
    return "Desconhecido";
}

void DetectorGPU::forcarBackend(Backend b) {
    backend_ = b;
    qDebug() << "DetectorGPU: Backend forçado para" << getNomeBackend();
}
