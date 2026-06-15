#include "middleware/detector_gpu.hpp"
#include <QDebug>
#include <algorithm>
#include <cstring>
#include <sys/sysinfo.h>
#include <vector>

#if defined(HAS_VULKAN)
#include <vulkan/vulkan.h>
#endif

DetectorGPU::DetectorGPU() {
    detectar();
}

bool DetectorGPU::ehDispositivoSoftware(uint32_t vendorID, int deviceType,
                                        const QString& deviceName) {
    // VK_PHYSICAL_DEVICE_TYPE_CPU == 4 (rasterizador por software puro).
    // Comparação por literal para manter o helper independente dos headers
    // Vulkan (testável sem HAS_VULKAN).
    constexpr int kVkPhysicalDeviceTypeCpu = 4;
    // vendorID 0x10005 = Mesa (llvmpipe/lavapipe), não é um vendor PCI real.
    constexpr uint32_t kMesaVendorId = 0x10005;

    if (deviceType == kVkPhysicalDeviceTypeCpu)
        return true;
    if (vendorID == kMesaVendorId)
        return true;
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
    vendor_ = "NVIDIA";
    nome_gpu_ = "CUDA";
    qDebug() << "DetectorGPU: Backend NVIDIA CUDA selecionado.";
    return;
#endif

    // 2. Tentar Vulkan (NVIDIA/AMD/Intel) com preferência por GPU discreta
#if defined(HAS_VULKAN)
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    // Vulkan 1.1: vkGetPhysicalDeviceMemoryProperties2 é core a partir de 1.1.
    // Necessário para consultar VK_EXT_memory_budget (VRAM LIVRE real, fix ID-307).
    // O loader rebaixa para 1.0 se o driver não suportar 1.1 — nesse caso a
    // detecção de VRAM cai no fallback conservador (total * 0.65).
    appInfo.apiVersion = VK_API_VERSION_1_1;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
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
            bool foundGpu = false;

            for (const auto& dev : devices) {
                VkPhysicalDeviceProperties props{};
                vkGetPhysicalDeviceProperties(dev, &props);

                if (ehDispositivoSoftware(props.vendorID, static_cast<int>(props.deviceType),
                                          QString::fromUtf8(props.deviceName))) {
                    qDebug() << "DetectorGPU: ignorando dispositivo de software"
                             << QString::fromUtf8(props.deviceName) << "(vendor"
                             << QString("0x%1").arg(props.vendorID, 0, 16) << ")";
                    continue;
                }

                const bool isDiscrete = props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;

                if (!foundGpu || (isDiscrete && !foundDiscrete)) {
                    bestProps = props;
                    foundDiscrete = isDiscrete;
                    foundGpu = true;
                }
            }

            // Nenhuma GPU real — só havia rasterizador de software. Fallback CPU.
            if (!foundGpu) {
                qDebug() << "DetectorGPU: apenas dispositivos de software (llvmpipe) "
                            "encontrados — fallback para CPU.";
                vkDestroyInstance(instance, nullptr);
                backend_ = Backend::CPU;
                vendor_ = "";
                nome_gpu_ = "";
                return;
            }

            // Identifica vendor pelo ID padrão PCI
            switch (bestProps.vendorID) {
            case 0x10DE:
                vendor_ = "NVIDIA";
                break;
            case 0x1002:
                vendor_ = "AMD";
                break;
            case 0x8086:
                vendor_ = "Intel";
                break;
            default:
                vendor_ = QString("GPU_%1").arg(bestProps.vendorID, 0, 16);
            }
            nome_gpu_ = QString::fromUtf8(bestProps.deviceName);
            backend_ = Backend::Vulkan;

            // Detecta VRAM disponível
            auto it = std::find_if(devices.begin(), devices.end(),
                                   [&bestProps](const VkPhysicalDevice& dev) {
                                       VkPhysicalDeviceProperties props{};
                                       vkGetPhysicalDeviceProperties(dev, &props);
                                       return std::memcmp(props.deviceName, bestProps.deviceName,
                                                          VK_MAX_PHYSICAL_DEVICE_NAME_SIZE) == 0;
                                   });
            if (it != devices.end()) {
                vram_disponivel_ = detectarVramVulkan(*it, instance);
            }

            qDebug() << "DetectorGPU: Vulkan —" << nome_gpu_ << "(vendor" << vendor_ << ", type"
                     << static_cast<int>(bestProps.deviceType) << "," << deviceCount
                     << "dispositivo(s), VRAM" << vram_disponivel_ << "MB)";
        }

        vkDestroyInstance(instance, nullptr);

        if (backend_ == Backend::Vulkan)
            return;
    }
#endif

    // 3. Fallback: CPU
    backend_ = Backend::CPU;
    vendor_ = "";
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
        vendor_ = "";
        nome_gpu_ = "";
        vram_disponivel_ = 0;
        vram_total_ = 0;
    }
    qDebug() << "DetectorGPU: Backend forçado para" << getNomeBackend();
}

// ── calcularVramLivreMb (lógica pura, testável — fix ID-307) ──────────────────

qint64 DetectorGPU::calcularVramLivreMb(quint64 budgetBytes, quint64 usageBytes,
                                        quint64 totalBytes) {
    constexpr qint64 kBytesPorMb = 1024LL * 1024LL;

    // Caminho preferido: extensão VK_EXT_memory_budget forneceu o budget real.
    // VRAM livre = budget - usage. Subtrai HEADROOM_VRAM_MB para absorver a
    // flutuação do compositor entre a medição e o whisper_init.
    if (budgetBytes > 0) {
        const quint64 livreBytes = (budgetBytes > usageBytes) ? (budgetBytes - usageBytes) : 0;
        const qint64 livreMb = static_cast<qint64>(livreBytes / kBytesPorMb);
        const qint64 comHeadroom = livreMb - HEADROOM_VRAM_MB;
        return comHeadroom > 0 ? comHeadroom : 0;
    }

    // Fallback (extensão ausente): nunca usar a total cheia. Estima a livre como
    // uma fração conservadora do heap total — não superestima.
    const qint64 totalMb = static_cast<qint64>(totalBytes / kBytesPorMb);
    const qint64 estimadaMb = static_cast<qint64>(static_cast<double>(totalMb) * FRACAO_FALLBACK);
    return estimadaMb > 0 ? estimadaMb : 0;
}

// ── calcularVramTotalMb (lógica pura, testável — ID-312) ──────────────────────

qint64 DetectorGPU::calcularVramTotalMb(quint64 totalBytes) {
    constexpr qint64 kBytesPorMb = 1024LL * 1024LL;
    const qint64 totalMb = static_cast<qint64>(totalBytes / kBytesPorMb);
    return totalMb > 0 ? totalMb : 0;
}

qint64 DetectorGPU::detectarVramVulkan(const VkPhysicalDevice& dev, VkInstance instance) {
#if defined(HAS_VULKAN)
    // Localiza o heap DEVICE_LOCAL de maior capacidade (a VRAM real da GPU).
    VkPhysicalDeviceMemoryProperties baseProps{};
    vkGetPhysicalDeviceMemoryProperties(dev, &baseProps);

    int deviceHeapIdx = -1;
    quint64 maiorHeap = 0;
    for (uint32_t i = 0; i < baseProps.memoryHeapCount; ++i) {
        const auto& heap = baseProps.memoryHeaps[i];
        if ((heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) && heap.size > maiorHeap) {
            maiorHeap = heap.size;
            deviceHeapIdx = static_cast<int>(i);
        }
    }
    if (deviceHeapIdx < 0)
        return 0; // sem heap device-local (não deveria ocorrer numa GPU real)

    // ID-312: VRAM TOTAL = capacidade do heap device-local (estável, independe da
    // ocupação). Guardada separada da livre para distinguir GpuLivre × GpuSeLiberar.
    vram_total_ = calcularVramTotalMb(maiorHeap);

    // Tenta a extensão VK_EXT_memory_budget para obter budget/usage REAIS via
    // vkGetPhysicalDeviceMemoryProperties2 (core Vulkan 1.1). É uma device-level
    // QUERY — não exige VkDevice criado. Se a função/extensão não existir, budget
    // fica 0 → calcularVramLivreMb cai no fallback conservador.
    quint64 budgetBytes = 0;
    quint64 usageBytes = 0;

    // 1) Dispositivo expõe VK_EXT_memory_budget?
    bool temBudget = false;
    uint32_t extCount = 0;
    if (vkEnumerateDeviceExtensionProperties(dev, nullptr, &extCount, nullptr) == VK_SUCCESS &&
        extCount > 0) {
        std::vector<VkExtensionProperties> exts(extCount);
        if (vkEnumerateDeviceExtensionProperties(dev, nullptr, &extCount, exts.data()) ==
            VK_SUCCESS) {
            for (const auto& e : exts) {
                if (std::strcmp(e.extensionName, VK_EXT_MEMORY_BUDGET_EXTENSION_NAME) == 0) {
                    temBudget = true;
                    break;
                }
            }
        }
    }

    // 2) Resolve vkGetPhysicalDeviceMemoryProperties2 via loader (robusto contra
    //    instância rebaixada a 1.0: retorna nullptr se indisponível). Evita assumir
    //    o símbolo estático em runtime de driver 1.0.
    auto pfnGetMemProps2 = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
        vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceMemoryProperties2"));
    if (pfnGetMemProps2 == nullptr) {
        // Tenta a variante KHR (mesma assinatura) em loaders antigos.
        pfnGetMemProps2 = reinterpret_cast<PFN_vkGetPhysicalDeviceMemoryProperties2>(
            vkGetInstanceProcAddr(instance, "vkGetPhysicalDeviceMemoryProperties2KHR"));
    }

    if (temBudget && pfnGetMemProps2 != nullptr) {
        VkPhysicalDeviceMemoryBudgetPropertiesEXT budgetProps{};
        budgetProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT;

        VkPhysicalDeviceMemoryProperties2 memProps2{};
        memProps2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2;
        memProps2.pNext = &budgetProps;

        pfnGetMemProps2(dev, &memProps2);

        budgetBytes = budgetProps.heapBudget[deviceHeapIdx];
        usageBytes = budgetProps.heapUsage[deviceHeapIdx];
    }

    return calcularVramLivreMb(budgetBytes, usageBytes, maiorHeap);
#else
    Q_UNUSED(dev);
    Q_UNUSED(instance);
    return 0;
#endif
}

qint64 DetectorGPU::getRamDisponivel() const {
    struct sysinfo si{};
    if (sysinfo(&si) != 0) {
        qWarning() << "DetectorGPU::getRamDisponivel: sysinfo() falhou";
        return 0;
    }
    // Retorna RAM total em MB
    return (static_cast<qint64>(si.totalram) * si.mem_unit) / (1024LL * 1024LL);
}
