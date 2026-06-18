// Fase A do pipeline de escolha de modelo STT (GPU-first, distribuível).
// Cobre ID-312 (getVramTotalMb), ID-313 (overhead proporcional), ID-314
// (RecomendadorModelo, 4 estados), ID-315 (PerfilEngine engine-aware).
//
// Mandato "distribuível": testar com faixas variadas de hardware (VRAM 2/4/8/12GB,
// livre<total, RAM 8/16GB, SEM GPU). NÃO calibrar na RTX 3050 do dev.

#include "backend/motor_whisper.hpp"
#include "middleware/detector_gpu.hpp"
#include "middleware/perfil_engine.hpp"
#include "middleware/recomendador_modelo.hpp"
#include <QtTest/QtTest>
#include <vector>

namespace {

// Catálogo whisper.cpp canônico (ids/sizes/qualidade do engines.json).
// qualidadeIdx: tiny=0 < base=1 < small=2 < medium=3 < large-v3=4.
std::vector<ModeloCatalogo> catalogoWhisper(bool todosPresentes = true) {
    return {
        {QStringLiteral("tiny"), 75, 0, todosPresentes},
        {QStringLiteral("base"), 142, 1, todosPresentes},
        {QStringLiteral("small"), 466, 2, todosPresentes},
        {QStringLiteral("medium"), 1528, 3, todosPresentes},
        {QStringLiteral("large-v3"), 3094, 4, todosPresentes},
    };
}

const AvaliacaoModelo* achar(const Recomendacao& r, const QString& id) {
    for (const auto& a : r.todos)
        if (a.id == id)
            return &a;
    return nullptr;
}

} // namespace

class TestRecomendadorModelo : public QObject {
    Q_OBJECT

    static constexpr quint64 kMb = 1024ULL * 1024ULL;

private slots:

    // ─────────────────────────────────────────────────────────────────────────
    // ID-312 — getVramTotalMb (lógica pura calcularVramTotalMb)
    // ─────────────────────────────────────────────────────────────────────────

    // A total é a capacidade física do heap (bytes→MB), independente da ocupação.
    void tdd_vramTotal_eCapacidadeFisica() {
        QCOMPARE(DetectorGPU::calcularVramTotalMb(4096ULL * kMb), static_cast<qint64>(4096));
        QCOMPARE(DetectorGPU::calcularVramTotalMb(12288ULL * kMb), static_cast<qint64>(12288));
        QCOMPARE(DetectorGPU::calcularVramTotalMb(0), static_cast<qint64>(0));
    }

    // Total ≠ livre: a livre desconta usage+headroom; a total é cheia. Distinguir
    // os dois é o que habilita o cenário GpuSeLiberar.
    void tdd_vramTotal_difereDaLivre() {
        const quint64 total = 8192ULL * kMb;
        const qint64 totalMb = DetectorGPU::calcularVramTotalMb(total);
        // 3GB em uso por outros apps → livre bem menor que total.
        const qint64 livreMb = DetectorGPU::calcularVramLivreMb(total, 3072ULL * kMb, total);
        QCOMPARE(totalMb, static_cast<qint64>(8192));
        QVERIFY(livreMb < totalMb);
    }

    // forcarBackend(CPU) zera total E livre (consistência — sem GPU não há VRAM).
    void tdd_forcarCpu_zeraVramTotal() {
        DetectorGPU det;
        det.forcarBackend(DetectorGPU::Backend::CPU);
        QCOMPARE(det.getVramTotalMb(), static_cast<qint64>(0));
        QCOMPARE(det.getVramDisponivel(), static_cast<qint64>(0));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-313 — overhead PROPORCIONAL ao modelo (tiny << large)
    // ─────────────────────────────────────────────────────────────────────────

    // O ponto que o líder quer: tiny não carrega a penalidade fixa de large.
    // ID-318: whisper padrão RECALIBRADO p/ flash_attn — base=250, porMb=0.09, fator=1.0.
    void tdd_overheadProporcional_tinyMuitoMenorQueLarge() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // tiny (75): 75 + 250 + 0.09*75 ≈ 331MB.
        QCOMPARE(w.vramNecessariaMb(75), static_cast<qint64>(75 + 250 + 6)); // 331
        // large-v3 (3094): 3094 + 250 + 0.09*3094 ≈ 3622MB (≈ os 3600 medidos reais).
        QCOMPARE(w.vramNecessariaMb(3094), static_cast<qint64>(3094 + 250 + 278)); // 3622
        // A necessidade de tiny é uma fração da de large.
        QVERIFY(w.vramNecessariaMb(75) * 5 < w.vramNecessariaMb(3094));
    }

    // ID-318 — correção do bug do líder: large-v3 CABE em 4GB TOTAL com flash_attn.
    void tdd_avaliarModeloNaGpu_largeEm4gbTotalGpuOk() {
        // 3094 → need ≈ 3622 <= 4096 → GpuOk (carrega na placa; antes reprovava).
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(3094, 4096), MotorWhisper::AjusteModelo::GpuOk);
    }

    void tdd_avaliarModeloNaGpu_tinyEbaseEm4gbGpuOk() {
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(75, 4096), MotorWhisper::AjusteModelo::GpuOk);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(142, 4096), MotorWhisper::AjusteModelo::GpuOk);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(466, 4096), MotorWhisper::AjusteModelo::GpuOk);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(1528, 4096), MotorWhisper::AjusteModelo::GpuOk);
    }

    // Modelo maior que a VRAM nem entra (NaoCabe); sem VRAM → NaoCabe.
    void tdd_avaliarModeloNaGpu_naoCabeESemVram() {
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(3094, 2048),
                 MotorWhisper::AjusteModelo::NaoCabe); // modelo > vram
        // Modelo gigante (8000MB) em 4GB: modelo sozinho > VRAM → NaoCabe.
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(8000, 4096), MotorWhisper::AjusteModelo::NaoCabe);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(500, 0), MotorWhisper::AjusteModelo::NaoCabe);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(500, -1), MotorWhisper::AjusteModelo::NaoCabe);
    }

    // Engine-aware: o MESMO modelo muda de veredito conforme o PerfilEngine.
    // Numa GPU pequena (3.5GB), large-v3 precisa de CPU no whisper FP16 (need 3622),
    // mas cabe num perfil INT8 hipotetico (fator 0.30, overhead 300, prop 0.25 → need ~2001).
    void tdd_avaliarModeloNaGpu_engineAware() {
        const int vram = 3500; // 3.5GB total: entre os dois needs
        // Perfil INT8 generico (parametros derivados da calibracao faster-whisper, usados
        // como fixture independente de engine — testa apenas a logica de PerfilEngine).
        const PerfilEngine perfilInt8{QStringLiteral("int8-hipotetico"), 0.30, 300, 0.25, 0};
        // INT8: 0.30*3094 + 300 + 0.25*3094 ≈ 928 + 300 + 773 ≈ 2001 <= 3500 → GpuOk.
        QVERIFY(perfilInt8.vramNecessariaMb(3094) < vram);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(3094, vram, perfilInt8),
                 MotorWhisper::AjusteModelo::GpuOk);
        // Contraste: mesmo modelo/VRAM no whisper FP16 (need 3622 > 3500) → PrecisaCpu.
        QVERIFY(PerfilEngine::whisperPadrao().vramNecessariaMb(3094) > vram);
        QCOMPARE(MotorWhisper::avaliarModeloNaGpu(3094, vram, PerfilEngine::whisperPadrao()),
                 MotorWhisper::AjusteModelo::PrecisaCpu);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-314 — classificar: os 4 estados, por faixa de hardware
    // ─────────────────────────────────────────────────────────────────────────

    // GpuLivre: cabe na livre AGORA.
    void tdd_classificar_gpuLivre() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 8192, 8192, 16384}; // 8GB total/livre, 16GB RAM
        QCOMPARE(RecomendadorModelo::classificar(3094, w, hw), EstadoModelo::GpuLivre);
    }

    // GpuSeLiberar: cabe no TOTAL mas NÃO na livre (VRAM ocupada por outros apps).
    void tdd_classificar_gpuSeLiberar_quandoLivreMenorQueTotal() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // large-v3 need ≈ 3622 (ID-318). Total 8GB (cabe), livre só 2GB (não agora).
        SnapshotHardware hw{true, 8192, 2048, 16384};
        QCOMPARE(RecomendadorModelo::classificar(3094, w, hw), EstadoModelo::GpuSeLiberar);
    }

    // SoCpu: não cabe na VRAM (nem total), mas a RAM aguenta.
    void tdd_classificar_soCpu_quandoNaoCabeNaGpuMasRamAguenta() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // large-v3 need ≈ 3622 > 2GB total. RAM 16GB >= 3094*2=6188 → SoCpu.
        SnapshotHardware hw{true, 2048, 2048, 16384};
        QCOMPARE(RecomendadorModelo::classificar(3094, w, hw), EstadoModelo::SoCpu);
    }

    // SoCpu também quando NÃO há GPU (temGpu=false): cai pra CPU se a RAM aguenta.
    void tdd_classificar_soCpu_semGpu() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{false, 0, 0, 16384};
        QCOMPARE(RecomendadorModelo::classificar(3094, w, hw), EstadoModelo::SoCpu);
    }

    // Inviavel: nem a RAM aguenta (large-v3 precisa 6188MB de RAM; só há 4GB).
    void tdd_classificar_inviavel_quandoRamInsuficiente() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{false, 0, 0, 4096}; // 4GB RAM, sem GPU
        QCOMPARE(RecomendadorModelo::classificar(3094, w, hw), EstadoModelo::Inviavel);
        // Mas tiny (75 → 150MB de RAM) ainda roda nessa mesma máquina.
        QCOMPARE(RecomendadorModelo::classificar(75, w, hw), EstadoModelo::SoCpu);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-314 — recomendar: GPU-first "maior que roda bem", por faixa de VRAM
    // ─────────────────────────────────────────────────────────────────────────

    // GPU 2GB livre/total: small e medium cabem na GPU → recomenda o MAIOR GpuLivre.
    // ID-318: com a calibração flash_attn, medium (1915) agora cabe em 2GB (antes 2443).
    void tdd_recomendar_gpu2gb_recomendaMaiorGpuLivre() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 2048, 2048, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
        // small need ≈ 757; medium ≈ 1915 — ambos <= 2048 (GpuLivre). Maior = medium.
        QCOMPARE(r.modeloRecomendado, QStringLiteral("medium"));
        // large-v3 need ≈ 3622 > 2048 total → não cabe na GPU; RAM aguenta → SoCpu.
        QCOMPARE(achar(r, QStringLiteral("large-v3"))->estado, EstadoModelo::SoCpu);
        QVERIFY(!r.precisaBaixar);
    }

    // GPU 4GB livre/total: ID-318 — large-v3 (3622) agora é o maior GpuLivre (cabe
    // em 4GB com flash_attn). Antes da recalibração, medium era o teto.
    void tdd_recomendar_gpu4gb_recomendaLargeV3() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 4096, 4096, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3")); // 3622 <= 4096
        QCOMPARE(achar(r, QStringLiteral("large-v3"))->estado, EstadoModelo::GpuLivre);
    }

    // GPU 8GB livre/total: large-v3 cabe AGORA → recomenda o maior (large-v3).
    void tdd_recomendar_gpu8gb_recomendaLargeV3() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 8192, 8192, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
    }

    // GPU 12GB livre/total: tudo cabe → maior modelo é large-v3.
    void tdd_recomendar_gpu12gb_recomendaLargeV3() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 12288, 12288, 32768};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
    }

    // D2-b: livre < total NÃO promove GpuSeLiberar a recomendado se há um GpuLivre
    // menor. Recomenda o maior GpuLivre (não impõe liberar VRAM).
    void tdd_recomendar_livreMenorQueTotal_naoImpoeSeLiberar() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // GPU 8GB total mas só 3GB livre. medium (2443) cabe na livre; large (4588)
        // só caberia no total → GpuSeLiberar. Recomendado = medium (GpuLivre).
        SnapshotHardware hw{true, 8192, 3072, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("medium"));
        QCOMPARE(achar(r, QStringLiteral("large-v3"))->estado, EstadoModelo::GpuSeLiberar);
    }

    // Quando NENHUM modelo cabe na livre mas algum cabe no total → recomenda o
    // maior GpuSeLiberar (não há GpuLivre; a UI mostra o warning, não impõe).
    void tdd_recomendar_semGpuLivre_recomendaGpuSeLiberar() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // 4GB total, 0 livre (toda VRAM ocupada). Nada GpuLivre; ID-318: small (757),
        // medium (1915) e large-v3 (3622) cabem no total → GpuSeLiberar. Maior = large-v3.
        SnapshotHardware hw{true, 4096, 0, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuSeLiberar);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
    }

    // SEM GPU (temGpu=false): recomenda o MELHOR modelo que a CPU aguenta, nunca
    // "inviável" se a RAM comporta. RAM 16GB → large-v3 (6188MB) cabe → recomenda large.
    void tdd_recomendar_semGpu_recomendaMelhorCpu() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{false, 0, 0, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::SoCpu);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
    }

    // SEM GPU + RAM apertada (8GB): large (6188) cabe; mas 6GB de RAM não.
    void tdd_recomendar_semGpu_ram8gb_recomendaMaiorQueCabe() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{false, 0, 0, 8192};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        // large-v3 precisa 6188<=8192 → ainda cabe. Recomenda large.
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::SoCpu);
    }

    // SEM GPU + RAM muito apertada (4GB): large/medium não cabem em RAM (Inviavel);
    // recomenda o maior que a CPU aguenta (small: 932MB). NUNCA "inviável" geral.
    void tdd_recomendar_semGpu_ram4gb_recomendaMaiorCpuViavel() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{false, 0, 0, 4096};
        const Recomendacao r = RecomendadorModelo::recomendar(catalogoWhisper(), w, hw);
        // medium (3056) e small (932) cabem; large (6188) não. Maior SoCpu = medium.
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::SoCpu);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("medium"));
        QCOMPARE(achar(r, QStringLiteral("large-v3"))->estado, EstadoModelo::Inviavel);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-314 — presente=false NÃO exclui: recomenda + precisaBaixar=true
    // ─────────────────────────────────────────────────────────────────────────

    // GPU 8GB, NENHUM modelo baixado → recomenda large-v3 mesmo assim, precisaBaixar.
    void tdd_recomendar_modeloAusente_recomendaComPrecisaBaixar() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 8192, 8192, 16384};
        const Recomendacao r =
            RecomendadorModelo::recomendar(catalogoWhisper(/*todosPresentes=*/false), w, hw);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::GpuLivre);
        QVERIFY(r.precisaBaixar); // ausente → oferecer baixar, não excluir
    }

    // Misto: o melhor (large) ausente, medium presente. Ainda recomenda large
    // (precisaBaixar), pois presente NÃO filtra a escolha.
    void tdd_recomendar_melhorAusente_naoCaiParaPresente() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        std::vector<ModeloCatalogo> cat = catalogoWhisper(false);
        for (auto& m : cat)
            if (m.id == QStringLiteral("medium"))
                m.presente = true; // só medium baixado
        SnapshotHardware hw{true, 8192, 8192, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(cat, w, hw);
        QCOMPARE(r.modeloRecomendado, QStringLiteral("large-v3"));
        QVERIFY(r.precisaBaixar);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-314 — robustez: catálogo vazio, ordem de entrada, lista decorada
    // ─────────────────────────────────────────────────────────────────────────

    void tdd_recomendar_catalogoVazio_naoQuebra() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        SnapshotHardware hw{true, 8192, 8192, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar({}, w, hw);
        QVERIFY(r.modeloRecomendado.isEmpty());
        QCOMPARE(r.estadoDoRecomendado, EstadoModelo::Inviavel);
        QVERIFY(r.todos.empty());
    }

    // A saída `todos` sai ordenada por qualidadeIdx ASC independente da ordem de entrada.
    void tdd_recomendar_listaDecoradaOrdenada() {
        const PerfilEngine w = PerfilEngine::whisperPadrao();
        // Entrada embaralhada.
        std::vector<ModeloCatalogo> cat = {
            {QStringLiteral("large-v3"), 3094, 4, true},
            {QStringLiteral("tiny"), 75, 0, true},
            {QStringLiteral("medium"), 1528, 3, true},
        };
        SnapshotHardware hw{true, 8192, 8192, 16384};
        const Recomendacao r = RecomendadorModelo::recomendar(cat, w, hw);
        QCOMPARE(r.todos.size(), static_cast<size_t>(3));
        QCOMPARE(r.todos[0].id, QStringLiteral("tiny"));
        QCOMPARE(r.todos[1].id, QStringLiteral("medium"));
        QCOMPARE(r.todos[2].id, QStringLiteral("large-v3"));
        // Diagnóstico de VRAM propagado para a UX dos 3 cenários.
        QCOMPARE(r.vramTotalMb, static_cast<qint64>(8192));
        QCOMPARE(r.vramLivreMb, static_cast<qint64>(8192));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // ID-315 — PerfilEngine: defaults embarcados + load do engines.json
    // ─────────────────────────────────────────────────────────────────────────

    // Fallback embarcado: engine desconhecido herda o perfil do whisper.
    void tdd_perfil_engineDesconhecido_usaFallbackWhisper() {
        const PerfilEngine p = PerfilEngine::carregar(QStringLiteral("engine-inexistente-xyz"));
        QCOMPARE(p.fatorVram, 1.0);
        QCOMPARE(p.overheadBaseMb, 250); // ID-318: recalibração flash_attn
        // O id solicitado é preservado para diagnóstico.
        QCOMPARE(p.id, QStringLiteral("engine-inexistente-xyz"));
    }

    // carregar("whisper") do engines.json (ID-318: o JSON agora traz overheadBaseMb=250
    // e overheadPorMbModelo=0.09 explícitos; o valor bate com whisperPadrao de qualquer
    // forma — fonte de verdade no catálogo, fallback no embarcado).
    void tdd_perfil_whisper_carregaComDefaults() {
        const PerfilEngine p = PerfilEngine::carregar(QStringLiteral("whisper"));
        QCOMPARE(p.id, QStringLiteral("whisper"));
        QCOMPARE(p.fatorVram, 1.0);
        QCOMPARE(p.overheadBaseMb, 250); // ID-318: flash_attn
    }

    // engine desconhecido: fallback para whisper (conservador — fail-safe).
    void tdd_perfil_engineDesconhecido_fallbackWhisper() {
        const PerfilEngine p = PerfilEngine::carregar(QStringLiteral("engine-inexistente"));
        QCOMPARE(p.id, QStringLiteral("engine-inexistente"));
        // Herda defaults do whisper (fatorVram=1.0, overheadBaseMb=250).
        QCOMPARE(p.fatorVram, 1.0);
        QCOMPARE(p.overheadBaseMb, 250);
    }

    // vramMinMb (piso do engine) eleva a necessidade quando o cálculo fica abaixo.
    void tdd_perfil_respeitaVramMin() {
        PerfilEngine p = PerfilEngine::whisperPadrao();
        p.vramMinMb = 2048;
        // tiny calcularia ~331 (ID-318), mas o piso eleva para 2048.
        QCOMPARE(p.vramNecessariaMb(75), static_cast<qint64>(2048));
    }
};

QTEST_MAIN(TestRecomendadorModelo)
#include "test_recomendador_modelo.moc"
