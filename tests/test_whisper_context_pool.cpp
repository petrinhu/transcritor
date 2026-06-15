// tests/test_whisper_context_pool.cpp
#include "backend/motor_whisper.hpp" // OVERHEAD_INFERENCIA_MB (ID-307)
#include "backend/whisper_context_pool.hpp"
#include <QtTest/QtTest>

class WhisperContextPoolTest : public QObject {
    Q_OBJECT

private slots:

    void tdd_capacidadeRefleteContextosInjetados() {
        WhisperContextPool pool({nullptr, nullptr});
        QCOMPARE(pool.capacidade(), 2);
    }

    void tdd_acquireRetornaGuardValido() {
        WhisperContextPool pool({nullptr});
        auto guard = pool.acquire(100);
        QVERIFY(guard.has_value());
    }

    void tdd_acquireEsgotaPool() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        QCOMPARE(pool.disponivel(), 0);
    }

    void tdd_releaseDevolveSlotsAoPool() {
        WhisperContextPool pool({nullptr});
        {
            auto guard = pool.acquire(100);
            QVERIFY(guard.has_value());
            QCOMPARE(pool.disponivel(), 0);
        }
        QCOMPARE(pool.disponivel(), 1);
    }

    void tdd_timeoutRetornaNullopt() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        auto g2 = pool.acquire(1);
        QVERIFY(!g2.has_value());
    }

    void tdd_marcarDoenteAposentaSemCrash() {
        // ID-305: marcarDoente() → liberarSlot(saudavel=false). NÃO faz whisper_free nem
        // recria o contexto (ambos crashavam sob OOM de VRAM). O slot é APOSENTADO:
        // capacidade() permanece, disponivel() cai, slot não é reenfileirado.
        WhisperContextPool pool({nullptr});
        {
            auto guard = pool.acquire(100);
            QVERIFY(guard.has_value());
            guard->marcarDoente();
        }
        QCOMPARE(pool.capacidade(), 1);
        QCOMPARE(pool.disponivel(), 0); // Slot permanentemente retirado
        auto g2 = pool.acquire(1);
        QVERIFY(!g2.has_value()); // Timeout: nenhum slot saudável disponível
    }

    // ID-305: liberar um slot doente com contexto nullptr injetado NÃO crasha — reproduz
    // o caminho ~ContextGuard → liberarSlot do coredump, sem tocar whisper_free.
    void tdd_liberarSlotDoenteNaoCrasha() {
        WhisperContextPool pool({nullptr, nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        g1->marcarDoente();
        g1.reset(); // ~ContextGuard → liberarSlot(saudavel=false) — não pode segfaultar
        QCOMPARE(pool.disponivel(), 1); // o outro slot saudável continua disponível
        QCOMPARE(pool.capacidade(), 2);
    }

    // ID-305: todos os slots adoecidos → saudavel()==false (motor passa a retornar nullopt).
    void tdd_todosSlotsDoentesPoolFicaInsalubre() {
        WhisperContextPool pool({nullptr});
        auto g = pool.acquire(100);
        QVERIFY(g.has_value());
        g->marcarDoente();
        g.reset();
        QVERIFY(!pool.saudavel()); // nenhum slot saudável
        QCOMPARE(pool.disponivel(), 0);
    }

    void tdd_moveGuardNaoDoubleRelease() {
        WhisperContextPool pool({nullptr});
        auto g1 = pool.acquire(100);
        QVERIFY(g1.has_value());
        auto g2 = std::move(g1);
        QVERIFY(g2.has_value());
        QCOMPARE(pool.disponivel(), 0);
        g2.reset();
        QCOMPARE(pool.disponivel(), 1);
    }

    // ID-307: cada slot custa modelo_mb + OVERHEAD_INFERENCIA_MB (cópia do modelo +
    // buffers de inferência por contexto), NÃO só o tamanho do modelo. A fórmula antiga
    // (vram/modelo)*0.8 subestimava e criava slots demais → OOM de VRAM → SIGSEGV.
    void tdd_calcularCapacidadeVram() {
        // ID-313: OVERHEAD_INFERENCIA_MB é deprecado para decisão GPU-vs-CPU, mas o
        // pool ainda o usa como cota FIXA conservadora por slot (capacidade). Uso
        // intencional → silencia a deprecação aqui.
        QT_WARNING_PUSH
        QT_WARNING_DISABLE_DEPRECATED
        constexpr int OVH = MotorWhisper::OVERHEAD_INFERENCIA_MB; // 1500
        QT_WARNING_POP
        // 6000MB / (3000+1500)=4500 → floor 1.33 = 1 slot
        QCOMPARE(WhisperContextPool::calcularCapacidade(6000, 3000), 1);
        // 9000MB / 4500 = 2 slots exatos
        QCOMPARE(WhisperContextPool::calcularCapacidade(9000, 3000), 2);
        // 1000MB: nem 1 slot cabe matematicamente → clamp mínimo 1 (o MotorWhisper já
        // teria caído pra CPU via avaliarModeloNaGpu antes de chegar aqui em GPU).
        QCOMPARE(WhisperContextPool::calcularCapacidade(1000, 3000), 1);
        // 30000MB / 4500 = 6 → clamp máximo 4
        QCOMPARE(WhisperContextPool::calcularCapacidade(30000, 3000), 4);

        // ── Regressão do crash da RTX 3050 (4GB) ────────────────────────────────────
        // medium (1533MB): 4096 / (1533+1500)=3033 → floor 1.35 = 1 slot (ANTES dava 2 → OOM)
        QCOMPARE(WhisperContextPool::calcularCapacidade(4096, 1533), 1);
        // small (500MB): 4096 / (500+1500)=2000 → floor 2.04 = 2 slots (cabem com folga)
        QCOMPARE(WhisperContextPool::calcularCapacidade(4096, 500), 2);
        // large-v3 (3094MB) em 4GB: nem o modelo+overhead cabe → clamp 1 (MotorWhisper
        // já forçou CPU via avaliarModeloNaGpu==PrecisaCpu; aqui só provamos o piso).
        QCOMPARE(WhisperContextPool::calcularCapacidade(4096, 3094), 1);
        // 8GB com medium → mais slots: 8192 / 3033 → floor 2.7 = 2
        QCOMPARE(WhisperContextPool::calcularCapacidade(8192, 1533), 2);

        // Invariante central: a capacidade calculada NUNCA estoura a VRAM —
        // n * (modelo + overhead) <= vram (exceto quando clampado ao piso 1).
        for (int vram : {2048, 4096, 6144, 8192, 12288, 24576}) {
            for (int modelo : {142, 500, 1533, 3094}) {
                const int n = WhisperContextPool::calcularCapacidade(vram, modelo);
                QVERIFY(n >= 1 && n <= 4);
                if (n > 1) {
                    // Acima do piso: a soma DEVE caber fisicamente na VRAM.
                    QVERIFY(n * (modelo + OVH) <= vram);
                }
            }
        }
    }
};

QTEST_MAIN(WhisperContextPoolTest)
#include "test_whisper_context_pool.moc"
