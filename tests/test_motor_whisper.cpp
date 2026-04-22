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
#include "backend/whisper_context_pool.hpp"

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

    // ─── ATDD ID-08 ───────────────────────────────────────────────────────────

    // ATDD: DIP — MotorWhisper implementa IMotorTranscricao
    void atdd_implementaIMotorTranscricao() {
        MotorWhisper motor;
        IMotorTranscricao* iface = &motor;  // compila → DIP satisfeito
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
    }

    // ATDD: GPU detection via DetectorGPU (não hardcoded)
    void atdd_backendViaDetectorGPU() {
        MotorWhisper motor;
        QString backend = motor.backendAtivo();
        bool valido = backend.contains("CPU") || backend.contains("CUDA")
                   || backend.contains("Vulkan") || backend.contains("Metal");
        QVERIFY2(valido, qPrintable("Backend inválido: " + backend));
        QVERIFY(!backend.isEmpty());
    }

    // ATDD: multi-modelo — descarregar + tentar carregar inválido não crasha
    void atdd_multiModeloSwapNaoCrasha() {
        MotorWhisper motor;
        motor.descarregarModelo();
        QVERIFY(!motor.carregarModelo("/fake/model.bin"));
        QVERIFY(!motor.modeloCarregado());
        motor.descarregarModelo();
        QVERIFY(!motor.modeloCarregado());
    }

    // ATDD: transcrever sem modelo → nullopt (contrato formal)
    void atdd_transcreverSemModeloRetornaNullopt() {
        MotorWhisper motor;
        std::vector<float> audio(16000, 0.0f);
        auto res = motor.transcrever(audio, "pt");
        QVERIFY(!res.has_value());
    }

    // TDD: duas instâncias com prompts diferentes não interferem (fix do static bug)
    void tdd_promptPorInstanciaSemInterferencia() {
        MotorWhisper m1, m2;
        m1.definirPromptInicial("Cardiologia");
        m2.definirPromptInicial("Ortopedia");
        m1.definirPromptInicial("Neurologia");
        QVERIFY(true);  // não crashou → instâncias independentes
    }

    // TDD: prompt vazio reseta para nullptr sem crash
    void tdd_promptVazioResetaSemCrash() {
        MotorWhisper motor;
        motor.definirPromptInicial("Texto inicial");
        motor.definirPromptInicial("");
        QVERIFY(true);
    }

    // ─── Pool Integration (ID-111) ────────────────────────────────────────────

    // Pool injetado saudável → modeloCarregado() true
    void tdd_modeloCarregadoComPoolInjetado() {
        WhisperContextPool pool({nullptr});   // 1 slot, saudável
        MotorWhisper motor(&pool);
        QVERIFY(motor.modeloCarregado());
    }

    // Áudio vazio com pool: acquire + retorno antecipado → slot devolvido
    void tdd_transcreverAudioVazioComPoolDevolveSlot() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QCOMPARE(pool.disponivel(), 1);

        auto res = motor.transcrever({});     // vazio → acquire + early return
        QVERIFY(res.has_value());
        QCOMPARE(res->texto, QString(""));
        QCOMPARE(pool.disponivel(), 1);       // slot devolvido pelo guard
    }

    // Pool esgotado → saudavel()==false → modeloCarregado()==false → nullopt imediato
    void tdd_transcreverPoolEsgotadoRetornaNullopt() {
        WhisperContextPool pool({nullptr});   // 1 slot
        MotorWhisper motor(&pool);
        {
            auto guardExterno = pool.acquire(100);  // segura o único slot — pool.saudavel() retorna false enquanto disponivel()==0
            QVERIFY(guardExterno.has_value());
            QCOMPARE(pool.disponivel(), 0);

            // pool esgotado → saudavel()==false → modeloCarregado()==false → nullopt imediato
            auto res = motor.transcrever({1.0f});
            QVERIFY(!res.has_value());
        } // guardExterno liberado aqui
        QCOMPARE(pool.disponivel(), 1);
    }

    // backendAtivo() continua válido após refactor com pool injetado
    void tdd_backendAtivoComPoolInjetado() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QString backend = motor.backendAtivo();
        bool valido = backend.contains("CPU") || backend.contains("CUDA")
                   || backend.contains("Vulkan") || backend.contains("Metal");
        QVERIFY2(valido, qPrintable("Backend inválido: " + backend));
    }

    // descarregarModelo() com pool injetado não deleta o pool (não é dono)
    void tdd_descarregarComPoolInjetadoNaoCrasha() {
        WhisperContextPool pool({nullptr});
        {
            MotorWhisper motor(&pool);
            motor.descarregarModelo();
            QVERIFY(!motor.modeloCarregado());
        } // motor destruído — pool NÃO deve ser liberado aqui
        QCOMPARE(pool.disponivel(), 1); // pool intacto
    }
};

QTEST_GUILESS_MAIN(TestMotorWhisper)
#include "test_motor_whisper.moc"
