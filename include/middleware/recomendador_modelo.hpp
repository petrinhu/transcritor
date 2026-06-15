#pragma once

#include "middleware/perfil_engine.hpp"
#include <QString>
#include <cstdint>
#include <vector>

/**
 * @enum EstadoModelo
 * @brief Veredito GPU-first de 4 estados para um modelo num hardware (D3).
 *
 *  - GpuLivre     : cabe na VRAM LIVRE agora → roda na GPU sem mexer no sistema.
 *  - GpuSeLiberar : cabe na VRAM TOTAL mas não na livre → precisa liberar VRAM
 *                   (fechar apps). A UI OFERECE (não impõe). NÃO é recomendado
 *                   por default (decisão D2-b).
 *  - SoCpu        : não cabe na VRAM, mas a RAM aguenta → roda na CPU (lento).
 *  - Inviavel     : nem a RAM aguenta → o modelo não roda neste hardware.
 */
enum class EstadoModelo { GpuLivre, GpuSeLiberar, SoCpu, Inviavel };

/**
 * @struct SnapshotHardware
 * @brief Foto do hardware no instante da recomendação (medida em runtime).
 *
 * `vramTotalMb` (ID-312, novo) e `vramLivreMb` (getVramDisponivel existente)
 * distinguem os 3 cenários de VRAM. Genérico para distribuição: qualquer faixa.
 */
struct SnapshotHardware {
    bool temGpu = false;
    qint64 vramTotalMb = 0; // heap device-local total (ID-312)
    qint64 vramLivreMb = 0; // VRAM livre agora (DetectorGPU::getVramDisponivel)
    qint64 ramTotalMb = 0;  // RAM total do sistema
};

/**
 * @struct ModeloCatalogo
 * @brief Entrada do catálogo: um modelo candidato com tamanho e qualidade.
 *
 * `qualidadeIdx` ordena por qualidade (maior = melhor; ex.: tiny=0 < large=4).
 * `presente=false` NÃO exclui o modelo da recomendação — vira `precisaBaixar`.
 */
struct ModeloCatalogo {
    QString id;
    int sizeMb = 0;
    int qualidadeIdx = 0;
    bool presente = false;
};

/**
 * @struct AvaliacaoModelo
 * @brief Resultado de classificar UM modelo (para a UI decorar a lista).
 */
struct AvaliacaoModelo {
    QString id;
    EstadoModelo estado = EstadoModelo::Inviavel;
    qint64 vramNecessariaMb = 0; // pesos + overhead proporcional (este engine)
    bool presente = false;
};

/**
 * @struct Recomendacao
 * @brief Saída do recomendador: o ★ recomendado + a lista classificada (D1-a).
 */
struct Recomendacao {
    QString modeloRecomendado;
    EstadoModelo estadoDoRecomendado = EstadoModelo::Inviavel;
    bool precisaBaixar = false;         // recomendado não está no disco
    std::vector<AvaliacaoModelo> todos; // ordenado por qualidadeIdx ASC
    // Diagnóstico p/ a UX dos 3 cenários (warning VRAM livre × total):
    qint64 vramTotalMb = 0;
    qint64 vramLivreMb = 0;
};

/**
 * @class RecomendadorModelo
 * @brief Escolhe o melhor modelo STT — GPU-first, engine-aware, PURO (ID-314).
 *
 * Camada: Middleware. Lógica 100% pura (sem Qt widgets, sem Vulkan) → testável
 * com faixas de VRAM variadas (2/4/8/12GB, integrada, sem GPU) — atende o mandato
 * "distribuível". Uma fonte de verdade reusada pelo Wizard, gate e Configurações
 * (Fase B). NÃO consulta hardware: recebe um `SnapshotHardware` já medido.
 *
 * Política (líder, NÃO-negociável): recomenda o MAIOR modelo que roda BEM na GPU
 * (maior qualidade entre os `GpuLivre`); CPU é último recurso; modelo ausente é
 * recomendado com `precisaBaixar=true` (oferece baixar, não exclui). `GpuSeLiberar`
 * é OFERECIDO pela UI depois, não imposto pelo recomendador (D2-b).
 */
class RecomendadorModelo {
public:
    /**
     * @brief Classifica UM modelo no hardware dado, sob o perfil de engine.
     *
     * Lógica núcleo (secao 2.4 do design). Pura e estática.
     *   need = perfil.vramNecessariaMb(sizeMb)   (já respeita o piso do engine)
     *   temGpu && need <= vramLivre  → GpuLivre
     *   temGpu && need <= vramTotal  → GpuSeLiberar
     *   ramTotal >= sizeMb * 2       → SoCpu      (heurística peso+buffers em RAM)
     *   senão                        → Inviavel
     */
    [[nodiscard]] static EstadoModelo classificar(int sizeMb, const PerfilEngine& perfil,
                                                  const SnapshotHardware& hw);

    /**
     * @brief Recomenda o melhor modelo do catálogo (GPU-first) + lista decorada.
     *
     * Preferência estrita de faixa: GpuLivre > GpuSeLiberar > SoCpu > (menor).
     * Dentro da faixa, o MAIOR `qualidadeIdx`. `presente` não filtra — o recomendado
     * pode ter `precisaBaixar=true`. `catalogo` pode vir em qualquer ordem; a saída
     * `todos` sai ordenada por `qualidadeIdx` ASC para a UI. Determinístico.
     *
     * @param catalogo modelos candidatos (id, sizeMb, qualidadeIdx, presente).
     * @param perfil   perfil do engine ATIVO (whisper hoje; faster-whisper futuro).
     * @param hw       snapshot de hardware medido em runtime.
     */
    [[nodiscard]] static Recomendacao recomendar(std::vector<ModeloCatalogo> catalogo,
                                                 const PerfilEngine& perfil,
                                                 const SnapshotHardware& hw);

    /**
     * @brief Heurística de RAM (MB) necessária para rodar `sizeMb` na CPU.
     *
     * Peso em RAM + buffers CPU ≈ 2× o tamanho em disco (mesma heurística do design
     * secao 2.4). Exposta para teste e para a UI reportar o requisito de CPU.
     */
    [[nodiscard]] static qint64 ramNecessariaMb(int sizeMb) {
        return static_cast<qint64>(sizeMb) * 2;
    }
};
