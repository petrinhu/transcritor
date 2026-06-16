// tests/test_seletor_engine.cpp
//
// R1.4 — seleção de engine STT por VENDOR de GPU (lógica PURA, sem hardware).
//
// Invariantes testados (núcleo da decisão da reescrita sherpa-onnx):
//   - NVIDIA + sherpa compilado  → "whisper-sherpa" (CUDA, engine novo do líder).
//   - AMD / Intel                → "whisper"        (whisper.cpp/Vulkan já cobre).
//   - sem GPU (CPU)              → "whisper"        (whisper.cpp é leve em CPU).
//   - NVIDIA + sherpa NÃO-compilado → "whisper"     (C4: nunca recomenda engine
//     inexistente — engine não-compilado transcreveria vazio em silêncio).
//   - override EXPLÍCITO do usuário em engine existente → RESPEITADO (a seleção
//     por vendor é só o DEFAULT/recomendação, não sobrescreve escolha consciente).
//   - override EXPLÍCITO em engine INEXISTENTE → cai na recomendação por vendor
//     (fail-safe: nunca seleciona algo que o registry não tem).
//
// Mandato "distribuível": testar TODOS os vendors, não só a NVIDIA do dev.

#include "middleware/detector_gpu.hpp"
#include "middleware/seletor_engine.hpp"
#include <QtTest/QtTest>

class TestSeletorEngine : public QObject {
    Q_OBJECT

    using V = SeletorEngine::Vendor;

    // Predicado de disponibilidade simulando o EngineRegistry: por default só
    // "whisper" e "whisper-sherpa" existem; testes que querem sherpa ausente
    // passam um predicado que nega "whisper-sherpa".
    static SeletorEngine::EngineDisponivel ambosDisponiveis() {
        return [](const QString& key) {
            return key == QStringLiteral("whisper") || key == QStringLiteral("whisper-sherpa");
        };
    }
    static SeletorEngine::EngineDisponivel soWhisper() {
        return [](const QString& key) { return key == QStringLiteral("whisper"); };
    }

private slots:

    // ─────────────────────────────────────────────────────────────────────────
    // Recomendação por vendor (sem override) — o coração da R1.4.
    // ─────────────────────────────────────────────────────────────────────────

    // NVIDIA + sherpa compilado/registrado → o engine acelerado novo.
    void tdd_recomendarNvidiaComSherpa_whisperSherpa() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Nvidia, ambosDisponiveis()),
                 QStringLiteral("whisper-sherpa"));
    }

    // AMD → whisper.cpp/Vulkan (já cobre AMD); NUNCA sherpa (CUDA-only).
    void tdd_recomendarAmd_whisper() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Amd, ambosDisponiveis()),
                 QStringLiteral("whisper"));
    }

    // Intel → whisper.cpp/Vulkan.
    void tdd_recomendarIntel_whisper() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Intel, ambosDisponiveis()),
                 QStringLiteral("whisper"));
    }

    // Sem GPU (CPU) → whisper.cpp (leve em CPU); sherpa-CUDA não tem o que acelerar.
    void tdd_recomendarSemGpu_whisper() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Nenhum, ambosDisponiveis()),
                 QStringLiteral("whisper"));
    }

    // Vendor desconhecido (GPU exótica, ex. ARM/Qualcomm) → whisper (fail-safe:
    // só a NVIDIA tem o caminho CUDA do sherpa).
    void tdd_recomendarVendorDesconhecido_whisper() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Outro, ambosDisponiveis()),
                 QStringLiteral("whisper"));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // C4 — NUNCA recomendar engine não-compilado/não-registrado.
    // ─────────────────────────────────────────────────────────────────────────

    // NVIDIA mas sherpa NÃO disponível (build sem WITH_SHERPA_ONNX) → degrada
    // para whisper. É o C4: oferecer "whisper-sherpa" aqui faria a transcrição
    // voltar vazia em silêncio.
    void tdd_nvidiaSemSherpaCompilado_caiParaWhisper() {
        QCOMPARE(SeletorEngine::recomendarPorVendor(V::Nvidia, soWhisper()),
                 QStringLiteral("whisper"));
    }

    // ─────────────────────────────────────────────────────────────────────────
    // mapearVendor — string do DetectorGPU → enum (pura).
    // ─────────────────────────────────────────────────────────────────────────

    void tdd_mapearVendor_strings() {
        QCOMPARE(SeletorEngine::mapearVendor("NVIDIA"), V::Nvidia);
        QCOMPARE(SeletorEngine::mapearVendor("AMD"), V::Amd);
        QCOMPARE(SeletorEngine::mapearVendor("Intel"), V::Intel);
        // String vazia = sem GPU (DetectorGPU zera vendor_ em CPU).
        QCOMPARE(SeletorEngine::mapearVendor(""), V::Nenhum);
        // Case-insensitive (robustez contra variação do driver).
        QCOMPARE(SeletorEngine::mapearVendor("nvidia"), V::Nvidia);
        // Desconhecido (ex. "GPU_0x1234" do fallback do DetectorGPU) → Outro.
        QCOMPARE(SeletorEngine::mapearVendor("GPU_1234"), V::Outro);
    }

    // ─────────────────────────────────────────────────────────────────────────
    // selecionar() — política completa: override do usuário × recomendação.
    // ─────────────────────────────────────────────────────────────────────────

    // Sem override (vazio) → usa a recomendação por vendor.
    void tdd_selecionar_semOverride_usaRecomendacao() {
        const auto r = SeletorEngine::selecionar(/*override=*/"", V::Nvidia, ambosDisponiveis());
        QCOMPARE(r.engine, QStringLiteral("whisper-sherpa"));
        QVERIFY2(!r.overrideRespeitado, "sem override não há escolha consciente a respeitar");
        QVERIFY2(!r.overrideInadequado, "sem override não há inadequação a sinalizar");
    }

    // Override EXPLÍCITO em engine existente → RESPEITADO mesmo que diferente da
    // recomendação. (Líder: não sobrescrever escolha consciente do usuário.)
    void tdd_selecionar_overrideExplicitoRespeitado() {
        // Usuário força "whisper" numa NVIDIA (recomendação seria sherpa).
        const auto r =
            SeletorEngine::selecionar(/*override=*/"whisper", V::Nvidia, ambosDisponiveis());
        QCOMPARE(r.engine, QStringLiteral("whisper"));
        QVERIFY2(r.overrideRespeitado, "override em engine existente deve ser respeitado");
    }

    // Override em engine existente PORÉM inadequado ao hardware → respeita, mas
    // marca overrideInadequado (a Foundation loga um aviso, não troca).
    void tdd_selecionar_overrideInadequadoSinalizado() {
        // Usuário força "whisper-sherpa" (CUDA) numa máquina AMD: existe (compilado)
        // mas é inadequado — sherpa é CUDA-only, vai cair pra CPU. Respeita + avisa.
        const auto r =
            SeletorEngine::selecionar(/*override=*/"whisper-sherpa", V::Amd, ambosDisponiveis());
        QCOMPARE(r.engine, QStringLiteral("whisper-sherpa"));
        QVERIFY2(r.overrideRespeitado, "override existente é respeitado");
        QVERIFY2(r.overrideInadequado, "sherpa-CUDA em AMD deve ser sinalizado como inadequado");
    }

    // sherpa em NVIDIA NÃO é inadequado (é exatamente o caminho acelerado).
    void tdd_selecionar_sherpaEmNvidiaNaoInadequado() {
        const auto r =
            SeletorEngine::selecionar(/*override=*/"whisper-sherpa", V::Nvidia, ambosDisponiveis());
        QCOMPARE(r.engine, QStringLiteral("whisper-sherpa"));
        QVERIFY2(r.overrideRespeitado, "override existente respeitado");
        QVERIFY2(!r.overrideInadequado, "sherpa em NVIDIA é o caminho correto, não inadequado");
    }

    // Override em engine INEXISTENTE (ex. usuário tem "whisper-sherpa" gravado mas
    // o build atual não compilou sherpa) → IGNORA o override e cai na recomendação
    // por vendor. NUNCA seleciona engine que o registry não tem (C4 + fail-safe).
    void tdd_selecionar_overrideInexistente_caiNaRecomendacao() {
        const auto r =
            SeletorEngine::selecionar(/*override=*/"whisper-sherpa", V::Amd, soWhisper());
        QCOMPARE(r.engine, QStringLiteral("whisper")); // recomendação AMD
        QVERIFY2(!r.overrideRespeitado, "override em engine inexistente NÃO pode ser respeitado");
    }

    // Override "auto" (sentinela de automático) é tratado como SEM override →
    // recomendação por vendor. Robustez contra um valor de UI futura.
    void tdd_selecionar_overrideAuto_usaRecomendacao() {
        const auto r =
            SeletorEngine::selecionar(/*override=*/"auto", V::Nvidia, ambosDisponiveis());
        QCOMPARE(r.engine, QStringLiteral("whisper-sherpa"));
        QVERIFY2(!r.overrideRespeitado, "'auto' não é uma escolha consciente de engine");
    }
};

QTEST_MAIN(TestSeletorEngine)
#include "test_seletor_engine.moc"
