/**
 * @file test_thread_pool.cpp
 * @brief Testes de concorrencia comportamental do ThreadPool (ID-197)
 *
 * Camada: Middleware
 * Cobertura: execucao de tarefa unica, paralelismo N-tarefas, drenagem no
 *            destrutor sem deadlock, propagacao de valor via future e prova
 *            de capacidade maxima (N workers correndo de fato em paralelo).
 *
 * Sem TSan: testa correcao comportamental.
 * Para verificacao formal de UB, buildar com -fsanitize=thread (ver devops-sre).
 *
 * Nota de robustez: os slots que dependem de paralelismo usam wait com timeout
 * de guarda; se o pool nao paralelizar (regressao), o teste FALHA por assert
 * dentro do timeout em vez de travar o ctest indefinidamente.
 */

#include <QtTest>
#include <QElapsedTimer>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <mutex>
#include <thread>
#include <vector>

#include "middleware/thread_pool.hpp"

using namespace std::chrono_literals;

class TestThreadPool : public QObject {
    Q_OBJECT

private slots:

    // ─── Execucao de tarefa unica ─────────────────────────────────────────────

    void tdd_executarUnicaTarefa() {
        // arrange
        ThreadPool pool(2);
        std::atomic<bool> executou{false};

        // act
        std::future<void> fut = pool.enqueue([&executou]() {
            executou.store(true);
        });

        // assert: future resolve dentro do orcamento de tempo
        const std::future_status status = fut.wait_for(2s);
        QCOMPARE(status, std::future_status::ready);
        fut.get();  // propaga eventual excecao
        QVERIFY(executou.load());
    }

    // ─── Paralelismo: N tarefas, cada uma executa exatamente 1x ───────────────

    void tdd_executarNTarefasParalelas() {
        // arrange
        constexpr int kN = 8;
        ThreadPool pool(4);
        std::atomic<int> contador{0};

        // act: enfileira N tarefas que incrementam o contador atomico
        std::vector<std::future<void>> futuros;
        futuros.reserve(kN);
        for (int i = 0; i < kN; ++i) {
            futuros.push_back(pool.enqueue([&contador]() {
                contador.fetch_add(1, std::memory_order_relaxed);
            }));
        }

        // sincroniza: aguarda todas concluirem
        for (auto& f : futuros) {
            QCOMPARE(f.wait_for(2s), std::future_status::ready);
            f.get();
        }

        // assert: cada tarefa rodou exatamente 1x (sem perda, sem duplicacao)
        QCOMPARE(contador.load(), kN);
    }

    // ─── Destrutor nao trava com tarefas pendentes ────────────────────────────

    void tdd_semDeadlockNoDestrutor() {
        // O destrutor drena a fila (graceful shutdown): seta parado_, notifica
        // e da join nos workers, que processam o que sobrou antes de sair.
        // Aqui provamos que esse caminho TERMINA — nao trava — mesmo deixando
        // tarefas lentas pendentes e destruindo o pool sem chamar get().
        QElapsedTimer cronometro;
        cronometro.start();

        std::atomic<int> concluidas{0};
        {
            ThreadPool pool(4);
            std::vector<std::future<void>> futuros;
            futuros.reserve(4);
            for (int i = 0; i < 4; ++i) {
                futuros.push_back(pool.enqueue([&concluidas]() {
                    std::this_thread::sleep_for(50ms);
                    concluidas.fetch_add(1, std::memory_order_relaxed);
                }));
            }
            // sai do escopo SEM dar get(): forca o destrutor a lidar com pendencias
        }

        // assert: se chegou aqui, o destrutor retornou (sem deadlock)
        const qint64 decorridoMs = cronometro.elapsed();
        QVERIFY2(decorridoMs <= 5000,
                 qPrintable(QStringLiteral("Destrutor demorou %1ms (esperado <= 5000ms)")
                                .arg(decorridoMs)));
        // graceful drain: as 4 tarefas foram executadas antes do shutdown
        QCOMPARE(concluidas.load(), 4);
    }

    // ─── Future propaga o valor de retorno corretamente ───────────────────────

    void tdd_futureValorCorreto() {
        // arrange
        ThreadPool pool(2);

        // act
        std::future<int> fut = pool.enqueue([]() -> int {
            return 42;
        });

        // assert
        QCOMPARE(fut.wait_for(2s), std::future_status::ready);
        QCOMPARE(fut.get(), 42);
    }

    // ─── Capacidade maxima: N tarefas correm SIMULTANEAMENTE ──────────────────

    void tdd_capacidadeMaxima() {
        // Prova de paralelismo real via barreira: N tarefas incrementam um
        // contador e bloqueiam ate o contador == N. Isso so destrava se as N
        // tarefas estiverem em execucao AO MESMO TEMPO (uma fila serial nunca
        // atingiria N concorrentes e o wait estouraria o timeout -> FALHA).
        constexpr int kN = 4;
        ThreadPool pool(kN);

        std::mutex mtx;
        std::condition_variable cv;
        int emExecucao = 0;
        int atingiramBarreira = 0;

        std::vector<std::future<void>> futuros;
        futuros.reserve(kN);
        for (int i = 0; i < kN; ++i) {
            futuros.push_back(pool.enqueue([&]() {
                std::unique_lock<std::mutex> lock(mtx);
                ++emExecucao;
                cv.notify_all();
                // espera ate que TODAS as N tarefas tenham chegado aqui;
                // timeout de guarda evita travar o ctest se faltar paralelismo
                const bool todasChegaram =
                    cv.wait_for(lock, 3s, [&]() { return emExecucao >= kN; });
                if (todasChegaram) {
                    ++atingiramBarreira;
                }
            }));
        }

        for (auto& f : futuros) {
            QCOMPARE(f.wait_for(5s), std::future_status::ready);
            f.get();
        }

        // assert: as N tarefas observaram emExecucao == N simultaneamente
        std::unique_lock<std::mutex> lock(mtx);
        QCOMPARE(atingiramBarreira, kN);
        QCOMPARE(pool.tamanho(), static_cast<size_t>(kN));
    }
};

QTEST_GUILESS_MAIN(TestThreadPool)
#include "test_thread_pool.moc"
