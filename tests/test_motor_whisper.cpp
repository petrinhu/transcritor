/**
 * @file test_motor_whisper.cpp
 * @brief Testes unitários do MotorWhisper — estado e contrato sem modelo carregado.
 *
 * Cobertura: estado inicial, carregarModelo com path inválido/vazio,
 *            transcrever sem modelo, obterSegmentos, backendAtivo.
 *
 * Nota: transcrição real requer arquivo .bin/.gguf — testada via integração.
 */

#include <QtTest>
#include "backend/motor_whisper.hpp"

class TestMotorWhisper : public QObject {
    Q_OBJECT

private slots:

    // ─── Estado inicial ───────────────────────────────────────────────────────

    void testeEstadoInicial() {
        MotorWhisper motor;
        QVERIFY(!motor.modeloCarregado());
    }

    void testeSegmentosIniciaisVazios() {
        MotorWhisper motor;
        QVERIFY(motor.obterSegmentos().empty());
    }

    // ─── carregarModelo ───────────────────────────────────────────────────────

    void testeCarregarModeloCaminhoVazio() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo(""));
        QVERIFY(!motor.modeloCarregado());
    }

    void testeCarregarModeloCaminhoInexistente() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo("/nonexistent/path/model.bin"));
        QVERIFY(!motor.modeloCarregado());
    }

    void testeCarregarModeloExtensaoErrada() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo("/tmp/fake_model.txt"));
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── descarregarModelo ────────────────────────────────────────────────────

    void testeDescarregarSemModeloNaoCrasha() {
        MotorWhisper motor;
        motor.descarregarModelo(); // Sem modelo carregado → não deve crashar
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── transcrever ─────────────────────────────────────────────────────────

    void testeTranscricaoSemModelo() {
        MotorWhisper motor;
        std::vector<float> audio(16000, 0.0f);
        auto resultado = motor.transcrever(audio);
        QVERIFY(!resultado.has_value());
    }

    void testeTranscricaoAudioVazioSemModelo() {
        MotorWhisper motor;
        auto resultado = motor.transcrever({});
        QVERIFY(!resultado.has_value());
    }

    // ─── obterSegmentos ───────────────────────────────────────────────────────

    void testeSegmentosSemModeloVazios() {
        MotorWhisper motor;
        auto segs = motor.obterSegmentos();
        QVERIFY(segs.empty());
    }

    // ─── definirPromptInicial ─────────────────────────────────────────────────

    void testeDefinirPromptNaoCrasha() {
        MotorWhisper motor;
        // Definir prompt sem modelo carregado não deve crashar
        motor.definirPromptInicial("Transcrição de consulta médica em PT-BR");
        QVERIFY(true);
    }

    void testeDefinirPromptVazioNaoCrasha() {
        MotorWhisper motor;
        motor.definirPromptInicial("");
        QVERIFY(true);
    }

    // ─── backendAtivo ─────────────────────────────────────────────────────────

    void testeBackendAtivoValido() {
        MotorWhisper motor;
        QString backend = motor.backendAtivo();
        // Deve conter um dos tokens de backend válidos (o nome completo inclui o vendor)
        bool valido = backend.contains("CPU") || backend.contains("CUDA")
                   || backend.contains("Vulkan") || backend.contains("Metal");
        QVERIFY2(valido, qPrintable("Backend inválido: " + backend));
    }

    void testeBackendAtivoNaoVazio() {
        MotorWhisper motor;
        QVERIFY(!motor.backendAtivo().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestMotorWhisper)
#include "test_motor_whisper.moc"
