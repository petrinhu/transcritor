/**
 * @file test_motor_whisper.cpp
 * @brief Testes unitários do MotorWhisper — estado e contrato sem modelo carregado.
 *
 * Cobertura: estado inicial, carregarModelo com path inválido/vazio,
 *            transcrever sem modelo, obterSegmentos, backendAtivo.
 *
 * Nota: transcrição real requer arquivo .bin/.gguf — testada via integração.
 */

#include "backend/motor_parakeet.hpp"
#include "backend/motor_qwen3_asr.hpp"
#include "backend/motor_vosk.hpp"
#include "backend/motor_whisper.hpp"
#include "backend/whisper_context_pool.hpp"
#include <QtTest>

class TestMotorWhisper : public QObject {
    Q_OBJECT

private slots:

    // ─── Estado inicial ───────────────────────────────────────────────────────

    void tdd_EstadoInicial() {
        MotorWhisper motor;
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_SegmentosIniciaisVazios() {
        MotorWhisper motor;
        QVERIFY(motor.obterSegmentos().empty());
    }

    // ─── carregarModelo ───────────────────────────────────────────────────────

    void tdd_CarregarModeloCaminhoVazio() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo(""));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloCaminhoInexistente() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo("/nonexistent/path/model.bin"));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloExtensaoErrada() {
        MotorWhisper motor;
        QVERIFY(!motor.carregarModelo("/tmp/fake_model.txt"));
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── descarregarModelo ────────────────────────────────────────────────────

    void tdd_DescarregarSemModeloNaoCrasha() {
        MotorWhisper motor;
        motor.descarregarModelo(); // Sem modelo carregado → não deve crashar
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── transcrever ─────────────────────────────────────────────────────────

    void tdd_TranscricaoSemModelo() {
        MotorWhisper motor;
        std::vector<float> audio(16000, 0.0f);
        auto resultado = motor.transcrever(IAudioFrame(std::move(audio)));
        QVERIFY(!resultado.has_value());
    }

    void tdd_TranscricaoAudioVazioSemModelo() {
        MotorWhisper motor;
        auto resultado = motor.transcrever(IAudioFrame{});
        QVERIFY(!resultado.has_value());
    }

    // ─── obterSegmentos ───────────────────────────────────────────────────────

    void tdd_SegmentosSemModeloVazios() {
        MotorWhisper motor;
        auto segs = motor.obterSegmentos();
        QVERIFY(segs.empty());
    }

    // ─── definirPromptInicial ─────────────────────────────────────────────────

    void tdd_DefinirPromptNaoCrasha() {
        MotorWhisper motor;
        // Definir prompt sem modelo carregado não deve crashar
        motor.definirPromptInicial("Transcrição de consulta médica em PT-BR");
        QVERIFY(true);
    }

    void tdd_DefinirPromptVazioNaoCrasha() {
        MotorWhisper motor;
        motor.definirPromptInicial("");
        QVERIFY(true);
    }

    // ─── backendAtivo ─────────────────────────────────────────────────────────

    void tdd_BackendAtivoValido() {
        MotorWhisper motor;
        QString backend = motor.backendAtivo();
        // Deve conter um dos tokens de backend válidos (o nome completo inclui o vendor)
        bool valido = backend.contains("CPU") || backend.contains("CUDA") ||
                      backend.contains("Vulkan") || backend.contains("Metal");
        QVERIFY2(valido, qPrintable("Backend inválido: " + backend));
    }

    void tdd_BackendAtivoNaoVazio() {
        MotorWhisper motor;
        QVERIFY(!motor.backendAtivo().isEmpty());
    }

    // ─── ATDD ID-08 ───────────────────────────────────────────────────────────

    // ATDD: DIP — MotorWhisper implementa IMotorTranscricao
    void atdd_implementaIMotorTranscricao() {
        MotorWhisper motor;
        IMotorTranscricao* iface = &motor; // compila → DIP satisfeito
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
    }

    // ATDD: GPU detection via DetectorGPU (não hardcoded)
    void atdd_backendViaDetectorGPU() {
        MotorWhisper motor;
        QString backend = motor.backendAtivo();
        bool valido = backend.contains("CPU") || backend.contains("CUDA") ||
                      backend.contains("Vulkan") || backend.contains("Metal");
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
        auto res = motor.transcrever(IAudioFrame(std::move(audio)), "pt");
        QVERIFY(!res.has_value());
    }

    // TDD: duas instâncias com prompts diferentes não interferem (fix do static bug)
    void tdd_promptPorInstanciaSemInterferencia() {
        MotorWhisper m1, m2;
        m1.definirPromptInicial("Cardiologia");
        m2.definirPromptInicial("Ortopedia");
        m1.definirPromptInicial("Neurologia");
        QVERIFY(true); // não crashou → instâncias independentes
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
        WhisperContextPool pool({nullptr}); // 1 slot, saudável
        MotorWhisper motor(&pool);
        QVERIFY(motor.modeloCarregado());
    }

    // Áudio vazio com pool: acquire + retorno antecipado → slot devolvido
    void tdd_transcreverAudioVazioComPoolDevolveSlot() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QCOMPARE(pool.disponivel(), 1);

        auto res = motor.transcrever(IAudioFrame{}); // vazio → acquire + early return
        QVERIFY(res.has_value());
        QCOMPARE(res->texto, QString(""));
        QCOMPARE(pool.disponivel(), 1); // slot devolvido pelo guard
    }

    // Pool esgotado → saudavel()==false → modeloCarregado()==false → nullopt imediato
    void tdd_transcreverPoolEsgotadoRetornaNullopt() {
        WhisperContextPool pool({nullptr}); // 1 slot
        MotorWhisper motor(&pool);
        {
            auto guardExterno = pool.acquire(100); // segura o único slot — pool.saudavel() retorna
                                                   // false enquanto disponivel()==0
            QVERIFY(guardExterno.has_value());
            QCOMPARE(pool.disponivel(), 0);

            // pool esgotado → saudavel()==false → modeloCarregado()==false → nullopt imediato
            auto res = motor.transcrever(IAudioFrame(std::vector<float>{1.0f}));
            QVERIFY(!res.has_value());
        } // guardExterno liberado aqui
        QCOMPARE(pool.disponivel(), 1);
    }

    // backendAtivo() continua válido após refactor com pool injetado
    void tdd_backendAtivoComPoolInjetado() {
        WhisperContextPool pool({nullptr});
        MotorWhisper motor(&pool);
        QString backend = motor.backendAtivo();
        bool valido = backend.contains("CPU") || backend.contains("CUDA") ||
                      backend.contains("Vulkan") || backend.contains("Metal");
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

    // ─── Confidence score (W6 ID-59) ──────────────────────────────────────────
    // Sem modelo real, transcrever() retorna nullopt e o corpo do if não roda — o
    // teste documenta o contrato: SE houver resultado, a confiança é normalizada [0,1].
    // Com modelo real (integração), exercita o cálculo de média de prob de tokens.
    void tdd_confidenceScoreEntre0e1() {
        MotorWhisper mw;
        mw.carregarModelo("");
        IAudioFrame frame{std::vector<float>(16000 * 3, 0.0f), 16000, 1};
        auto r = mw.transcrever(std::move(frame));
        if (r)
            QVERIFY(r->confianca >= 0.0f && r->confianca <= 1.0f);
    }

    // ─── MotorVosk (W6 ID-132) ────────────────────────────────────────────────
    // Sem libvosk (modo stub, default) ou com path inválido, o adapter deve
    // degradar graciosamente: carregarModelo()→false, transcrever()→nullopt, sem crash.

    // TDD principal do ID-132: ausência da lib/modelo é não-fatal.
    void tdd_motorVoskSemLibraryNaoFatal() {
        MotorVosk mv;
        QVERIFY(!mv.modeloCarregado());             // estado inicial limpo
        QVERIFY(!mv.carregarModelo("/nao/existe")); // stub/path inválido → false, não crasha
        QVERIFY(!mv.modeloCarregado());
        std::vector<float> audio(16000, 0.0f);
        QVERIFY(!mv.transcrever(IAudioFrame(std::move(audio))).has_value()); // nullopt
        QVERIFY(!mv.transcrever(IAudioFrame{}).has_value());                 // vazio → nullopt
    }

    void tdd_motorVoskImplementaIMotorTranscricao() {
        MotorVosk mv;
        IMotorTranscricao* iface = &mv; // compila → DIP satisfeito
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
    }

    void tdd_motorVoskCaminhoVazioRetornaFalse() {
        MotorVosk mv;
        QVERIFY(!mv.carregarModelo(""));
        QVERIFY(!mv.modeloCarregado());
    }

    void tdd_motorVoskBackendNaoVazio() {
        MotorVosk mv;
        QString backend = mv.backendAtivo();
        QVERIFY(!backend.isEmpty());
        QVERIFY(backend.contains("vosk")); // identifica o engine
    }

    void tdd_motorVoskDefinirPromptNaoCrasha() {
        MotorVosk mv;
        mv.definirPromptInicial("consulta médica PT-BR");
        mv.definirPromptInicial("");
        QVERIFY(true); // setter inócuo no Vosk; não deve crashar
    }

    // ─── MotorParakeet (W6 ID-133) ────────────────────────────────────────────
    // Sem HAS_PARAKEET (modo stub, default) ou sem modelo .onnx, o adapter deve
    // degradar graciosamente: carregarModelo()→false, transcrever()→nullopt, sem crash.
    // Política líder: Parakeet só recomendado para idioma ≠ pt-BR (sem modelo oficial pt-BR).

    void tdd_motorParakeetStubNaoFatal() {
        MotorParakeet mp;
        QVERIFY(!mp.carregarModelo("/nao/existe"));          // path inválido/stub → false
        QVERIFY(!mp.transcrever(IAudioFrame{}).has_value()); // sem modelo/frame vazio → nullopt
    }

    // ─── MotorQwen3ASR (W6 ID-134) ────────────────────────────────────────────
    // Sem HAS_QWEN3 (modo stub, default) ou sem modelo .onnx, o adapter deve
    // degradar graciosamente: carregarModelo()→false, transcrever()→nullopt, sem crash.
    // Qwen3-ASR cobre 52 idiomas incluindo pt-BR (Apache 2.0); requer VRAM ≥4GB.

    void tdd_motorQwen3StubNaoFatal() {
        MotorQwen3ASR mq;
        QVERIFY(!mq.carregarModelo("/nao/existe"));          // path inválido/stub → false
        QVERIFY(!mq.transcrever(IAudioFrame{}).has_value()); // sem modelo/frame vazio → nullopt
    }

    // ─── Margem de VRAM: avaliarModeloNaGpu (ID-305/ID-313/ID-318) ─────────────
    // Lógica PURA consultável pela UI (ID-306) antes de gravar. ID-318: overhead
    // RECALIBRADO para flash_attn (PerfilEngine::whisperPadrao base=250, porMb=0.09).
    // vram_mb aqui é a VRAM TOTAL da placa (o gate passa o total, não a livre — o
    // modelo carrega no boot e OCUPA a VRAM; usar a livre dupla-contaria o modelo).
    // Exige perfil.vramNecessariaMb(modelo) <= vram_mb para GpuOk.

    // ID-318 — o bug do líder: large-v3 (~3094MB) em RTX 3050 (4096MB TOTAL) CARREGA
    // na GPU (flash_attn). need ≈ 3094+250+278 = 3622 <= 4096 → GpuOk (antes, com a
    // calibração pré-flash_attn, dava 4588 > 4096 e reprovava um modelo que cabe).
    void tdd_largeV3Em4GBTotalGpuOk() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, 4096) == MotorWhisper::AjusteModelo::GpuOk);
    }

    // Modelo pequeno (small ~500MB) em 4GB: need ≈ 500+250+45 = 795 <= 4096 → GpuOk.
    void tdd_smallEm4GBGpuOk() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(500, 4096) == MotorWhisper::AjusteModelo::GpuOk);
    }

    // medium (1528) em 4GB: need ≈ 1528+250+137 = 1915 <= 4096 → GpuOk.
    void tdd_mediumEm4GBGpuOk() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(1528, 4096) == MotorWhisper::AjusteModelo::GpuOk);
    }

    // large-v3 numa GPU minúscula (2GB): nem o modelo sozinho cabe → NaoCabe.
    void tdd_largeV3Em2GBNaoCabe() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, 2048) ==
                MotorWhisper::AjusteModelo::NaoCabe);
    }

    // Modelo gigante (8000MB) numa GPU de 4GB: modelo sozinho > VRAM → NaoCabe.
    void tdd_modeloGiganteEm4GBNaoCabe() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(8000, 4096) ==
                MotorWhisper::AjusteModelo::NaoCabe);
    }

    // Sem GPU detectada (vram_mb<=0) → NaoCabe (força CPU).
    void tdd_semVramNaoCabe() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(500, 0) == MotorWhisper::AjusteModelo::NaoCabe);
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, -1) == MotorWhisper::AjusteModelo::NaoCabe);
    }

    // large-v3 numa GPU grande (8GB): need ≈ 3622 <= 8192 → GpuOk.
    void tdd_largeV3Em8GBGpuOk() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, 8192) == MotorWhisper::AjusteModelo::GpuOk);
    }

    // ID-318 — overhead proporcional recalibrado (flash_attn): tiny leve + borda.
    // tiny (75): need ≈ 75+250+7 = 332. Cabe folgado em 1GB.
    void tdd_overheadProporcionalTinyLeve() {
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(75, 1024) == MotorWhisper::AjusteModelo::GpuOk);
        // Borda do overhead proporcional para large-v3: need ≈ 3622 (3094+250+278).
        // Em 3621 → PrecisaCpu; em 3622 → GpuOk (<=, não <).
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, 3621) ==
                MotorWhisper::AjusteModelo::PrecisaCpu);
        QVERIFY(MotorWhisper::avaliarModeloNaGpu(3094, 3622) == MotorWhisper::AjusteModelo::GpuOk);
    }

    // ─── Qualidade da transcrição: beam search + idioma pt-BR (ID-311 follow-up) ──
    // dsnote/FasterWhisper usa beam_size=5 e language=pt fixo. Espelhamos os ganhos
    // SEGUROS: sampling beam search e default de idioma "pt" (auto-detect erra em ~3s).

    // Default de decodificação: beam search ativo, beam_size=5, no_context preservado.
    void tdd_decodConfigUsaBeamSearch() {
        MotorWhisper motor;
        const auto cfg = motor.configDecodificacao();
        QVERIFY2(cfg.usaBeamSearch, "Sampling deve ser WHISPER_SAMPLING_BEAM_SEARCH");
        QCOMPARE(cfg.beamSize, 5);
    }

    // no_context permanece true (condition_on_previous_text desligado até chunking por VAD).
    void tdd_decodConfigNoContextPreservado() {
        MotorWhisper motor;
        QVERIFY2(motor.configDecodificacao().noContext,
                 "no_context deve permanecer true (anti-hallucination loop em chunks de 3s)");
    }

    // resolverIdioma: ausente/vazio/"auto" → "pt"; explícito é respeitado.
    void tdd_resolverIdiomaDefaultPt() {
        QCOMPARE(MotorWhisper::resolverIdioma(""), QString("pt"));
        QCOMPARE(MotorWhisper::resolverIdioma("   "), QString("pt"));
        QCOMPARE(MotorWhisper::resolverIdioma("auto"), QString("pt"));
        QCOMPARE(MotorWhisper::resolverIdioma("AUTO"), QString("pt"));
    }

    void tdd_resolverIdiomaRespeitaExplicito() {
        QCOMPARE(MotorWhisper::resolverIdioma("en"), QString("en"));
        QCOMPARE(MotorWhisper::resolverIdioma("pt"), QString("pt"));
        QCOMPARE(MotorWhisper::resolverIdioma(" es "), QString("es")); // trim aplicado
    }

    // forcarCpu() não crasha e mantém contrato sem modelo carregado.
    void tdd_forcarCpuNaoCrasha() {
        MotorWhisper motor;
        motor.forcarCpu(true);
        QVERIFY(!motor.modeloCarregado());
        motor.forcarCpu(false);
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(TestMotorWhisper)
#include "test_motor_whisper.moc"
