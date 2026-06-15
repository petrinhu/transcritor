#pragma once

#include <QString>
#include <algorithm>
#include <cstdint>

/**
 * @struct PerfilEngine
 * @brief Custo de VRAM de um engine STT, engine-aware (ID-315).
 *
 * Camada: Middleware (dado puro — sem Qt widgets, sem Vulkan).
 *
 * Cada engine (whisper.cpp FP16, faster-whisper INT8, ...) consome VRAM de forma
 * diferente para o MESMO modelo. Em vez de uma constante global fixa
 * (`OVERHEAD_INFERENCIA_MB`, deprecado em ID-313), o custo vira propriedade do
 * engine — válida em QUALQUER GPU (não é hardcode de hardware). A VRAM necessária
 * é decomposta em três parcelas (ver `vramNecessariaMb`):
 *
 *   - pesos do modelo na precisão do engine        → sizeMb * fatorVram
 *   - buffers fixos (contexto/alocador/encode)      → overheadBaseMb
 *   - kv-cache + compute, escala com o modelo       → sizeMb * overheadPorMbModelo
 *
 * Acomodar o faster-whisper (futuro) é DADO, não código: trocar o `PerfilEngine`
 * muda o veredito do recomendador sem reescrever a lógica (ver doc secao 5).
 */
struct PerfilEngine {
    QString id;                        // "whisper" | "faster-whisper" | ...
    double fatorVram = 1.0;            // multiplicador disco→VRAM dos pesos
    int overheadBaseMb = 350;          // buffers fixos, independentes do modelo
    double overheadPorMbModelo = 0.37; // parcela proporcional ao tamanho
    int vramMinMb = 0;                 // piso absoluto do engine (engines.json)

    /**
     * @brief Perfil embarcado do whisper.cpp/Vulkan FP16 (fallback e default).
     *
     * Calibração derivada do antigo `OVERHEAD_INFERENCIA_MB=1500`, que era para
     * large-v3 (3094MB): 3094*0.37 ≈ 1145; +350 ≈ 1495 ≈ 1500. Agora o overhead
     * acompanha o modelo: tiny (75MB) → 350 + 28 ≈ 378MB (não 1500).
     */
    [[nodiscard]] static PerfilEngine whisperPadrao() {
        return PerfilEngine{QStringLiteral("whisper"), 1.0, 350, 0.37, 0};
    }

    /**
     * @brief Perfil do faster-whisper INT8 (DADO futuro — ver doc secao 5).
     *
     * INT8 (CTranslate2) é ~3× mais eficiente em VRAM que FP16. Entra em produção
     * quando WITH_FASTER_WHISPER=ON; o recomendador não precisa de retrabalho.
     */
    [[nodiscard]] static PerfilEngine fasterWhisperPadrao() {
        return PerfilEngine{QStringLiteral("faster-whisper"), 0.30, 300, 0.25, 0};
    }

    /**
     * @brief Carrega o perfil de um engine do engines.json (ID-315).
     *
     * Lê os campos `fatorVram`/`overheadBaseMb`/`overheadPorMbModelo`/`vramMinMB`
     * do engine `engineId` no catálogo. Campos ausentes herdam o default do perfil
     * embarcado correspondente (whisper/faster-whisper) ou de `whisperPadrao()`.
     * Se o catálogo não tiver o engine, retorna o fallback embarcado. NUNCA falha:
     * a recomendação sempre tem um perfil utilizável (fail-safe).
     */
    [[nodiscard]] static PerfilEngine carregar(const QString& engineId);

    /**
     * @brief VRAM (MB) necessária para rodar `sizeMb` neste engine.
     *
     * Lógica PURA — fórmula da secao 2.3 do design. Respeita o piso `vramMinMb`.
     */
    [[nodiscard]] qint64 vramNecessariaMb(int sizeMb) const {
        const double pesos = static_cast<double>(sizeMb) * fatorVram;
        const double compute = static_cast<double>(sizeMb) * overheadPorMbModelo;
        const qint64 need =
            static_cast<qint64>(pesos + static_cast<double>(overheadBaseMb) + compute);
        return std::max<qint64>(need, vramMinMb);
    }
};
