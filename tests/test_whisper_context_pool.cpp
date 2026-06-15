// tests/test_whisper_context_pool.cpp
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

    void tdd_calcularCapacidadeVram() {
        QCOMPARE(WhisperContextPool::calcularCapacidade(6000, 3000), 1);
        QCOMPARE(WhisperContextPool::calcularCapacidade(8000, 3000), 2);
        QCOMPARE(WhisperContextPool::calcularCapacidade(1000, 3000), 1);
        QCOMPARE(WhisperContextPool::calcularCapacidade(20000, 3000), 4);
    }
};

QTEST_MAIN(WhisperContextPoolTest)
#include "test_whisper_context_pool.moc"
