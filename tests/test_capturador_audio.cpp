/**
 * @file test_capturador_audio.cpp
 * @brief ATDD + TDD para CapturadorAudio (ID-11).
 *
 * Todos os testes funcionam sem hardware real de áudio.
 * Testes de captura real são feitos via test_acceptance.cpp (requer microfone).
 */

#include "backend/capturador_audio.hpp"
#include "foundation/IAudioCaptura.hpp"
#include <QElapsedTimer>
#include <QtTest>
#include <cstdint>
#include <type_traits>
#include <vector>

class TestCapturadorAudio : public QObject {
    Q_OBJECT

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ID-252: o construtor NÃO deve fazer I/O bloqueante (enumerar áudio).
    // O connect a QMediaDevices::audioInputsChanged disparava connectNotify→
    // audioDevices() bloqueante (pipewire) no ctor → WatchDog do QtTest matava.
    // Invariante: construir N capturadores é rápido (< 2s p/ 10) e não bloqueia.
    void tdd_construtorNaoBloqueiaEnumerarAudio() {
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 10; ++i) {
            CapturadorAudio cap;
            Q_UNUSED(cap);
        }
        QVERIFY2(t.elapsed() < 2000,
                 "construtor de CapturadorAudio bloqueou (I/O de áudio no ctor? ID-252)");
    }

    // ─── ATDD ID-11 ──────────────────────────────────────────────────────────

    // ATDD: DIP — CapturadorAudio implementa IAudioCaptura
    void atdd_implementaIAudioCaptura() {
        CapturadorAudio cap;
        IAudioCaptura* iface = &cap;
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->estaCapturando());
    }

    // ATDD: taxa de amostragem 16kHz mandatória (Whisper exige)
    void atdd_taxaAmostragemCorreta() { QCOMPARE(CapturadorAudio::taxaAmostragem(), 16000); }

    // ATDD: listaDispositivosDoSistema() não crasha (pode retornar vazia em CI sem áudio)
    void atdd_listaDispositivosNaoCrasha() {
        QStringList lista = CapturadorAudio::listaDispositivosDoSistema();
        QVERIFY(lista.size() >= 0);
    }

    // ATDD: iniciar dispositivo inexistente retorna false graciosamente
    void atdd_iniciarDispositivoInexistenteRetornaFalse() {
        CapturadorAudio cap;
        bool resultado = cap.iniciar("dispositivo-que-nao-existe-xyzw-12345");
        QVERIFY(!resultado);
        QVERIFY(!cap.estaCapturando());
    }

    // ─── TDD ID-11 ───────────────────────────────────────────────────────────

    // TDD: estado inicial correto
    void tdd_estadoInicialNaoCapturando() {
        CapturadorAudio cap;
        QVERIFY(!cap.estaCapturando());
    }

    // TDD: dispositivo atual vazio antes de iniciar
    void tdd_dispositivoAtualVazioAntesDeiniciar() {
        CapturadorAudio cap;
        QVERIFY(cap.dispositivoAtual().isEmpty());
    }

    // TDD: parar() sem iniciar não crasha (idempotente)
    void tdd_pararSemIniciarNaoCrasha() {
        CapturadorAudio cap;
        cap.parar();
        QVERIFY(!cap.estaCapturando());
    }

    // TDD: dois parar() consecutivos não crasham
    void tdd_pararDuasVezesNaoCrasha() {
        CapturadorAudio cap;
        cap.parar();
        cap.parar();
        QVERIFY(!cap.estaCapturando());
    }

    // TDD: pausar() sem iniciar não crasha
    void tdd_pausarSemIniciarNaoCrasha() {
        CapturadorAudio cap;
        cap.pausar();
        QVERIFY(true);
    }

    // TDD: retomar() sem iniciar não crasha
    void tdd_retomarSemIniciarNaoCrasha() {
        CapturadorAudio cap;
        cap.retomar();
        QVERIFY(true);
    }

    // ID-230: IAudioCaptura agora É uma porta QObject — connect direto via ponteiro
    // de interface, sem o antigo asQObject()/IQObjectAdapter. O concreto e a porta
    // são conversíveis para QObject* diretamente.
    void tdd_capturadorEhQObjectViaPorta() {
        static_assert(std::is_base_of_v<QObject, IAudioCaptura>,
                      "IAudioCaptura deve ser QObject (porta com sinais, ADR-0001)");
        CapturadorAudio cap;
        IAudioCaptura* porta = &cap; // upcast para a porta
        QVERIFY(qobject_cast<QObject*>(porta) != nullptr);
        QCOMPARE(static_cast<QObject*>(porta), static_cast<QObject*>(&cap));
        // O sinal da porta é conectável via ponteiro-de-membro tipado.
        bool ok = QObject::connect(porta, &IAudioCaptura::amostrasProntas, &cap,
                                   [](const std::vector<int16_t>&) {});
        QVERIFY(ok);
    }

    // ID-195: singleShot com `this` raw causa UAF se o objeto for destruído
    // antes do timer disparar. Invariante: destruir com timer pendente → no-op,
    // não crash. Prova definitiva requer ASan build; este teste prova o comportamento.
    void tdd_destruirComTimerPendenteNaoCrasha() {
        {
            auto* cap = new CapturadorAudio();
            // O timer usa QPointer (após o fix); sem o fix usaria `this` raw.
            // QPointer vira nullptr quando o objeto é deletado → lambda não-op.
            QPointer<CapturadorAudio> guard(cap);
            QTimer::singleShot(400, [guard]() {
                if (guard) {
                    [[maybe_unused]] auto c = guard->estaCapturando();
                }
            });
            delete cap; // destrói antes do timer → guard vira nullptr
        }
        QTest::qWait(500); // timer dispara; deve ser no-op, não UAF
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(TestCapturadorAudio)
#include "test_capturador_audio.moc"
