/**
 * @file test_acceptance.cpp
 * @brief ATDD — Critérios de Aceitação do Sistema
 *
 * ID 00: Verifica que Foundation depende de abstrações (DIP), não de concretos.
 * Os mocks aqui substituem as implementações reais — se Foundation chamar os
 * métodos corretos via interface, o teste passa sem hardware real.
 */

#include "foundation/IAudioCaptura.hpp"
#include "foundation/IAudioFrame.hpp" // ID-167: porta STT/diarização (ADR-0004)
#include "foundation/ICriptografia.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IProcessadorVAD.hpp" // ID-167: FakeVAD injetável (pipeline E2E)
#include "foundation/foundation.hpp"
#include "foundation/segmento_transcricao.hpp" // ID-167: verificação do SegmentoTranscricao emitido
#include <QSignalSpy>                          // ID-167: aguardar novaTranscricao do pipeline
#include <QtTest>
#include <cmath>   // ID-167: std::sin / M_PI para gerar PCM sintético de teste
#include <utility> // ID-231: std::move da SecureString no spy
#include <vector>  // ID-231: historicoChaves agora é std::vector<SecureString>

// ── Mocks ────────────────────────────────────────────────────────────────────

class MockCriptografia : public ICriptografia {
public:
    // ID-231: setChaveMestre recebe SecureString; o spy guarda cada chave recebida.
    void setChaveMestre(SecureString chave) override {
        historicoChaves.push_back(std::move(chave));
    }
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString&) override {
        return QByteArray{};
    }
    std::expected<SecureString, ErroCripto> descriptografarTexto(const QByteArray&) override {
        return SecureString{};
    }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override {
        return {};
    }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override {
        return QByteArray{};
    }
    std::vector<SecureString> historicoChaves;
};

class MockMotorTranscricao : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&, const QString&) override {
        chamadoTranscrever = true;
        return ResultadoTranscricao{"texto mock", 0.9f};
    }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "Mock"; }

    bool chamadoTranscrever = false;
};

// ID-230: IAudioCaptura é porta QObject — o mock herda só dela (sem IQObjectAdapter).
// O sinal amostrasProntas é herdado da porta.
class MockAudioCaptura : public IAudioCaptura {
    Q_OBJECT
public:
    explicit MockAudioCaptura(QObject* parent = nullptr) : IAudioCaptura(parent) {}

    bool iniciar(const QString&) override { return true; }
    void parar() override {}
    bool estaCapturando() const override { return false; }
    void pausar() override {}
    void retomar() override {}
};

class MockMotorDiarizacao : public IMotorDiarizacao {
public:
    bool inicializar() override { return true; }
    std::vector<float> extrairEmbedding(const IAudioFrame&) override { return {}; }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
        return 0.0f;
    }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
};

// ── ID-167: mocks dedicados ao pipeline E2E (VAD→STT→diarização→emit) ──────────
// Diferem dos mocks acima por declararem critérios EXATOS e verificáveis:
// texto "teste E2E" e falante_id "pessoa_0" (R2-T1: rótulo de clustering puro, igual
// ao contrato de produção — o primeiro falante a aparecer é sempre pessoa_0).

class FakeMotorTranscricaoE2E : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&, const QString& = "pt") override {
        // Critério: texto conhecido e confiança 0.9 chegam intactos ao SegmentoTranscricao emitido.
        return ResultadoTranscricao{"teste E2E", 0.9f};
    }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "FakeE2E"; }
};

class FakeMotorDiarizacaoE2E : public IMotorDiarizacao {
public:
    bool inicializar() override { return true; }
    // Vetor conhecido e unitário (L2-norm já satisfeita — ver aprendizado ID-10).
    std::vector<float> extrairEmbedding(const IAudioFrame&) override { return {1.0f, 0.0f, 0.0f}; }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
        return 1.0f;
    }
    void registrarMedico(const std::vector<float>&) override {}
    // Critério: o falante identificado vira SegmentoTranscricao.falante_id == "pessoa_0".
    QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
};

// FakeVAD injetável via inicializar(...,vad,...). O comportamento (true/false) é
// parametrizável no ctor — um único fake serve aos dois cenários E2E.
//
// ID-322 / R1.5 + fix de performance: o chunking é VAD-driven (despacha no FIM DE FALA =
// silêncio sustentado, ou no teto ~30 s). O fim-de-fala AGORA é INCREMENTAL O(bloco) —
// derivado de temEnergiaDeFala (RMS) no bloco recém-chegado, NÃO de segmentosFala (neural)
// sobre o buffer inteiro (que era O(n²) e entupia o slot). Por isso este fake decide fala
// por ENERGIA quando detecta_=true (como produção): bloco de fala (RMS alto) → silêncio
// final zera; bloco de silêncio (zeros) → acumula até fechar a frase. Quando detecta_=false,
// nunca acusa fala. segmentosFala é mantido só por completude (NÃO chamado no caminho quente).
class FakeVADE2E : public IProcessadorVAD {
public:
    explicit FakeVADE2E(bool detecta) : detecta_(detecta) {}
    static float rms(const std::vector<float>& a) {
        if (a.empty())
            return 0.0f;
        double s = 0.0;
        for (float x : a)
            s += static_cast<double>(x) * static_cast<double>(x);
        return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
    }
    bool detectarVoz(const std::vector<float>& a) override { return detecta_ && rms(a) > 0.01f; }
    bool temVozNoBloco(const std::vector<float>& a) override { return detecta_ && rms(a) > 0.01f; }
    bool temEnergiaDeFala(const std::vector<float>& a) override {
        return detecta_ && rms(a) > 0.01f;
    }
    std::vector<SegmentoFala> segmentosFala(const std::vector<float>& a) override {
        if (!detecta_ || a.empty() || rms(a) <= 0.01f)
            return {};
        const int64_t durMs = static_cast<int64_t>(a.size()) * 1000 / 16000;
        return {{0, durMs}};
    }

private:
    bool detecta_;
};

// ── Suite ATDD ───────────────────────────────────────────────────────────────

class TestAcceptance : public QObject {
    Q_OBJECT

private slots:
    /**
     * @brief ATDD ID 00 — Foundation deve depender de abstrações (DIP).
     *
     * Critério de aceitação: Foundation inicializa com mocks injetados;
     * o accessor motor() retorna IMotorTranscricao* cujo backendAtivo()
     * reflete o mock — prova que Foundation usa a interface, não o concreto.
     */
    void testFoundationDependeDeAbstracoes() {
        auto mockMotor = std::make_unique<MockMotorTranscricao>();
        auto mockDiar = std::make_unique<MockMotorDiarizacao>();
        auto mockCap = std::make_unique<MockAudioCaptura>();

        Foundation foundation(std::move(mockMotor), std::move(mockDiar), std::move(mockCap));

        QVERIFY(foundation.inicializar());

        // Foundation deve expor IMotorTranscricao*, não MotorWhisper*
        IMotorTranscricao* motor = foundation.motor();
        QVERIFY(motor != nullptr);

        // O backend ativo deve vir do mock — prova que a interface está sendo usada
        QCOMPARE(motor->backendAtivo(), QString("Mock"));
    }

    /**
     * @brief ATDD ID 00 — Foundation inicializa sem dependências injetadas (prod path).
     *
     * Verifica que o construtor de produção (sem hardware real) não lança exceções.
     * inicializar() pode falhar ao carregar modelo (esperado em CI/CD), mas não deve
     * travar ou corromper o estado.
     */
    void testFoundationInicializacaoProducaoNaoCrash() {
        Foundation foundation;
        // inicializar() pode retornar false se modelo não existir — isso é aceitável
        // O importante é não lançar exceção e não corromper o estado
        foundation.inicializar();
        QVERIFY(!foundation.estaAtiva()); // nunca ativo sem chamar iniciarSessao()
    }

    /**
     * @brief ATDD ID 05 — Foundation gera seed criptográfico diferente por sessão.
     *
     * Critério de aceitação: duas sessões consecutivas recebem chaves AES-256 distintas;
     * cada sessão limpa a chave ao encerrar. Sem hardware real (mocks injetados via DI).
     */
    void testFoundationGeraSementeDiferentePorSessao() {
        auto mockCripto = std::make_unique<MockCriptografia>();
        MockCriptografia* spy = mockCripto.get();

        auto mockMotor = std::make_unique<MockMotorTranscricao>();
        auto mockDiar = std::make_unique<MockMotorDiarizacao>();
        auto mockCap = std::make_unique<MockAudioCaptura>();

        Foundation foundation(std::move(mockMotor), std::move(mockDiar), std::move(mockCap),
                              std::move(mockCripto));
        foundation.inicializar();

        foundation.iniciarSessao(); // → setChaveMestre(seed1)
        foundation.pararSessao();   // → setChaveMestre("") limpa chave

        foundation.iniciarSessao(); // → setChaveMestre(seed2)
        foundation.pararSessao();

        // Deve haver ≥4 calls: seed1, clear, seed2, clear
        QVERIFY2(spy->historicoChaves.size() >= 4,
                 "Foundation deve chamar setChaveMestre em cada iniciar/parar sessão");

        // Seeds das sessões (índices 0 e 2) devem ser diferentes e não-vazios.
        // ID-231: historicoChaves é std::vector<SecureString> — empty()/!= idiomáticos.
        QVERIFY2(!spy->historicoChaves[0].empty(), "seed1 não pode ser vazio");
        QVERIFY2(!spy->historicoChaves[2].empty(), "seed2 não pode ser vazio");
        QVERIFY2(spy->historicoChaves[0] != spy->historicoChaves[2],
                 "Sessões diferentes devem ter seeds criptográficos distintos");
    }

    // ── ID-167: pipeline E2E real (VAD→STT→diarização→emit) ────────────────────
    //
    // GAP que estes testes fecham: as suites existentes contornam o pipeline —
    // ou emitem novaTranscricao manualmente (não há), ou param abaixo do limiar
    // de 3s (test_foundation.cpp::tdd_processarAudio_AbaixoDoLimiarNaoEmite).
    // Nenhuma injeta amostras via IAudioCaptura E aguarda o sinal emitido pelo
    // pipeline COMPLETO. Estes dois exercitam:
    //   amostrasProntas → processarAudio (converte+supressor+acumula) → limiar →
    //   worker QtConcurrent → processarBufferCompleto (VAD→STT→diarização) →
    //   QMetaObject::invokeMethod(QueuedConnection) → emit novaTranscricao.
    //
    // DI usada (toda existente, sem API nova):
    //   • ctor de teste: injeta motor/diarização/captura/cripto (move).
    //   • inicializar(nullptr,nullptr,nullptr,&vad,nullptr): injeta o FakeVAD (ID-229).
    //     supressor=nullptr → Foundation cria o SupressorRuido concreto; ele opera
    //     in-place (não muda o tamanho do buffer, ver foundation.cpp l.367) e por
    //     isso NÃO altera o disparo do limiar — só a amplitude. O VAD (fake) decide.
    //
    // ID-322 / R1.5: o despacho é VAD-driven (fim de fala = silêncio sustentado ≥ 2000 ms
    // com ≥ 250 ms de fala real, ou teto ~60 s) — NÃO mais por relógio de 3 s. Injetamos
    // 48000 amostras (3 s) de fala + um bloco de silêncio ≥ 2000 ms; o fim de fala fecha a
    // janela e dispara o worker. Sem o silêncio de fim de fala, a política acumularia até o teto.

    void tdd_pipelineE2E_AmostrasProntasEmiteNovaTranscricao() {
        FakeVADE2E fakeVAD(/*detecta=*/true); // detecta voz + simula fim de fala → transcreve

        Foundation f(std::make_unique<FakeMotorTranscricaoE2E>(),
                     std::make_unique<FakeMotorDiarizacaoE2E>(),
                     std::make_unique<MockAudioCaptura>(), std::make_unique<MockCriptografia>());
        // Injeta o VAD via ID-229; mocks de motor/captura já presentes não são recriados.
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVAD, nullptr));
        QVERIFY(f.iniciarSessao()); // arma pimpl_->ativa; sem isso processarAudio retorna cedo

        QSignalSpy spy(&f, &Foundation::novaTranscricao);
        QVERIFY(spy.isValid());

        // Fix de chunking: o despacho ao vivo agora é por SILÊNCIO FINAL (RMS incremental
        // por bloco via temEnergiaDeFala), não mais por segmentosFala neural sobre o buffer
        // inteiro (era O(n²)). Alimentamos um bloco de FALA (senóide 220 Hz, rms > limiar)
        // seguido de um bloco de SILÊNCIO (zeros) ≥ 2000 ms: o silencioFinalMs acumula até
        // fechar a janela e disparar o worker. Espelha o streaming real (blocos pequenos).
        // A fala (3 s) supera o mínimo de fala real (250 ms) — não é fragmento.
        std::vector<int16_t> pcm(48000);
        for (int i = 0; i < 48000; ++i) {
            double t = static_cast<double>(i) / 16000.0;
            pcm[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        emit f.capturador()->amostrasProntas(pcm);
        // Bloco de silêncio (33000 amostras = 2062 ms ≥ 2000 ms de fim-de-fala) → despacha.
        std::vector<int16_t> silencio(33000, 0);
        emit f.capturador()->amostrasProntas(silencio);

        // O worker roda em thread QtConcurrent; o emit volta à thread do objeto via
        // QueuedConnection. spy.wait roda o event loop até o sinal chegar (≤2s).
        QVERIFY2(spy.wait(2000), "Pipeline E2E não emitiu novaTranscricao em 2s");
        QVERIFY(spy.count() >= 1);

        // Critérios de aceitação: o texto atravessa o pipeline e o falante é PROVISÓRIO ao
        // vivo. R2-T3a: a diarização per-segmento ao vivo foi removida do caminho
        // (over-segmentava); os rótulos pessoa_x só são atribuídos em LOTE no pararSessao()
        // (clustering global). Ao vivo, o falante é kFalantePendente ("").
        //
        // ID-325: o texto NÃO atravessa mais "intacto" — passa pelo SanitizadorMedico
        // (SÓ correção de pontuação/capitalização, via processarPontuacao(); a expansão de
        // siglas foi dropada do pipeline por ser destrutiva para siglas curtas) na thread do
        // objeto antes do emit/save. Para o texto cru do fake ("teste E2E"), a sanitização
        // capitaliza a 1ª letra → "Teste E2E". Isto comprova, E2E, que o pós-processamento de
        // pontuação está no caminho de emissão.
        auto seg = spy.takeFirst()[0].value<SegmentoTranscricao>();
        QCOMPARE(seg.texto, QString("Teste E2E"));
        QCOMPARE(seg.falante_id, QString(kFalantePendente));

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    void tdd_pipelineE2E_SemVadNaoEmite() {
        FakeVADE2E fakeVAD(/*detecta=*/false); // nunca detecta voz → STT não é chamado

        Foundation f(std::make_unique<FakeMotorTranscricaoE2E>(),
                     std::make_unique<FakeMotorDiarizacaoE2E>(),
                     std::make_unique<MockAudioCaptura>(), std::make_unique<MockCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVAD, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);
        QVERIFY(spy.isValid());

        // ID-322 / R1.5: FakeVAD(false) → detectarVoz/temVozNoBloco==false e
        // segmentosFala vazio. A política nunca acusa fala (houveFala=false) → não
        // despacha (e mesmo que despachasse, o gate de voz em processarBufferCompleto
        // curto-circuitaria antes do STT). Logo nenhum SegmentoTranscricao é emitido.
        std::vector<int16_t> pcm(48000);
        for (int i = 0; i < 48000; ++i) {
            double t = static_cast<double>(i) / 16000.0;
            pcm[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        emit f.capturador()->amostrasProntas(pcm);

        // spy.wait roda o event loop por 500ms: tempo de sobra para o worker concluir.
        // Sem voz detectada, nenhum sinal deve chegar. wait() retorna false (timeout).
        QVERIFY(!spy.wait(500));
        QCOMPARE(spy.count(), 0);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }
};

QTEST_MAIN(TestAcceptance)
#include "test_acceptance.moc"
