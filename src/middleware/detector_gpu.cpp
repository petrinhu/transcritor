#include "middleware/detector_gpu.hpp"
#include <QDebug>
#include <vector>
#include <cstring>
#include <sys/sysinfo.h>

#if defined(HAS_VULKAN)
#include <vulkan/vulkan.h>
#endif

DetectorGPU::DetectorGPU() {
    detectar();
}

bool DetectorGPU::ehDispositivoSoftware(uint32_t vendorID,
                                        int deviceType,
                                        const QString& deviceName) {
    // VK_PHYSICAL_DEVICE_TYPE_CPU == 4 (rasterizador por software puro).
    // Comparação por literal para manter o helper independente dos headers
    // Vulkan (testável sem HAS_VULKAN).
    constexpr int kVkPhysicalDeviceTypeCpu = 4;
    // vendorID 0x10005 = Mesa (llvmpipe/lavapipe), não é um vendor PCI real.
    constexpr uint32_t kMesaVendorId = 0x10005;

    if (deviceType == kVkPhysicalDeviceTypeCpu) return true;
    if (vendorID == kMesaVendorId) return true;
    if (deviceName.contains(QStringLiteral("llvmpipe"), Qt::CaseInsensitive))
        return true;
    if (deviceName.contains(QStringLiteral("lavapipe"), Qt::CaseInsensitive))
        return true;
    return false;
}

void DetectorGPU::detectar() {
    qDebug() << "DetectorGPU: Iniciando detecção de hardware...";

    // 1. Tentar CUDA (NVIDIA)
#if defined(HAS_CUDA)
    backend_ = Backend::CUDA;
    vendor_   = "NVIDIA";
    nome_gpu_ = "CUDA";
    qDebug() << "DetectorGPU: Backend NVIDIA CUDA selecionado.";
    return;
#endif

    // 2. Tentar Vulkan (NVIDIA/AMD/Intel) com preferência por GPU discreta
#if defined(HAS_VULKAN)
    VkApplicationInfo appInfo{};
    appInfo.sType      = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.apiVersion = VK_API_VERSION_1_0;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType            = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    VkInstance instance = VK_NULL_HANDLE;
    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        qDebug() << "DetectorGPU: Falha ao criar instância Vulkan — driver ausente?";
    } else {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);

        if (deviceCount > 0) {
            std::vector<VkPhysicalDevice> devices(deviceCount);
            vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

            // Prefere GPU discreta; fallback para integrada ou qualquer outra.
            // Dispositivos de SOFTWARE (Mesa llvmpipe/lavapipe) são ignorados —
            // rodar inferência neles é mais lento que CPU (ID-284).
            VkPhysicalDeviceProperties bestProps{};
            bool foundDiscrete = false;
            bool foundGpu      = false;

            for (const auto& dev : devices) {
                VkPhysicalDeviceProperties props{};
                vkGetPhysicalDeviceProperties(dev, &props);

                if (ehDispositivoSoftware(
                        props.vendorID,
                        static_cast<int>(props.deviceType),
                        QString::fromUtf8(props.deviceName))) {
                    qDebug() << "DetectorGPU: ignorando dispositivo de software"
                             << QString::fromUtf8(props.deviceName)
                             << "(vendor"
                             << QString("0x%1").arg(props.vendorID, 0, 16) << ")";
                    continue;
                }

                const bool isDiscrete =
                    props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;

                if (!foundGpu || (isDiscrete && !foundDiscrete)) {
                    bestProps     = props;
                    foundDiscrete = isDiscrete;
                    foundGpu      = true;
                }
            }

            // Nenhuma GPU real — só havia rasterizador de software. Fallback CPU.
            if (!foundGpu) {
                qDebug() << "DetectorGPU: apenas dispositivos de software (llvmpipe) "
                            "encontrados — fallback para CPU.";
                vkDestroyInstance(instance, nullptr);
                backend_  = Backend::CPU;
                vendor_   = "";
                nome_gpu_ = "";
                return;
            }

            // Identifica vendor pelo ID padrão PCI
            switch (bestProps.vendorID) {
                case 0x10DE: vendor_ = "NVIDIA"; break;
                case 0x1002: vendor_ = "AMD";    break;
                case 0x8086: vendor_ = "Intel";  break;
                default:
                    vendor_ = QString("GPU_%1")
                                  .arg(bestProps.vendorID, 0, 16);
            }
            nome_gpu_ = QString::fromUtf8(bestProps.deviceName);
            backend_  = Backend::Vulkan;

            // Detecta VRAM disponível
            auto it = std::find_if(devices.begin(), devices.end(),
                [&bestProps](const VkPhysicalDevice& dev) {
                    VkPhysicalDeviceProperties props{};
                    vkGetPhysicalDeviceProperties(dev, &props);
                    return std::memcmp(props.deviceName, bestProps.deviceName,
                                       VK_MAX_PHYSICAL_DEVICE_NAME_SIZE) == 0;
                });
            if (it != devices.end()) {
                vram_disponivel_ = detectarVramVulkan(*it);
            }

            qDebug() << "DetectorGPU: Vulkan —" << nome_gpu_
                     << "(vendor" << vendor_ << ", type"
                     << static_cast<int>(bestProps.deviceType) << ","
                     << deviceCount << "dispositivo(s), VRAM"
                     << vram_disponivel_ << "MB)";
        }

        vkDestroyInstance(instance, nullptr);

        if (backend_ == Backend::Vulkan) return;
    }
#endif

    // 3. Fallback: CPU
    backend_  = Backend::CPU;
    vendor_   = "";
    nome_gpu_ = "";
    qDebug() << "DetectorGPU: Fallback para CPU.";
}

QString DetectorGPU::getNomeBackend() const {
    switch (backend_) {
        case Backend::CUDA:
            return vendor_ + " CUDA (Alta Performance)";
        case Backend::Vulkan:
            return vendor_ + " " + nome_gpu_ + " (Vulkan)";
        case Backend::CPU:
            return "CPU (Processamento por Software)";
    }
    return "Desconhecido";
}

void DetectorGPU::forcarBackend(Backend b) {
    backend_ = b;
    if (b == Backend::CPU) {
        vendor_         = "";
        nome_gpu_       = "";
        vram_disponivel_ = 0;
    }
    qDebug() << "DetectorGPU: Backend forçado para" << getNomeBackend();
}

qint64 DetectorGPU::detectarVramVulkan(const VkPhysicalDevice& dev) const {
#if defined(HAS_VULKAN)
    VkPhysicalDeviceMemoryProperties memProps{};
    vkGetPhysicalDeviceMemoryProperties(dev, &memProps);

    qint64 totalVram = 0;
    for (uint32_t i = 0; i < memProps.memoryHeapCount; ++i) {
        const auto& heap = memProps.memoryHeaps[i];
        // Soma heaps de GPU (device local)
        if (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            totalVram += heap.size;
        }
    }
    // Converte para MB
    return totalVram / (1024LL * 1024LL);
#else
    Q_UNUSED(dev);
    return 0;
#endif
}

qint64 DetectorGPU::getRamDisponivel() const {
    struct sysinfo si {};
    if (sysinfo(&si) != 0) {
        qWarning() << "DetectorGPU::getRamDisponivel: sysinfo() falhou";
        return 0;
    }
    // Retorna RAM total em MB
    return (static_cast<qint64>(si.totalram) * si.mem_unit) / (1024LL * 1024LL);
}
