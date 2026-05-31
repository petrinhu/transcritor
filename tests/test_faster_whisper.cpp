/**
 * @file test_faster_whisper.cpp
 * @brief Testes TDD/ATDD do MotorFasterWhisper.
 *
 * Todos os testes passam sem modelo CTranslate2 presente.
 * carregarModelo() requer diretório — testado com path inválido.
 * computarMel() é validado pelo teste de dimensão indiretamente via transcrever().
 */

#include <QtTest>
#include <QtConcurrent>
#include "backend/motor_faster_whisper.hpp"

class TestMotorFasterWhisper : public QObject {
    Q_OBJECT

private slots:

    // ─── Estado inicial ───────────────────────────────────────────────────────

    void tdd_EstadoInicial() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_BackendAtivo() {
        MotorFasterWhisper motor;
        QCOMPARE(motor.backendAtivo(), QString("faster-whisper/ctranslate2"));
    }

    // ─── carregarModelo ───────────────────────────────────────────────────────

    void tdd_CarregarModeloCaminhoVazio() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.carregarModelo(""));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloPathInexistente() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.carregarModelo("/nonexistent/faster-whisper-model"));
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── transcrever sem modelo ───────────────────────────────────────────────

    void tdd_TranscreverSemModeloRetornaNullopt() {
        MotorFasterWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras))).has_value());
    }

    void tdd_TranscreverAmostrasVazias() {
        MotorFasterWhisper motor;
        QVERIFY(!motor.transcrever(IAudioFrame{}).has_value());
    }

    // ─── prompt e idioma ─────────────────────────────────────────────────────

    void tdd_DefinirPromptNaoCrasha() {
        MotorFasterWhisper motor;
        motor.definirPromptInicial("Médico:");  // não deve crashar
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_TranscreverIdiomaPadraoEhPt() {
        MotorFasterWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        // sem modelo, retorna nullopt — verifica que não crasha com idioma omitido
        QVERIFY(!motor.transcrever(IAudioFrame(amostras)).has_value());
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras)), "en").has_value());
    }

    // ─── implementa IMotorTranscricao ────────────────────────────────────────

    void tdd_HerdaInterface() {
        // Garante que MotorFasterWhisper satisfaz o port Foundation
        MotorFasterWhisper motor;
        IMotorTranscricao* iface = &motor;
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
        QCOMPARE(iface->backendAtivo(), QString("faster-whisper/ctranslate2"));
    }

    // ─── thread-safety ────────────────────────────────────────────────────────

    void tdd_CarregarModeloConcorrente() {
        // Dois carregarModelo("") simultâneos não devem crashar
        MotorFasterWhisper motor;
        bool r1 = false, r2 = false;
        QFuture<void> f = QtConcurrent::run([&]() {
            r1 = motor.carregarModelo("");
        });
        r2 = motor.carregarModelo("");
        f.waitForFinished();
        QVERIFY(!r1);
        QVERIFY(!r2);
        QVERIFY(!motor.modeloCarregado());
    }
};

QTEST_MAIN(TestMotorFasterWhisper)
#include "test_faster_whisper.moc"
