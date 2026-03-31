#include "middleware/detector_gpu.hpp"
#include <QDebug>

#if defined(HAS_VULKAN)
#include <vulkan/vulkan.h>
#endif

#if defined(HAS_CUDA)
// Nota: Para detecção dinâmica real de CUDA sem travar o app se o driver faltar,
// poderíamos usar dlopen na libcuda.so. Por agora, usamos a macro HAS_CUDA.
#endif

DetectorGPU::DetectorGPU() : backend_(Backend::CPU) {
    detectar();
}

void DetectorGPU::detectar() {
    qDebug() << "DetectorGPU: Iniciando detecção de hardware...";

    // 1. Tentar CUDA (NVIDIA)
#if defined(HAS_CUDA)
    // Se compilado com CUDA, assumimos que o usuário tem o toolkit.
    // Em produção, aqui verificaríamos a presença da libcuda.so
    backend_ = Backend::CUDA;
    qDebug() << "DetectorGPU: Backend NVIDIA CUDA selecionado (via Macro).";
    return;
#endif

    // 2. Tentar Vulkan (AMD/Intel/NVIDIA) - Detecção em Runtime
#if defined(HAS_VULKAN)
    VkInstance instance;
    VkInstanceCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;

    if (vkCreateInstance(&createInfo, nullptr, &instance) == VK_SUCCESS) {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
        
        if (deviceCount > 0) {
            backend_ = Backend::Vulkan;
            qDebug() << "DetectorGPU: Vulkan detectado com" << deviceCount << "dispositivo(s) físico(s).";
        }
        vkDestroyInstance(instance, nullptr);
        
        if (backend_ == Backend::Vulkan) return;
    } else {
        qDebug() << "DetectorGPU: Falha ao inicializar instância Vulkan. Driver pode estar ausente.";
    }
#endif

    // 3. Fallback: CPU
    backend_ = Backend::CPU;
    qDebug() << "DetectorGPU: Usando processamento por CPU (Fallback).";
}

QString DetectorGPU::getNomeBackend() const {
    switch (backend_) {
        case Backend::CUDA:   return "NVIDIA CUDA (Alta Performance)";
        case Backend::Vulkan: return "Vulkan (Aceleração Universal)";
        case Backend::CPU:    return "Processamento por CPU (Lento)";
    }
    return "Desconhecido";
}

void DetectorGPU::forcarBackend(Backend b) {
    backend_ = b;
    qDebug() << "DetectorGPU: Backend alterado manualmente para" << getNomeBackend();
}
