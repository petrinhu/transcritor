// tests/test_whisper_context_pool.cpp
#include <QtTest/QtTest>
#include "backend/whisper_context_pool.hpp"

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

    void tdd_marcarDoenteRecriaSemCrash() {
        // Injected nullptr contexts: marcarDoente() → liberarSlot with saudavel_flag=false
        // → tentativa de recriação falha (modelo_path_ vazio) → ctx = nullptr
        // → slot não enqueued (saudavel = false) → slot permanentemente aposentado
        WhisperContextPool pool({nullptr});
        {
            auto guard = pool.acquire(100);
            QVERIFY(guard.has_value());
            guard->marcarDoente();
        }
        QCOMPARE(pool.capacidade(), 1);
        QCOMPARE(pool.disponivel(), 0);  // Slot permanentemente retirado
        auto g2 = pool.acquire(1);
        QVERIFY(!g2.has_value());  // Timeout: nenhum slot saudável disponível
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
