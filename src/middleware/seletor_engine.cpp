#include "middleware/seletor_engine.hpp"

// R1.4 — seleção de engine STT por vendor de GPU. Lógica pura (sem Qt widgets,
// sem QSettings, sem o EngineRegistry concreto). Ver seletor_engine.hpp.

SeletorEngine::Vendor SeletorEngine::mapearVendor(const QString& vendor) {
    const QString v = vendor.trimmed();
    if (v.isEmpty())
        return Vendor::Nenhum; // DetectorGPU zera vendor_ quando backend == CPU
    if (v.compare(QStringLiteral("NVIDIA"), Qt::CaseInsensitive) == 0)
        return Vendor::Nvidia;
    if (v.compare(QStringLiteral("AMD"), Qt::CaseInsensitive) == 0)
        return Vendor::Amd;
    if (v.compare(QStringLiteral("Intel"), Qt::CaseInsensitive) == 0)
        return Vendor::Intel;
    // GPU real porém fora dos três vendors PCI conhecidos (ex.: o fallback
    // "GPU_0x...." do DetectorGPU, ou ARM/Qualcomm) → sem caminho CUDA.
    return Vendor::Outro;
}

QString SeletorEngine::recomendarPorVendor(Vendor vendor, const EngineDisponivel& disponivel) {
    // Só a NVIDIA tem o caminho acelerado sherpa-onnx/CUDA. E mesmo nela: C4 — só
    // recomendamos "whisper-sherpa" se ele estiver de fato compilado/registrado
    // (predicado), senão a transcrição voltaria vazia em silêncio. Para todo o
    // resto (AMD/Intel/CPU/Outro), o whisper.cpp/Vulkan já cobre.
    if (vendor == Vendor::Nvidia && disponivel && disponivel(QString::fromLatin1(kEngineSherpa))) {
        return QString::fromLatin1(kEngineSherpa);
    }
    return QString::fromLatin1(kEngineWhisper);
}

SeletorEngine::Resultado SeletorEngine::selecionar(const QString& overrideUsuario, Vendor vendor,
                                                   const EngineDisponivel& disponivel) {
    Resultado r;

    const QString ov = overrideUsuario.trimmed();
    const bool temOverrideConsciente =
        !ov.isEmpty() && ov.compare(QString::fromLatin1(kEngineAuto), Qt::CaseInsensitive) != 0;

    // Override EXPLÍCITO em engine EXISTENTE → respeita (não sobrescreve escolha
    // consciente do usuário). Override em engine inexistente cai na recomendação.
    if (temOverrideConsciente && disponivel && disponivel(ov)) {
        r.engine = ov;
        r.overrideRespeitado = true;
        // Inadequado = sherpa-onnx (CUDA-only) escolhido fora de uma GPU NVIDIA: vai
        // cair para CPU no onnxruntime (lento). Respeitamos a escolha, mas marcamos
        // para o chamador (Foundation) logar um aviso — não trocamos por baixo.
        const bool ehSherpa =
            r.engine.compare(QString::fromLatin1(kEngineSherpa), Qt::CaseSensitive) == 0;
        r.overrideInadequado = ehSherpa && vendor != Vendor::Nvidia;
        return r;
    }

    // Sem override consciente (ou override apontando para engine inexistente):
    // DEFAULT = recomendação por vendor.
    r.engine = recomendarPorVendor(vendor, disponivel);
    r.overrideRespeitado = false;
    r.overrideInadequado = false;
    return r;
}
