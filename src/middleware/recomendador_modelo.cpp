#include "middleware/recomendador_modelo.hpp"
#include <algorithm>

// ── classificar (lógica núcleo, pura — secao 2.4 do design) ───────────────────

EstadoModelo RecomendadorModelo::classificar(int sizeMb, const PerfilEngine& perfil,
                                             const SnapshotHardware& hw) {
    const qint64 need = perfil.vramNecessariaMb(sizeMb); // já respeita vramMinMb

    if (hw.temGpu) {
        if (need <= hw.vramLivreMb)
            return EstadoModelo::GpuLivre; // cabe AGORA na GPU
        if (need <= hw.vramTotalMb)
            return EstadoModelo::GpuSeLiberar; // cabe se liberar VRAM ocupada
    }

    // Não cabe na GPU (ou sem GPU): a RAM aguenta rodar em CPU?
    if (hw.ramTotalMb >= ramNecessariaMb(sizeMb))
        return EstadoModelo::SoCpu;

    return EstadoModelo::Inviavel; // nem a RAM aguenta
}

// ── recomendar (GPU-first, "maior que roda bem" — secao 2.5) ──────────────────

Recomendacao RecomendadorModelo::recomendar(std::vector<ModeloCatalogo> catalogo,
                                            const PerfilEngine& perfil,
                                            const SnapshotHardware& hw) {
    Recomendacao rec;
    rec.vramTotalMb = hw.vramTotalMb;
    rec.vramLivreMb = hw.vramLivreMb;

    // Ordena por qualidade ASC (tiny → large) para a UI montar a lista decorada.
    std::sort(catalogo.begin(), catalogo.end(),
              [](const ModeloCatalogo& a, const ModeloCatalogo& b) {
                  if (a.qualidadeIdx != b.qualidadeIdx)
                      return a.qualidadeIdx < b.qualidadeIdx;
                  return a.id < b.id; // desempate estável e determinístico
              });

    rec.todos.reserve(catalogo.size());
    for (const auto& m : catalogo) {
        rec.todos.push_back(AvaliacaoModelo{m.id, classificar(m.sizeMb, perfil, hw),
                                            perfil.vramNecessariaMb(m.sizeMb), m.presente});
    }

    if (rec.todos.empty()) {
        rec.modeloRecomendado.clear();
        rec.estadoDoRecomendado = EstadoModelo::Inviavel;
        rec.precisaBaixar = false;
        return rec;
    }

    // Maior qualidade dentro de um estado-alvo (todos já ordenados ASC → o último
    // que casar é o de maior qualidadeIdx). `presente` NÃO filtra.
    const auto maiorQualidadeNoEstado = [&rec](EstadoModelo alvo) -> const AvaliacaoModelo* {
        const AvaliacaoModelo* escolhido = nullptr;
        for (const auto& a : rec.todos) {
            if (a.estado == alvo)
                escolhido = &a; // sobrescreve → fica com o de maior qualidade
        }
        return escolhido;
    };

    // Preferência estrita de faixa, GPU-first: GpuLivre > GpuSeLiberar > SoCpu.
    const AvaliacaoModelo* cand = maiorQualidadeNoEstado(EstadoModelo::GpuLivre);
    if (cand == nullptr)
        cand = maiorQualidadeNoEstado(EstadoModelo::GpuSeLiberar);
    if (cand == nullptr)
        cand = maiorQualidadeNoEstado(EstadoModelo::SoCpu);

    // Nada roda bem (nem em CPU) → menor modelo (menor qualidadeIdx, já no índice 0).
    // NUNCA beco: a UX oferece baixar/CPU mesmo aqui. Inviavel é só o veredito.
    if (cand == nullptr)
        cand = &rec.todos.front();

    rec.modeloRecomendado = cand->id;
    rec.estadoDoRecomendado = cand->estado;
    rec.precisaBaixar = !cand->presente;
    return rec;
}
