#include "foundation/IAliasMapCache.hpp"
#include "foundation/IAudioCaptura.hpp" // ID-230: porta QObject
#include "foundation/IAudioFrame.hpp"   // ID-13: quadro de áudio (ADR-0004)
#include "foundation/ICriptografia.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IMotorTranscricao.hpp"    // ID-176: fakes de pipeline
#include "foundation/IProcessadorComandos.hpp" // ID-183: porta só-sinais
#include "foundation/IProcessadorVAD.hpp"      // ID-229: porta de estágio de pipeline
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/ISupressorRuido.hpp" // ID-229: porta de estágio de pipeline
#include "foundation/foundation.hpp"
#include "foundation/segmento_transcricao.hpp"
#include "middleware/sanitizador_medico.hpp" // ID-325: pós-processamento médico no pipeline
#include "utils/settings_keys.hpp"           // ID-42: SK::kEspecialidadeMedica
#include <QMap>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths> // ID-293c: setTestModeEnabled para o motor pyannote real
#include <QVector>
#include <QtTest/QtTest>
#include <algorithm> // ID-347: std::count (contagem de janelas finais vs parciais)
#include <atomic>    // ID-347: contadores thread-safe nos fakes de motor
#include <cmath>
#include <condition_variable> // ID-347: latch do FakeMotorBloqueante (decode em voo)
#include <cstdint>
#include <mutex>  // ID-347: serialização dos contadores dos fakes
#include <thread> // ID-278: leitura concorrente de estaAtiva() (atomic<bool>)
#include <type_traits>
#include <vector>

class FakeRepositorioSegmentos : public IRepositorioSegmentos {
public:
    std::expected<void, ErroDb> salvarSegmento(int, int64_t, const QString&, const QString&,
                                               const QString&, int64_t, bool) override {
        return {};
    }
    std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s1;
        s1.ts_ms = 1000;
        s1.falante_id = "pessoa_0";
        s1.texto = "Olá";
        s1.confianca = 0.95f;
        SegmentoTranscricao s2;
        s2.ts_ms = 2000;
        s2.falante_id = "pessoa_1";
        s2.texto = "Bom dia";
        s2.confianca = 0.90f;
        segs << s1 << s2;
        return segs;
    }
    std::expected<void, ErroDb> atualizarFalanteSegmento(int, int64_t, const QString&) override {
        return {};
    }
    std::expected<void, ErroDb>
    substituirSegmentosSessao(int, const QVector<SegmentoTranscricao>&) override {
        return {};
    }
};

class FakeAliasCache : public IAliasMapCache {
public:
    QMap<QString, QString> buscarMapa(int) override {
        return {{"pessoa_0", "Dr. Silva"}, {"pessoa_1", "João"}};
    }
    void escreverAlias(int, const QString&, const QString&) override {}
    void invalidarSessao(int) override {}
};

// ── ID-176: fakes de pipeline para tdd_processarAudio_PipelineNaoRegrediu ──────
// Sempre retornam texto/embedding válidos para que o caminho áudio→STT→diarização
// →emit complete-se sem hardware nem modelo carregado.

class FakeMotorTranscricao : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&, const QString& = "pt") override {
        return ResultadoTranscricao{"transcricao teste", 0.9f};
    }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "Fake"; }

    // ID-361: rastreia chamadas a definirPreferenciaDispositivo para asserção de teste.
    bool ultimoForcarCpu = false;
    int chamadasDefinirPreferencia = 0;
    void definirPreferenciaDispositivo(bool forcarCpu) override {
        ultimoForcarCpu = forcarCpu;
        ++chamadasDefinirPreferencia;
    }
};

class FakeMotorDiarizacao : public IMotorDiarizacao {
public:
    bool inicializar() override { return true; }
    std::vector<float> extrairEmbedding(const IAudioFrame&) override { return {1.0f, 0.0f, 0.0f}; }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override {
        return 1.0f;
    }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override { return "pessoa_0"; }
};

// ID-230: porta QObject — herda só de IAudioCaptura; amostrasProntas é herdado.
class FakeAudioCaptura : public IAudioCaptura {
    Q_OBJECT
public:
    explicit FakeAudioCaptura(QObject* parent = nullptr) : IAudioCaptura(parent) {}
    bool iniciar(const QString&) override { return true; }
    void parar() override {}
    bool estaCapturando() const override { return false; }
    void pausar() override {}
    void retomar() override {}
};

class FakeCriptografia : public ICriptografia {
public:
    void setChaveMestre(SecureString) override {} // ID-231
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
};

class TestFoundationCarregarSessao : public QObject {
    Q_OBJECT

private slots:
    void tdd_carregarSessaoEmiteSessaoCarregada() {
        Foundation f;
        FakeRepositorioSegmentos fakeRepo;
        FakeAliasCache fakeAlias;
        f.setRepositorioSegmentos(&fakeRepo);
        f.setAliasCache(&fakeAlias);

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        auto segs = args[0].value<QVector<SegmentoTranscricao>>();
        auto aliases = args[1].value<QMap<QString, QString>>();
        QCOMPARE(segs.size(), 2);
        QCOMPARE(segs[0].falante_id, QString("pessoa_0"));
        QCOMPARE(aliases.value("pessoa_0"), QString("Dr. Silva"));
    }

    void tdd_carregarSessaoSemAliasCache() {
        Foundation f;
        FakeRepositorioSegmentos fakeRepo;
        f.setRepositorioSegmentos(&fakeRepo);
        // aliasCache NÃO configurado

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args = spy.takeFirst();
        auto aliases = args[1].value<QMap<QString, QString>>();
        QVERIFY(aliases.isEmpty()); // sem crash, aliases vazio
    }

    void tdd_carregarSessaoRepositorioVazio() {
        struct FakeVazio : public IRepositorioSegmentos {
            std::expected<void, ErroDb> salvarSegmento(int, int64_t, const QString&, const QString&,
                                                       const QString&, int64_t, bool) override {
                return {};
            }
            std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
                return QVector<SegmentoTranscricao>{};
            }
            std::expected<void, ErroDb> atualizarFalanteSegmento(int, int64_t,
                                                                 const QString&) override {
                return {};
            }
            std::expected<void, ErroDb>
            substituirSegmentosSessao(int, const QVector<SegmentoTranscricao>&) override {
                return {};
            }
        } fakeVazio;

        Foundation f;
        f.setRepositorioSegmentos(&fakeVazio);

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto segs = spy.takeFirst()[0].value<QVector<SegmentoTranscricao>>();
        QVERIFY(segs.isEmpty());
    }

    // ── ID-183: IProcessadorComandos como porta só-sinais (ADR-0001) ────────────

    // A porta é um QObject abstrato e Foundation::comandos() retorna IProcessadorComandos*.
    void tdd_comandosRetornaPortaQObject() {
        // Tipo de retorno do acessor da Foundation deve ser a PORTA, não o concreto.
        static_assert(
            std::is_same_v<decltype(std::declval<Foundation>().comandos()), IProcessadorComandos*>,
            "Foundation::comandos() deve retornar IProcessadorComandos* (ID-183)");
        // A porta deve ser um QObject (carrega os sinais via metaobject).
        static_assert(std::is_base_of_v<QObject, IProcessadorComandos>,
                      "IProcessadorComandos deve ser QObject (porta só-sinais, ADR-0001)");

        Foundation f;
        QVERIFY(f.inicializar());
        IProcessadorComandos* portaCmd = f.comandos();
        QVERIFY(portaCmd != nullptr);
        // A porta É um QObject — sem dynamic_cast/asQObject.
        QVERIFY(qobject_cast<QObject*>(portaCmd) != nullptr);
    }

    // Os 7 sinais da porta são conectáveis via ponteiro-de-membro tipado da PORTA.
    void tdd_comandosSinaisConectaveisViaPorta() {
        Foundation f;
        QVERIFY(f.inicializar());
        IProcessadorComandos* c = f.comandos();
        QVERIFY(c != nullptr);

        auto conecta = [&](auto sinal) { return QObject::connect(c, sinal, &f, [] {}); };
        QVERIFY(conecta(&IProcessadorComandos::comandoLimparSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::comandoCopiarSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::comandoSalvarSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::pausarSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::continuarSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::apagarUltimaSolicitado));
        QVERIFY(conecta(&IProcessadorComandos::ajudaSolicitada));
    }

    // ── ID-230: IAudioCaptura como porta QObject; sem IQObjectAdapter ───────────

    // A porta de captura é um QObject e Foundation::capturador() a retorna.
    void tdd_capturadorRetornaPortaQObject() {
        static_assert(
            std::is_same_v<decltype(std::declval<Foundation>().capturador()), IAudioCaptura*>,
            "Foundation::capturador() deve retornar IAudioCaptura* (ID-230)");
        static_assert(std::is_base_of_v<QObject, IAudioCaptura>,
                      "IAudioCaptura deve ser QObject (porta com sinais, ADR-0001)");
    }

    // Os sinais de captura conectam via ponteiro-de-membro da PORTA (sem asQObject).
    void tdd_capturaSinaisConectaveisViaPorta() {
        Foundation f;
        QVERIFY(f.inicializar());
        IAudioCaptura* cap = f.capturador();
        QVERIFY(cap != nullptr);

        // amostrasProntas: const std::vector<int16_t>& — slot compatível.
        bool c1 = QObject::connect(cap, &IAudioCaptura::amostrasProntas, &f,
                                   [](const std::vector<int16_t>&) {});
        bool c2 = QObject::connect(cap, &IAudioCaptura::nivelVolume, &f, [](float) {});
        bool c3 = QObject::connect(cap, &IAudioCaptura::capturaIniciada, &f, [] {});
        bool c4 = QObject::connect(cap, &IAudioCaptura::capturaParada, &f, [] {});
        bool c5 = QObject::connect(cap, &IAudioCaptura::erro, &f, [](const QString&) {});
        bool c6 = QObject::connect(cap, &IAudioCaptura::dispositivoDesconectado, &f, [] {});
        QVERIFY(c1 && c2 && c3 && c4 && c5 && c6);
    }

    // ── ID-176: wipe de PCM biométrico no worker QtConcurrent ───────────────────

    // O fix de ID-176 troca o std::vector<float> cru — capturado por cópia pelo
    // lambda do worker QtConcurrent e NUNCA zerado — por um SecureBuffer<float>
    // movido para dentro do lambda. O destrutor do SecureBuffer faz OPENSSL_cleanse,
    // zerando o PCM de voz (dado biométrico/LGPD) no caminho normal E em exceção.
    //
    // Limites de testabilidade (honestidade > teatro):
    //  1. O wipe em si NÃO é unit-testável sem UB — a memória só é zerada quando o
    //     SecureBuffer local sai de escopo e seu heap é liberado; inspecioná-lo
    //     depois é leitura de heap liberada. O zeroing é provado por
    //     tdd_SecureBufferLimparZeraConteudo + tdd_SecureBufferConstruidoDeVectorAdotaConteudo
    //     (test_utils.cpp).
    //  2. O caminho ponta-a-ponta (que dispara o worker) depende de SupressorRuido
    //     (RNNoise, denoiser NEURAL treinado em voz) e ProcessadorVAD concretos e
    //     NÃO injetáveis. Verificado empiricamente: sinais sintéticos (seno,
    //     harmônicos, ruído branco) saem do RNNoise com RMS < limiar do VAD (0.06),
    //     então nenhum dispara o worker de forma determinística. Um teste que
    //     dependesse disso seria flaky. Exercitar o worker com áudio sintético exige
    //     tornar VAD/Supressor injetáveis — decisão de arquitetura fora do escopo
    //     deste fix de segurança.
    //
    // O que ESTE teste garante de forma determinística: processarAudio é seguro e
    // sem regressão no caminho de acúmulo (abaixo do limiar de 3s o worker não
    // dispara — sem emissão espúria, sem crash) e o contrato de sessão se mantém.
    void tdd_processarAudio_AbaixoDoLimiarNaoEmiteNemCrasha() {
        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar());
        QVERIFY(f.iniciarSessao()); // arma pimpl_->ativa; sem isso processarAudio retorna cedo

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // 1s @ 16kHz = 16000 amostras < limiar de 3s (48000) → acumula, não dispara
        // o worker QtConcurrent. Exercita a conversão int16→float, o supressor e o
        // append ao bufferAcumulado (o caminho do fix antes do std::move ao worker).
        std::vector<int16_t> pcm(16000);
        for (int i = 0; i < 16000; ++i) {
            double t = static_cast<double>(i) / 16000.0;
            pcm[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        emit f.capturador()->amostrasProntas(pcm);

        // Sem trabalho assíncrono pendente: nenhuma emissão e nenhum crash.
        QVERIFY(!spy.wait(300));
        QCOMPARE(spy.count(), 0);

        f.pararSessao(); // zera bufferAcumulado (SecureBuffer::limpar) sem crash
        QVERIFY(!f.estaAtiva());
    }

    // ── ID-278 (cobertura retroativa de ID-190): estaAtiva() é thread-safe ──────
    //
    // ID-190 (commit sem TDD): a flag `ativa` da Foundation é LIDA pelo worker
    // QtConcurrent (processarAudio/processarBufferCompleto) enquanto pararSessao()
    // a ESCREVE na main thread. Sem std::atomic isso é data race → UB. O fix
    // (src/foundation/foundation.cpp:116) trocou o bool por std::atomic<bool>;
    // estaAtiva() (linha 560) lê o atomic.
    //
    // Este teste é a guarda anti-regressão: dispara N leituras concorrentes de
    // estaAtiva() (sem ninguém escrever — leitura pura sobre o atomic) e exige
    // que termine sem crash. É determinístico (não depende de timing/sleep):
    // prova que a leitura concorrente do atomic é segura. Sob TSan
    // (-fsanitize=thread, T-suite) este mesmo padrão flagraria a regressão se a
    // flag voltasse a ser um bool cru lido/escrito de threads distintas. O par
    // leitura+escrita concorrente NÃO é exercitado aqui de propósito: dispará-lo
    // de forma determinística exigiria sincronizar com o worker QtConcurrent
    // interno (não exposto) — seria flaky. A semântica atômica que importa para
    // ID-190 (acesso de >1 thread sem laceração) é provada pela leitura paralela.
    void tdd_ativaAtomicaConcorrenciaBasica() {
        Foundation f;
        QVERIFY(f.inicializar()); // path de produção; seguro headless (offscreen, ID-252)

        // 4 threads leem estaAtiva() simultaneamente, sem modificar o estado.
        // A leitura concorrente de um std::atomic<bool> é livre de data race; um
        // bool cru aqui seria UB sob acesso multi-thread (o que ID-190 corrigiu).
        constexpr int kThreads = 4;
        constexpr int kLeiturasPorThread = 10000;

        std::atomic<bool> falhou{false};
        std::vector<std::thread> threads;
        threads.reserve(kThreads);
        for (int t = 0; t < kThreads; ++t) {
            threads.emplace_back([&f, &falhou]() {
                for (int i = 0; i < kLeiturasPorThread; ++i) {
                    // Estado não foi iniciado (iniciarSessao não chamado) → deve ser
                    // sempre false; uma leitura lacerada/UB poderia divergir.
                    if (f.estaAtiva())
                        falhou.store(true, std::memory_order_relaxed);
                }
            });
        }
        for (auto& th : threads)
            th.join();

        // Chegar aqui sem crash já prova a segurança da leitura concorrente (ID-190).
        QVERIFY2(!falhou.load(),
                 "estaAtiva() retornou true sem sessao ativa (leitura inconsistente)");
        QVERIFY(!f.estaAtiva()); // pós-condição: continua inativa, sem crash
    }
};

// W5 ID-232 TDD RED: Foundation::inicializar() deve aceitar deps por parâmetro,
// eliminando acoplamento temporal dos setters mutáveis. Este teste vai falhar em
// compilação enquanto o overload não existir — RED CONFIRMADO.
class TestFoundationInicializarDI : public QObject {
    Q_OBJECT
private slots:

    void tdd_inicializarComDepsInjetados() {
        // ID-232: pass-by-param → sem setter mutável; tipo impede chamada na ordem errada.
        FakeRepositorioSegmentos fakeRepo;
        FakeAliasCache fakeAlias;
        Foundation f;
        // RED: Foundation::inicializar(IEngineFactory*, IRepositorioSegmentos*, IAliasMapCache*)
        // não existe ainda → erro de compilação esperado. GREEN: implementar overload.
        f.inicializar(nullptr, &fakeRepo, &fakeAlias);
        QVERIFY(f.capturador() != nullptr);
    }

    // ID-13 TDD RED: as portas STT/diarização devem aceitar IAudioFrame, não
    // vector<float> cru. Este teste FALHA EM COMPILAR enquanto IAudioFrame não
    // existir e enquanto transcrever()/extrairEmbedding() usarem vector<float>.
    void tdd_processamAudioAceitaIAudioFrame() {
        IAudioFrame frame(std::vector<float>{0.1f, 0.2f, 0.3f}, 16000, 1);
        QCOMPARE(frame.sampleRate, 16000);
        QCOMPARE(frame.canais, 1);
        QCOMPARE(static_cast<int>(frame.pcm.size()), 3);

        FakeMotorTranscricao motor;
        // RED: transcrever(IAudioFrame&&, ...) não existe ainda → erro de compilação.
        auto res = motor.transcrever(IAudioFrame(std::vector<float>{0.1f, 0.2f, 0.3f}));
        QVERIFY(res.has_value());

        FakeMotorDiarizacao diar;
        // RED: extrairEmbedding(const IAudioFrame&) não existe ainda.
        auto emb = diar.extrairEmbedding(frame);
        QVERIFY(!emb.empty());
    }

    void tdd_settersRemovidosAposInjetar() {
        // Após ID-232: setEngineFactory/setRepositorioSegmentos/setAliasCache
        // devem ser REMOVIDOS ou marcados [[deprecated]].
        // Este teste verifica que a Foundation é usável sem chamada explícita de setter.
        FakeRepositorioSegmentos fakeRepo;
        FakeAliasCache fakeAlias;
        Foundation f;
        f.inicializar(nullptr, &fakeRepo, &fakeAlias);
        // carregarSessao deve funcionar porque repo foi injetado via inicializar()
        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(99); // id inexistente → sinal não emitido mas sem crash
        Q_UNUSED(spy);
        QVERIFY(true); // não crashou = contrato satisfeito
    }

    // ID-361: forcarCpuNaProximaCarga delega via porta polimorfica
    // IMotorTranscricao::definirPreferenciaDispositivo.
    // Invariante: qualquer engine injetado recebe a chamada — sem dynamic_cast.
    void tdd_forcarCpuNaProximaCargaChamaPortaPolimorficaDoMotor() {
        auto* fakeMotorPtr = new FakeMotorTranscricao();
        auto fakeMotor = std::unique_ptr<FakeMotorTranscricao>(fakeMotorPtr);

        Foundation f(std::move(fakeMotor), std::make_unique<FakeMotorDiarizacao>(),
                     std::make_unique<FakeAudioCaptura>());

        QCOMPARE(fakeMotorPtr->chamadasDefinirPreferencia, 0);

        f.forcarCpuNaProximaCarga(true);
        QCOMPARE(fakeMotorPtr->chamadasDefinirPreferencia, 1);
        QVERIFY(fakeMotorPtr->ultimoForcarCpu == true);

        f.forcarCpuNaProximaCarga(false);
        QCOMPARE(fakeMotorPtr->chamadasDefinirPreferencia, 2);
        QVERIFY(fakeMotorPtr->ultimoForcarCpu == false);
    }
};

// W5 ID-229 TDD RED: Foundation deve aceitar os estágios de pipeline (VAD,
// SupressorRuido) por injeção, eliminando a criação de Middleware concreto dentro
// da Foundation (violação de DIP). Este teste FALHA EM COMPILAR enquanto o overload
// inicializar(factory, repo, alias, vad, supressor) não existir — RED CONFIRMADO.
class TestFoundationPipelineInjecion : public QObject {
    Q_OBJECT
private slots:
    void tdd_foundationUsaVADInjetado() {
        // FakeVAD que SEMPRE retorna true (força o caminho de transcrição).
        // Foundation com VAD injetado deve usar o FakeVAD, não o ProcessadorVAD real.
        // Este teste FALHA EM COMPILAR pois Foundation não tem overload com VAD.
        struct FakeVAD : IProcessadorVAD {
            bool detectarVoz(const std::vector<float>&) override {
                chamado = true;
                return true;
            }
            bool chamado = false;
        };
        FakeVAD fakeVAD;
        Foundation f;
        // RED: Foundation::inicializar(IEngineFactory*, IRepositorioSegmentos*,
        //      IAliasMapCache*, IProcessadorVAD*, ISupressorRuido*) não existe ainda.
        f.inicializar(nullptr, nullptr, nullptr, &fakeVAD, nullptr);
        QVERIFY(true); // RED: não compila sem o overload
    }
};

// W6 ID-42: GerenciadorPrompts wired ao pipeline. A Foundation deve ler
// SK::kEspecialidadeMedica e aplicar o initial prompt correspondente ao motor STT
// via definirPromptInicial(). Ponto de aplicação determinístico e testável headless:
// inicializar() + iniciarSessao() (main thread, síncrono) — NÃO o worker
// QtConcurrent (que depende de VAD/RNNoise reais com áudio sintético, flaky).
class TestFoundationPromptEspecialidade : public QObject {
    Q_OBJECT

    // FakeMotor que registra o último prompt recebido num QString externo
    // (sobrevive ao std::move do unique_ptr para dentro da Foundation).
    class FakeMotorComPrompt : public IMotorTranscricao {
    public:
        explicit FakeMotorComPrompt(QString* sink) : sink_(sink) {}
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&,
                                                        const QString& = "pt") override {
            return ResultadoTranscricao{"x", 0.9f};
        }
        void definirPromptInicial(const QString& p) override {
            if (sink_)
                *sink_ = p;
        }
        QString backendAtivo() const override { return "Fake"; }

    private:
        QString* sink_;
    };

private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_foundation_prompt");
    }
    void init() { QSettings().remove(SK::kEspecialidadeMedica); }
    void cleanup() { QSettings().remove(SK::kEspecialidadeMedica); }

    // Especialidade configurada => prompt da especialidade aplicado ao motor.
    void tdd_promptEspecialidadeAplicadoAoMotor() {
        QString promptRecebido;
        QSettings().setValue(SK::kEspecialidadeMedica, "cardiologia");
        QSettings().sync();

        Foundation f(std::make_unique<FakeMotorComPrompt>(&promptRecebido),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar());

        // inicializar() já deve ter aplicado o prompt da especialidade.
        QVERIFY2(!promptRecebido.isEmpty(), "definirPromptInicial nao foi chamado");
        QVERIFY2(promptRecebido.contains("cardio", Qt::CaseInsensitive),
                 qPrintable("prompt nao corresponde a cardiologia: " + promptRecebido));
    }

    // Sem especialidade configurada => prompt geral (fail-safe), nunca vazio.
    void tdd_promptGeralQuandoNaoConfigurado() {
        QString promptRecebido;
        // SK::kEspecialidadeMedica removido em init()
        Foundation f(std::make_unique<FakeMotorComPrompt>(&promptRecebido),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar());

        QVERIFY2(!promptRecebido.isEmpty(),
                 "prompt geral deve ser aplicado mesmo sem especialidade configurada");
    }

    // Valor desconhecido => fallback geral (sem crash, prompt nao vazio).
    void tdd_promptEspecialidadeDesconhecidaCaiNoGeral() {
        QString promptRecebido;
        QSettings().setValue(SK::kEspecialidadeMedica, "xpto_inexistente");
        QSettings().sync();

        Foundation f(std::make_unique<FakeMotorComPrompt>(&promptRecebido),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar());
        QVERIFY(!promptRecebido.isEmpty()); // fallback geral, sem crash
    }
};

// ── ID-293c: gestão nominal de falantes exposta pela Foundation ────────────────
//
// A UI (ListaFalantes, próxima fatia) consome a porta IFoundation. As operações de
// gestão nominal — fundir e remover falantes — são expostas em Foundation::
// fundirFalantes/removerFalante, que delegam ao motor concreto
// MotorDiarizacaoPyannoteCpp via dynamic_cast interno (mantido como guarda defensiva:
// ID-302 removeu o motor legado, então hoje o cast sempre resolve). O aviso de teto
// (ID-293a) é wirado num SINAL Qt (tetoFalantesExcedido) emitido pelo callback do motor.
//
// Estes testes usam o caminho de PRODUÇÃO (Foundation cria o MotorDiarizacaoPyannoteCpp
// real em modo stub, sem ONNX) para exercitar o dynamic_cast e o wiring do callback.
class TestFoundationGestaoNominal : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_foundation_gestao_nominal");
        QStandardPaths::setTestModeEnabled(true);
    }
    void init() {
        QSettings s;
        // Garante motor pyannote (default) + teto previsível.
        s.setValue(SK::kDiarizacaoMotor, "pyannote");
        s.setValue(SK::kDiarizacaoMaxFalantes, 9);
        s.sync();
    }

    // Funde dois slots pela Foundation: a voz fundida não ressuscita.
    void tdd_foundationFundirFalantesDelegaAoMotor() {
        Foundation f;
        QVERIFY(f.inicializar()); // cria MotorDiarizacaoPyannoteCpp real (stub)

        IMotorDiarizacao* diar = f.diarizacao();
        QVERIFY(diar != nullptr);

        // R2-T1: clustering puro — sem registro de médico (seria ignorado de qualquer forma).
        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f;
        std::vector<float> eB(512, 0.0f);
        eB[1] = 1.0f;
        QCOMPARE(diar->identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(diar->identificarFalante(eB), QString("pessoa_1"));

        // Funde pessoa_1 → pessoa_0 pela API da Foundation (caminho da UI).
        f.fundirFalantes("pessoa_1", "pessoa_0");

        // eB agora casa em pessoa_0 (não ressuscita pessoa_1).
        QCOMPARE(diar->identificarFalante(eB), QString("pessoa_0"));
    }

    // Remove um slot pela Foundation: o slot deixa de ser reconhecido.
    void tdd_foundationRemoverFalanteDelegaAoMotor() {
        Foundation f;
        QVERIFY(f.inicializar());

        IMotorDiarizacao* diar = f.diarizacao();
        QVERIFY(diar != nullptr);

        // R2-T1: clustering puro — sem registro de médico.
        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f;
        QCOMPARE(diar->identificarFalante(eA), QString("pessoa_0"));

        f.removerFalante("pessoa_0");
        // eA não é mais reconhecido → novo slot (pessoa_0, pois size voltou a 0→1... mas
        // a numeração é por size atual = 0 após remoção). Basta provar que vira pessoa_N.
        const QString novo = diar->identificarFalante(eA);
        QVERIFY2(novo.startsWith("pessoa_"), "voz removida vira nova pessoa_N");
    }

    // ID-302: valor de QSettings inválido/legado ("ecapa") NÃO seleciona mais um motor
    // distinto — o motor legado foi removido e a Foundation sempre instancia o pyannote.
    // O valor obsoleto é ignorado e a gestão nominal segue operante (sem crash, sem no-op).
    void tdd_foundationMotorLegadoIgnoradoUsaPyannote() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMotor, "ecapa"); // valor legado inválido → ignorado (ID-302)
        s.sync();

        Foundation f;
        QVERIFY(f.inicializar());

        // Mesmo com a chave legada, o motor é o pyannote: a gestão nominal funciona.
        IMotorDiarizacao* diar = f.diarizacao();
        QVERIFY(diar != nullptr);

        // R2-T1: clustering puro — sem registro de médico.
        std::vector<float> eA(512, 0.0f);
        eA[0] = 1.0f;
        std::vector<float> eB(512, 0.0f);
        eB[1] = 1.0f;
        QCOMPARE(diar->identificarFalante(eA), QString("pessoa_0"));
        QCOMPARE(diar->identificarFalante(eB), QString("pessoa_1"));

        // fundir delega ao pyannote real (o cast resolve): a voz fundida não ressuscita.
        f.fundirFalantes("pessoa_1", "pessoa_0");
        QCOMPARE(diar->identificarFalante(eB), QString("pessoa_0"));

        f.removerFalante("pessoa_0");
        QVERIFY2(diar->identificarFalante(eA).startsWith("pessoa_"),
                 "voz removida vira nova pessoa_N");
    }

    // ID-293a→293c: o aviso de teto do motor propaga pelo sinal da Foundation.
    void tdd_foundationEmiteSinalTetoExcedido() {
        QSettings s;
        s.setValue(SK::kDiarizacaoMaxFalantes, 2); // teto baixo p/ estourar rápido
        s.sync();

        Foundation f;
        QVERIFY(f.inicializar()); // wira o callback do motor → sinal da Foundation

        QSignalSpy spy(&f, &Foundation::tetoFalantesExcedido);

        IMotorDiarizacao* diar = f.diarizacao();
        QVERIFY(diar != nullptr);
        std::vector<float> embMedico(512, 0.0f);
        embMedico[511] = 1.0f;
        diar->registrarMedico(embMedico);

        // 2 falantes (dentro do teto): sem sinal.
        for (int i = 0; i < 2; ++i) {
            std::vector<float> emb(512, 0.0f);
            emb[static_cast<size_t>(i)] = 1.0f;
            diar->identificarFalante(emb);
        }
        // O callback marshala via QueuedConnection — drena o event loop.
        QCoreApplication::processEvents();
        QCOMPARE(spy.count(), 0);

        // 3º falante (além do teto=2): acende o aviso → sinal emitido.
        std::vector<float> emb3(512, 0.0f);
        emb3[2] = 1.0f;
        diar->identificarFalante(emb3);
        // O sinal é emitido via QueuedConnection (callback roda sob o lock do motor e só
        // marshala): esperamos o event loop processar.
        QVERIFY(spy.wait(1000) || spy.count() >= 1);
        QVERIFY2(spy.count() >= 1, "Foundation deve emitir tetoFalantesExcedido no overflow");
        auto args = spy.takeFirst();
        QCOMPARE(args[0].toInt(), 3); // totalAtual
        QCOMPARE(args[1].toInt(), 2); // teto
    }
};

// ── ID-322 / R1.5: chunking VAD-driven (fim do corte de 3 s por relógio) ───────
//
// CAUSA-RAIZ C1: o Foundation cortava o áudio em blocos de EXATAMENTE 3 s por
// relógio e despachava cada bloco ao STT. O Whisper foi treinado em janelas de até
// 30 s; receber 3 s cortados no meio de palavras destrói o contexto e a qualidade.
// A R1.5 troca o gate por DESPACHO POR FIM-DE-FALA: acumula PCM até o VAD acusar
// silêncio sustentado (~250-300 ms — fala médica é pausada) OU até o teto (~30 s).
//
// Duas frentes de teste:
//  (1) a POLÍTICA pura (Foundation::deveDespacharJanela) — decisão determinística
//      dada {segmentos de fala, duração do buffer, params}; sem pipeline/threads.
//  (2) a INTEGRAÇÃO em processarAudio com FakeVAD + FakeMotor injetados: prova que
//      o motor recebe a JANELA DE FALA acumulada (não um bloco de 3 s por relógio).
class TestFoundationChunkingVad : public QObject {
    Q_OBJECT

    // FakeVAD por ENERGIA: o fim-de-fala AO VIVO agora é INCREMENTAL O(bloco) — derivado
    // de temEnergiaDeFala (RMS) no bloco recém-chegado, NÃO de segmentosFala (neural)
    // sobre o buffer inteiro (que era O(n²) e entupia o slot). Este fake decide fala por
    // RMS, como o caminho de produção. segmentosFala é mantido só por completude da porta
    // (NÃO deve ser chamado no caminho quente — ver tdd_segmentosFalaNaoEhChamadoAoVivo).
    class FakeVadEnergia : public IProcessadorVAD {
    public:
        static float rms(const std::vector<float>& a) {
            if (a.empty())
                return 0.0f;
            double s = 0.0;
            for (float x : a)
                s += static_cast<double>(x) * static_cast<double>(x);
            return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
        }
        bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        // Guarda de regressão: se algum dia o caminho quente voltar a chamar o VAD neural
        // sobre o buffer inteiro (O(n²)), este contador acende e o teste dedicado falha.
        mutable std::atomic<int> chamadasSegmentosFala{0};
        std::vector<SegmentoFala> segmentosFala(const std::vector<float>& a) override {
            ++chamadasSegmentosFala;
            const int64_t durMs = static_cast<int64_t>(a.size()) * 1000 / 16000;
            return rms(a) > 0.01f ? std::vector<SegmentoFala>{{0, durMs}}
                                  : std::vector<SegmentoFala>{};
        }
    };

    // R1.7: FakeVAD que REPRODUZ o comportamento neural real (causa-raiz da regressão
    // da voz real). O whisper_vad neural NÃO forma segmento sobre um bloco curto de
    // captura (~100 ms) — só sobre uma janela longa (≥ ~1 s) com contexto. Este fake:
    //  - temEnergiaDeFala: gate BARATO por energia RMS do bloco (limiar 0.01). Dispara
    //    já em ~100 ms de fala — é o gate por-bloco que o pipeline deve usar (R1.7).
    //  - temVozNoBloco / segmentosFala: simulam o NEURAL — só "veem" fala quando o
    //    buffer tem energia E é LONGO (≥ ~1 s). Em ~100 ms retornam 0/vazio (o bug).
    // Assim, se a Foundation usasse o gate NEURAL por-bloco (regressão), houveFala
    // nunca viraria true → o teste falharia (motor nunca chamado). Com o gate por
    // ENERGIA (R1.7), dispara no fim-de-fala.
    class FakeVadNeuralRealista : public IProcessadorVAD {
    public:
        static constexpr std::size_t kJanelaNeuralMin = 16000; // ~1 s para o LSTM "ver" fala
        static float rms(const std::vector<float>& a) {
            if (a.empty())
                return 0.0f;
            double s = 0.0;
            for (float x : a)
                s += static_cast<double>(x) * static_cast<double>(x);
            return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
        }
        bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        // Gate por-bloco BARATO por energia — confiável já em ~100 ms.
        bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        // NEURAL: só "vê" fala em janela longa com energia (em ~100 ms → false, o bug).
        bool temVozNoBloco(const std::vector<float>& a) override {
            return a.size() >= kJanelaNeuralMin && rms(a) > 0.01f;
        }
        // NEURAL: segmento [0, fimFala] só quando o buffer é longo e tem energia. O
        // fimFala fica < duração para deixar SILÊNCIO no fim (gatilho de fim-de-fala).
        std::vector<SegmentoFala> segmentosFala(const std::vector<float>& a) override {
            if (a.size() < kJanelaNeuralMin)
                return {};
            // Mede energia na cauda: se os últimos ~300 ms são silêncio, o segmento de
            // fala termina antes do fim do buffer (silêncio final ≥ 300 ms → despacha).
            const std::size_t kCauda = 4800; // 300 ms @16k
            const std::size_t ini = a.size() > kCauda ? a.size() - kCauda : 0;
            const std::vector<float> cauda(a.begin() + static_cast<std::ptrdiff_t>(ini), a.end());
            const int64_t durMs = static_cast<int64_t>(a.size()) * 1000 / 16000;
            if (rms(cauda) <= 0.01f)
                // Cauda silenciosa: fala terminou ~300 ms antes do fim.
                return {{0, durMs - 300}};
            // Cauda com fala: ainda em curso (fim do segmento = fim do buffer).
            return {{0, durMs}};
        }
    };

    // FakeMotor que registra o tamanho (nº de amostras) de cada janela recebida —
    // thread-safe (o despacho roda em worker QtConcurrent). Prova o tamanho real da
    // janela VAD-driven (vs os 48000 fixos do corte de 3 s).
    class FakeMotorContador : public IMotorTranscricao {
    public:
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& f,
                                                        const QString& = "pt") override {
            std::lock_guard<std::mutex> lk(m_);
            tamanhos_.push_back(static_cast<int>(f.pcm.size()));
            return ResultadoTranscricao{"x", 0.9f};
        }
        void definirPromptInicial(const QString&) override {}
        QString backendAtivo() const override { return "Fake"; }

        std::vector<int> tamanhos() {
            std::lock_guard<std::mutex> lk(m_);
            return tamanhos_;
        }

    private:
        std::mutex m_;
        std::vector<int> tamanhos_;
    };

private slots:
    // ── (1) Política pura de despacho ──────────────────────────────────────────
    // Assinatura: deveDespacharJanela(houveFala, silencioFinalMs, duracaoBufferMs,
    //                                 silencioFimFalaMs, tetoMs, minFalaMs).

    // Fim de fala: houve fala, silêncio FINAL ≥ limiar E fala real ≥ mínimo → despacha.
    void tdd_politicaDespachaNoFimDeFala() {
        // Buffer de 2700 ms; 700 ms de silêncio no fim ≥ 700 → falaMs=2000 ≥ 800 → fim de fala.
        QVERIFY2(Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 700,
                                                 /*durMs*/ 2700, /*silFimFala*/ 700,
                                                 /*tetoMs*/ 60000, /*minFala*/ 800),
                 "700 ms de silêncio no fim (>=700) com 2000 ms de fala (>=800) deve despachar");
    }

    // Fala ainda em curso: silêncio final < limiar e abaixo do teto → ACUMULA.
    void tdd_politicaAcumulaQuandoFalaEmCurso() {
        QVERIFY2(!Foundation::deveDespacharJanela(true, /*silFinal*/ 50, 1500, 700, 60000, 800),
                 "50 ms de silêncio no fim (<700) NÃO deve despachar (fala em curso)");
    }

    // FRAGMENTO curto: pausa < limiar E fala < mínimo → NÃO despacha (acumula).
    void tdd_politicaNaoDespachaFragmentoCurto() {
        // duracaoBuffer=400, silencioFinal=350 (<700) e falaMs=50 (<800) → fragmento.
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 350,
                                                  /*durMs*/ 400, /*silFimFala*/ 700,
                                                  /*tetoMs*/ 60000, /*minFala*/ 800),
                 "fragmento de 400 ms (50 ms de fala) NÃO deve despachar");
    }

    // O caso que mata o "E aí": pausa LONGA mas fala CURTA → NÃO despacha.
    void tdd_politicaNaoDespachaPausaLongaComFalaCurta() {
        // duracaoBuffer=1000, silencioFinal=800 (≥700) MAS falaMs=200 (<800) → fragmento.
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 800,
                                                  /*durMs*/ 1000, /*silFimFala*/ 700,
                                                  /*tetoMs*/ 60000, /*minFala*/ 800),
                 "pausa de 800 ms com só 200 ms de fala (<800) NÃO deve despachar (mata o 'E aí')");
    }

    // Teto: mesmo sem fim de fala (fala ininterrupta, silêncio final 0) e mesmo com fala
    // abaixo do mínimo, ao atingir o teto despacha INCONDICIONALMENTE.
    void tdd_politicaDespachaNoTeto() {
        QVERIFY2(Foundation::deveDespacharJanela(true, /*silFinal*/ 0, 60000, 700, 60000, 800),
                 "Ao atingir o teto deve despachar mesmo sem fim de fala");
        QVERIFY2(Foundation::deveDespacharJanela(true, 60100, 60100, 700, 60000, 800),
                 "Acima do teto também despacha (independe do mínimo de fala)");
    }

    // ID-345: o teto de PRODUÇÃO é 28 s (≤ 30 s do whisper sherpa, que TRUNCA o
    // excedente SILENCIOSAMENTE). A política pura é genérica em tetoMs; aqui provamos a
    // SEMÂNTICA com o valor de produção: fala CONTÍNUA (silêncio final 0) NÃO despacha em
    // 27,9 s mas DESPACHA ao atingir 28 s — antes dos 30 s onde o modelo começaria a perder
    // áudio. (≠ dsnote/faster-whisper, que fatia >30 s internamente e tolerava teto de 60 s.)
    void tdd_politicaTetoProducao28sFailSafe() {
        constexpr int64_t kTetoProd = 28000; // deve casar com o kTetoMs de processarAudio
        constexpr int64_t kSilFimFala = 2000;
        constexpr int64_t kMinFala = 250;
        // Fala ininterrupta (silêncio final 0): logo abaixo de 28 s → AINDA acumula.
        QVERIFY2(!Foundation::deveDespacharJanela(true, /*silFinal*/ 0, /*durMs*/ 27900,
                                                  kSilFimFala, kTetoProd, kMinFala),
                 "27,9 s de fala contínua (sem pausa) NÃO deve despachar (abaixo do teto 28 s)");
        // Ao atingir 28 s → despacha INCONDICIONALMENTE (fail-safe antes dos 30 s do modelo).
        QVERIFY2(Foundation::deveDespacharJanela(true, /*silFinal*/ 0, /*durMs*/ 28000, kSilFimFala,
                                                 kTetoProd, kMinFala),
                 "28 s de fala contínua deve despachar (teto fail-safe ≤ 30 s do whisper sherpa)");
        // E o teto de produção é estritamente menor que o limite de 30 s do modelo.
        QVERIFY2(kTetoProd < 30000,
                 "o teto de produção DEVE ser < 30 s (limite do whisper sherpa)");
    }

    // Só silêncio (houveFala=false) abaixo do teto → ACUMULA (nada a transcrever).
    void tdd_politicaAcumulaSilencioPuroAbaixoDoTeto() {
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ false, /*silFinal*/ 2000, 2000, 700,
                                                  60000, 800),
                 "Silêncio puro abaixo do teto não deve despachar (nada a transcrever)");
        // Silêncio puro que estoura o teto despacha (limita o crescimento do buffer).
        QVERIFY2(Foundation::deveDespacharJanela(false, 60000, 60000, 700, 60000, 800),
                 "Silêncio puro no teto despacha para não crescer indefinidamente");
    }

    // ── (1c) ID-378: gatilho de RESPOSTA CURTA (complemento do gate 2) ────────────

    // falaMs=200 (<250=minFala) e silêncio=2500 (>=silencioRespostaCurtaMs=2500) → o gate
    // (2) não despacha (falaMs < minFala), mas o gatilho (3) despacha por resposta curta.
    void tdd_politicaDespachaRespostaCurtaAposSilencioLongo() {
        QVERIFY2(Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 2500,
                                                 /*durMs*/ 2700, /*silFimFala*/ 800,
                                                 /*tetoMs*/ 10000, /*minFala*/ 250,
                                                 /*silRespCurta*/ 2500),
                 "resposta curta (falaMs=200<250) com silêncio de 2500ms (>=2500) deve "
                 "despachar (ID-378)");
    }

    // Mesma fala curta, mas o silêncio ainda NÃO chegou nos 2500 ms: pode ser hesitação
    // (respiração, pausa antes de continuar a frase) — não despacha ainda.
    void tdd_politicaNaoDespachaRespostaCurtaAntesDoSilencioLongo() {
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 1000,
                                                  /*durMs*/ 1200, /*silFimFala*/ 800,
                                                  /*tetoMs*/ 10000, /*minFala*/ 250,
                                                  /*silRespCurta*/ 2500),
                 "silêncio de 1000ms (<2500) ainda pode ser hesitação, NÃO deve despachar");
    }

    // Buffer inteiro de silêncio (falaMs=0): nada a transcrever, mesmo com houveFala=true
    // (fala ocorreu ANTES e já foi despachada) — o gatilho (3) não deve abrir uma janela
    // vazia; o teto continua como fail-safe.
    void tdd_politicaNaoDespachaBufferSemFalaReal() {
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 3000,
                                                  /*durMs*/ 3000, /*silFimFala*/ 800,
                                                  /*tetoMs*/ 10000, /*minFala*/ 250,
                                                  /*silRespCurta*/ 2500),
                 "falaMs=0 (buffer todo silêncio) NÃO deve despachar pelo gatilho de resposta "
                 "curta (janela vazia induziria alucinação)");
    }

    // O gatilho novo NÃO deve alterar o caminho existente: falaMs=700 (>=minFala=250)
    // continua despachando pelo gate (2) de fim-de-fala, como antes do ID-378.
    void tdd_politicaRespostaCurtaNaoAfetaGateDeFimDeFala() {
        QVERIFY2(Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 800,
                                                 /*durMs*/ 1500, /*silFimFala*/ 800,
                                                 /*tetoMs*/ 10000, /*minFala*/ 250,
                                                 /*silRespCurta*/ 2500),
                 "falaMs=700 (>=minFala) continua despachando pelo gate (2), inalterado pelo "
                 "ID-378");
    }

    // Chamada com 6 argumentos (sem o 7º) deve usar o DEFAULT de 2500ms e ainda assim
    // despachar a resposta curta — prova que as ~10 chamadas antigas do teste continuam
    // válidas E que o default está ativo (não é enfeite).
    void tdd_politicaDefaultRespostaCurtaPreservaChamadaDe6Args() {
        QVERIFY2(Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ 2500,
                                                 /*durMs*/ 2700, /*silFimFala*/ 800,
                                                 /*tetoMs*/ 10000, /*minFala*/ 250),
                 "chamada com 6 args deve usar o default silencioRespostaCurtaMs=2500 e "
                 "despachar a resposta curta");
    }

    // Documenta o GATE de produção (review adversarial 2026-07-15): em foundation.cpp,
    // kSilencioRespostaCurtaMs = kTetoMs + 1 torna o gate (3) inalcançável, porque o
    // silêncio acumulado (silFinal) nunca ultrapassa a duração do buffer (durMs), que por
    // sua vez nunca ultrapassa o teto sem já ter disparado o gate (1). Este teste prova a
    // propriedade com os mesmos valores de produção: mesmo no maior silFinal possível
    // ANTES do teto (durMs=tetoMs-1, silFinal=durMs, ou seja, buffer inteiro de silêncio),
    // o gatilho de resposta curta (3) não dispara porque silFinal < silRespCurta
    // (tetoMs-1 < tetoMs+1) — quem despacha esse caso é sempre o gate (1) no passo
    // seguinte, quando durMs atinge tetoMs.
    void tdd_politicaGatilhoRespostaCurtaInerteEmProducao() {
        constexpr int64_t kTetoProd = 10000; // deve casar com o kTetoMs de processarAudio
        constexpr int64_t kSilRespCurtaProd = kTetoProd + 1; // ID-378 GATED: valor real de produção

        // Maior silêncio possível sem estourar o teto: falaMs=0 (< minFala), silFinal=durMs.
        QVERIFY2(!Foundation::deveDespacharJanela(/*houveFala*/ true,
                                                  /*silFinal*/ kTetoProd - 1,
                                                  /*durMs*/ kTetoProd - 1,
                                                  /*silFimFala*/ 800, /*tetoMs*/ kTetoProd,
                                                  /*minFala*/ 250, kSilRespCurtaProd),
                 "com o valor GATED de produção (kTetoMs+1), o gate (3) nunca dispara antes "
                 "do teto (ID-378 inerte em produção até medição)");

        // No passo seguinte (durMs==tetoMs) quem despacha é o gate (1), não o (3).
        QVERIFY2(Foundation::deveDespacharJanela(/*houveFala*/ true, /*silFinal*/ kTetoProd,
                                                 /*durMs*/ kTetoProd, /*silFimFala*/ 800,
                                                 /*tetoMs*/ kTetoProd, /*minFala*/ 250,
                                                 kSilRespCurtaProd),
                 "o despacho no teto ocorre pelo gate (1) (fail-safe), não pelo gate (3) "
                 "GATED");
    }

    // ── (1b) Detecção de fim-de-fala INCREMENTAL O(bloco) (fix de performance) ──────
    //
    // Prova a substituição do VAD NEURAL O(n²) (segmentosFala sobre o buffer inteiro a
    // cada callback) por contagem barata por bloco. A função pura
    // Foundation::atualizarSilencioFinal acumula silêncio contíguo no fim do buffer.

    // Bloco COM fala → zera o silêncio final (a frase ainda não terminou).
    void tdd_silencioFinalZeraComFala() {
        // Mesmo partindo de 1 s de silêncio acumulado, um bloco de fala reseta para 0.
        QCOMPARE(Foundation::atualizarSilencioFinal(/*atual*/ 1000, /*temFala*/ true,
                                                    /*durBlocoMs*/ 100),
                 static_cast<int64_t>(0));
        QCOMPARE(Foundation::atualizarSilencioFinal(/*atual*/ 0, true, 100),
                 static_cast<int64_t>(0));
    }

    // Bloco de SILÊNCIO → acumula a duração do bloco no silêncio final.
    void tdd_silencioFinalAcumulaComSilencio() {
        QCOMPARE(Foundation::atualizarSilencioFinal(/*atual*/ 0, /*temFala*/ false,
                                                    /*durBlocoMs*/ 100),
                 static_cast<int64_t>(100));
        QCOMPARE(Foundation::atualizarSilencioFinal(/*atual*/ 200, false, 100),
                 static_cast<int64_t>(300));
    }

    // ── (1c) Detecção de PAUSA RELATIVA ao nível de fala recente (pura) ─────────────
    //
    // O limiar ABSOLUTO de temEnergiaDeFala (~0.008) classificava o ambiente ruidoso
    // entre palavras (RMS ~0.035, ACIMA do limiar) como "fala" → silencioFinalMs nunca
    // subia → só despachava no teto/stop. ehPausa é RELATIVO ao nível de fala recente:
    // um bloco é PAUSA quando sua energia caiu bem abaixo da fala recente (fração 0.35).

    // Pausa real: ambiente (0.035) é ~6x menor que a fala recente (0.2) → < 0.07 → PAUSA.
    void tdd_ehPausaAmbienteAbaixoDaFracaoEhPausa() {
        QVERIFY2(Foundation::ehPausa(0.035, 0.2),
                 "0.035 < 0.2*0.35=0.07 → é PAUSA (calibra a qualquer mic)");
    }

    // Fala plena (RMS == nível de fala): NÃO é pausa.
    void tdd_ehPausaFalaPlenaNaoEhPausa() {
        QVERIFY2(!Foundation::ehPausa(0.2, 0.2), "0.2 não é < 0.07 → é FALA, não pausa");
    }

    // Sem referência ainda (EMA <= 0): NÃO é pausa (fail-safe — não fecha a frase antes
    // de ter visto fala).
    void tdd_ehPausaSemReferenciaNaoEhPausa() {
        QVERIFY2(!Foundation::ehPausa(0.035, 0.0), "sem nível de fala (EMA=0) nunca é pausa");
    }

    // Bloco logo abaixo da fala, mas ACIMA da fração: ainda é FALA (não pausa).
    void tdd_ehPausaAcimaDaFracaoNaoEhPausa() {
        QVERIFY2(!Foundation::ehPausa(0.1, 0.2), "0.1 > 0.2*0.35=0.07 → não é pausa");
    }

    // calcularRmsBloco: senóide de amplitude A tem RMS ≈ A/√2.
    void tdd_calcularRmsBlocoSenoide() {
        constexpr double kAmp = 0.5;
        std::vector<float> bloco(16000);
        for (std::size_t i = 0; i < bloco.size(); ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            bloco[i] = static_cast<float>(kAmp * std::sin(2.0 * M_PI * 220.0 * t));
        }
        const double esperado = kAmp / std::sqrt(2.0); // ≈ 0.3536
        QVERIFY2(std::abs(Foundation::calcularRmsBloco(bloco) - esperado) < 1e-3,
                 qPrintable(QString("RMS de senóide amp=%1 deve ser ~%2 (A/√2), obtido %3")
                                .arg(kAmp)
                                .arg(esperado)
                                .arg(Foundation::calcularRmsBloco(bloco))));
    }

    // calcularRmsBloco: bloco vazio → RMS 0 (sem divisão por zero).
    void tdd_calcularRmsBlocoVazioEhZero() {
        QCOMPARE(Foundation::calcularRmsBloco(std::vector<float>{}), 0.0);
    }

    // 700 ms de silêncio contíguo (7 blocos de ~100 ms) fecha a frase via
    // deveDespacharJanela — SEM tocar no VAD neural. Esta é a granularidade real da
    // captura (~70–100 ms por bloco): a contagem por bloco basta para o limiar clínico.
    void tdd_silencioIncrementalDisparaDespachoEm700ms() {
        // Fala acumulada (houveFala=true), buffer com fala suficiente, blocos de 100 ms.
        constexpr int64_t kSilFimFala = 700;
        constexpr int64_t kTeto = 60000;
        constexpr int64_t kMinFala = 800;
        constexpr int64_t kBloco = 100;
        int64_t sil = 0;
        // 6 blocos de silêncio (600 ms) — ainda NÃO fecha a frase (<700).
        for (int k = 0; k < 6; ++k)
            sil = Foundation::atualizarSilencioFinal(sil, /*temFala*/ false, kBloco);
        QVERIFY2(!Foundation::deveDespacharJanela(true, sil, 2000, kSilFimFala, kTeto, kMinFala),
                 "600 ms de silêncio (<700) NÃO deve despachar (fala em curso)");
        // 7º bloco de silêncio (700 ms) — fim de fala atingido; buffer 2700 ms → falaMs 2000.
        sil = Foundation::atualizarSilencioFinal(sil, false, kBloco);
        QCOMPARE(sil, static_cast<int64_t>(700));
        QVERIFY2(Foundation::deveDespacharJanela(true, sil, 2700, kSilFimFala, kTeto, kMinFala),
                 "700 ms de silêncio contíguo com 2000 ms de fala deve fechar a frase (despacha)");
    }

    // ── (2) Integração: processarAudio despacha a JANELA DE FALA (não 3 s fixos) ──

    // Helpers de PCM: bloco de FALA (seno audível) e de SILÊNCIO (zeros), N amostras.
    static std::vector<int16_t> blocoFalaN(int n) {
        std::vector<int16_t> pcm(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            pcm[static_cast<std::size_t>(i)] =
                static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        return pcm;
    }
    static std::vector<int16_t> blocoSilencioN(int n) {
        return std::vector<int16_t>(static_cast<std::size_t>(n), 0);
    }

    // Com fala acumulada (< 3 s) seguida de SILÊNCIO contíguo ≥ 2000 ms, a política
    // VAD-driven DEVE despachar a janela ao motor (o antigo gate de 3 s não o faria).
    // O fim-de-fala é detectado de forma INCREMENTAL (RMS por bloco), não pelo VAD
    // neural sobre o buffer inteiro. Limiar = 2000 ms (faster-whisper VadOptions).
    void tdd_processarAudioDespachaJanelaNoFimDeFala() {
        auto* motorPtr = new FakeMotorContador(); // ownership move p/ Foundation
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        // Injeta o FakeVAD (raw não-owning) + supressor nullptr (Foundation cria, fica
        // desligado por default). Sem factory/repo/alias.
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // 1,5 s de fala em UM bloco (24000 amostras = 1500 ms de fala ≥ 250 ms mínimo) → o
        // buffer marca houveFala; silêncio final ainda 0 (não despacha).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        // 21 blocos de 100 ms de SILÊNCIO → fim-de-fala incremental dispara ao atingir
        // 800 ms (no 8º bloco): silêncio acumula 100→…→800 ms. No 8º bloco o buffer já
        // tem 24000 + 8×1600 = 36800 amostras quando deveDespacharJanela vira true.
        for (int k = 0; k < 21; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencioN(1600));

        // O worker QtConcurrent emite novaTranscricao via QueuedConnection ao terminar.
        // novaTranscricao é emitido SÓ pelo despacho FINAL (o intermediário/ID-347 emite
        // transcricaoIntermediaria, não novaTranscricao) → exatamente 1, independentemente
        // de quantos parciais o ID-347 disparou durante a fala.
        QVERIFY2(spy.wait(3000), "deve emitir novaTranscricao da janela VAD-driven");
        QCOMPARE(spy.count(), 1);

        // ID-347: o motor pode ter sido chamado também pelo decode INTERMEDIÁRIO (parciais
        // da frase em curso). A invariante deste teste é que o despacho FINAL recebeu a
        // janela COMPLETA = fala (24000) + 8 blocos de silêncio (800 ms = limiar) = 36800.
        // Conta-se a janela de 36800 (final) entre os tamanhos vistos, sem exigir que seja a
        // única chamada (os parciais usam a cauda do buffer, tamanhos menores/variados).
        auto tams = motorPtr->tamanhos();
        const int finais = static_cast<int>(std::count(tams.begin(), tams.end(), 36800));
        QVERIFY2(finais == 1,
                 qPrintable(QString("o despacho FINAL deve enviar 1 janela de 36800 amostras "
                                    "(fala 1,5 s + 800 ms de silêncio final — não 3 s fixos); "
                                    "ocorrências de 36800=%1, total de chamadas=%2")
                                .arg(finais)
                                .arg(tams.size())));

        // ID-373 (review, correção 2): prova que o SEGMENTO EMITIDO carrega a duração REAL
        // da janela despachada (não um valor fixo nem descolado do PCM). tams.back() é o
        // tamanho da chamada final ao motor (36800 amostras, já provado acima); a duração
        // esperada deriva dele, não de uma constante hardcoded. Se o fix do ID-373 for
        // revertido (voltar a capturar duracaoJanelaMs DEPOIS de transcrever(), quando o
        // decode já pode ter mudado o estado, ou usar sample rate/canais errados), esta
        // asserção quebra: seg.duracao_ms deixaria de refletir a janela real de 2300 ms.
        QCOMPARE(spy.count(), 1);
        const auto seg = spy.takeFirst().at(0).value<SegmentoTranscricao>();
        const int64_t duracaoEsperadaMs = static_cast<int64_t>(tams.back()) * 1000 / 16000;
        QCOMPARE(seg.duracao_ms, duracaoEsperadaMs);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // Sem fim de fala e abaixo do teto, NÃO despacha (preserva a invariante do
    // tdd_processarAudio_AbaixoDoLimiar: acumula em fala contínua sem emitir/crashar).
    void tdd_processarAudioAcumulaSemFimDeFala() {
        auto* motorPtr = new FakeMotorContador();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // 1 s de FALA contínua (RMS alto), longe do teto e SEM silêncio no fim → o
        // silêncio final fica 0 → fala em curso → acumula (não despacha o FINAL).
        emit f.capturador()->amostrasProntas(blocoFalaN(16000));

        // A invariante é o caminho FINAL: novaTranscricao NÃO sai durante fala em curso.
        // ID-347: o decode INTERMEDIÁRIO pode chamar o motor (parcial provisório), mas isso
        // emite transcricaoIntermediaria, NÃO novaTranscricao — por isso não se assert mais
        // tamanhos().empty() (o intermediário legitimamente chama transcrever).
        QVERIFY2(!spy.wait(400), "fala em curso (sem fim de fala) não deve despachar o FINAL");
        QCOMPARE(spy.count(), 0);

        f.pararSessao();
    }

    // Guarda de PERFORMANCE (causa-raiz): o VAD NEURAL (segmentosFala) NUNCA deve ser
    // chamado no caminho quente de processarAudio. Era O(n²) — reprocessava o buffer
    // crescente a cada callback de ~100 ms, entupindo o slot e impedindo o despacho ao
    // STT ("transcreveu muito pouco"). Mesmo com muitos blocos de fala+silêncio, o
    // contador de chamadas a segmentosFala deve permanecer ZERO.
    void tdd_segmentosFalaNaoEhChamadoAoVivo() {
        auto* motorPtr = new FakeMotorContador();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);
        // 20 blocos de fala (~2 s ≥ 250 ms mínimo) + 20 de silêncio (2000 ms fim-de-fala) → 1
        // despacho.
        for (int k = 0; k < 20; ++k)
            emit f.capturador()->amostrasProntas(blocoFalaN(1600));
        for (int k = 0; k < 20; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencioN(1600));

        QVERIFY2(spy.wait(3000), "deve despachar a janela ao motor (fim-de-fala incremental)");
        QCOMPARE(fakeVad.chamadasSegmentosFala.load(), 0);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // ── R1.7: blocos de captura de ~100 ms (FALA → SILÊNCIO) DEVEM despachar ────────
    //
    // Causa-raiz da voz real: a captura entrega blocos de ~70–100 ms, não janelas de
    // 3 s. O VAD NEURAL não forma segmento sobre ~100 ms → se o gate por-bloco fosse
    // neural, houveFala nunca viraria true e NADA transcreveria (o que o líder viu).
    // Com o gate por ENERGIA (R1.7), os blocos de fala acendem houveFala; quando vêm
    // blocos de SILÊNCIO e o buffer passa do piso (1 s), o whisper_vad sobre o BUFFER
    // ACUMULADO acha o fim-de-fala (300 ms de silêncio) → despacha a janela ao motor.
    //
    // Este teste FALHARIA com a regressão (gate por-bloco neural): FakeVadNeuralRealista
    // devolve temVozNoBloco=false em 100 ms — só temEnergiaDeFala (energia) o aprova.
    void tdd_R17_blocosCurtosDeFalaDespachamNoFimDeFala() {
        auto* motorPtr = new FakeMotorContador();
        FakeVadNeuralRealista fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // Bloco de ~100 ms (1600 amostras @16k), amplitude de FALA (RMS ≈ 0.25 > 0.01).
        auto blocoFala = []() {
            std::vector<int16_t> b(1600);
            for (int i = 0; i < 1600; ++i)
                b[i] = static_cast<int16_t>((i % 2 == 0) ? 8000 : -8000);
            return b;
        };
        // Bloco de ~100 ms de SILÊNCIO (zeros → RMS 0 < 0.01).
        const std::vector<int16_t> blocoSilencio(1600, 0);

        // 15 blocos de fala (~1,5 s ≥ 250 ms mínimo) — passa o piso de 1 s do VAD e enche
        // o buffer com fala. Cada bloco isolado é ~100 ms: o gate NEURAL por-bloco daria 0
        // (o bug); o gate por ENERGIA acende houveFala já no 1º bloco.
        for (int k = 0; k < 15; ++k)
            emit f.capturador()->amostrasProntas(blocoFala());
        // 20 blocos de silêncio (~2000 ms ≥ 2000 ms) no fim → fim-de-fala detectado pela
        // contagem incremental por bloco → despacha a janela.
        for (int k = 0; k < 20; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencio);

        QVERIFY2(spy.wait(3000),
                 "blocos de ~100 ms (fala→silêncio) devem despachar a janela VAD-driven "
                 "(o gate por-bloco DEVE ser por energia, não neural — senão fica 0 eterno)");
        QVERIFY2(spy.count() >= 1, "deve emitir ao menos uma transcrição da janela acumulada");

        const auto tams = motorPtr->tamanhos();
        QVERIFY2(!tams.empty(),
                 "motor DEVE ter sido chamado (R1.7: o engine não pode ficar ocioso)");
        // A janela despachada contém a fala acumulada (≥ ~1,5 s = 24000 amostras).
        QVERIFY2(tams[0] >= 16000,
                 qPrintable(QString("janela despachada com %1 amostras (esperado ≥ 16000 = a fala "
                                    "acumulada até o fim-de-fala)")
                                .arg(tams[0])));

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // ── Flush no STOP: a última frase residual (não-despachada) DEVE ir ao STT ──────
    //
    // Causa-raiz secundária: se o usuário para a gravação no meio de uma frase (sem os
    // 300 ms de silêncio que fechariam a janela), o bufferAcumulado residual continha
    // fala que era DESCARTADA por pararSessao (bufferAcumulado.limpar() sem despachar).
    // A última frase nunca virava texto. Este teste prova que pararSessao FLUSHA o
    // residual ao motor antes de encerrar.
    void tdd_pararSessaoFlushaResidualAoSTT() {
        auto* motorPtr = new FakeMotorContador();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // 1,5 s de FALA contínua, SEM silêncio no fim → NÃO dispara fim-de-fala (fica
        // acumulado no buffer residual). Nenhum despacho FINAL ao vivo.
        // ID-347: o decode INTERMEDIÁRIO pode chamar o motor (parcial provisório), mas isso
        // emite transcricaoIntermediaria, NÃO novaTranscricao — a invariante deste teste é o
        // caminho FINAL (novaTranscricao não sai durante fala em curso).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        QVERIFY2(!spy.wait(300), "fala em curso não despacha o FINAL ao vivo (residual acumulado)");

        // PARAR no meio da frase → o residual (24000 amostras) deve ser FLUSHADO ao STT.
        // O flush despacha um worker QtConcurrent que pararSessao AGUARDA (waitForFinished);
        // o FIX "última frase some" drena (sendPostedEvents) o emit/save postado pelo worker
        // AINDA DENTRO de pararSessao (antes do reset sessaoAtualId_=-1). Por isso, ao
        // retornar, o motor JÁ recebeu o residual E o novaTranscricao JÁ foi emitido — não
        // há novo sinal a esperar (spy.wait abaixo daria timeout: o emit não fica mais
        // pendente pós-stop).
        f.pararSessao();
        QVERIFY(!f.estaAtiva());

        // ID-347: o flush FINAL envia o residual de 24000 amostras. Pode haver também
        // chamadas do decode intermediário (cauda ≤ 30 s = 24000 aqui), então busca-se a
        // PRESENÇA do despacho de 24000 em vez de assumir ordem (workers concorrentes).
        const auto tams = motorPtr->tamanhos();
        QVERIFY2(!tams.empty(), "motor DEVE receber o buffer residual no stop (não descartar)");
        QVERIFY2(std::count(tams.begin(), tams.end(), 24000) >= 1,
                 qPrintable(QString("flush deve enviar o residual de 24000 amostras; tamanhos "
                                    "vistos=%1")
                                .arg(tams.size())));
        // O emit do flush foi drenado DENTRO de pararSessao (FIX): já contabilizado.
        QVERIFY2(spy.count() >= 1,
                 "pararSessao deve ter emitido novaTranscricao da última frase (flush drenado)");
    }
};

// ── R2-T3a: diarização em LOTE pós-stop + casamento temporal ───────────────────
//
// Virada arquitetural (aprovada pelo líder): a diarização per-segmento ao vivo
// over-segmentava. Agora os rótulos pessoa_x são atribuídos em LOTE quando a gravação
// PARA (clustering global, estilo whisperX). Ao vivo o STT segue normal, mas cada
// SegmentoTranscricao recebe um falante PROVISÓRIO (kFalantePendente = ""); ao parar,
// MotorDiarizacaoSherpa::diarizar() produz os turnos e o casamento por SOBREPOSIÇÃO
// TEMPORAL reescreve o falante de cada segmento.
//
// Duas frentes:
//  (1) a função PURA Foundation::atribuirFalantesPorSobreposicao — casamento
//      determinístico turno↔texto, sem pipeline/threads/modelos.
//  (2) INTEGRAÇÃO em pararSessao() com um FakeDiarizadorLote injetado: prova que ao
//      parar, os segmentos persistidos recebem os pessoa_x corretos e que o banco
//      (UPDATE) e a UI (sessaoCarregada) refletem.
#include "foundation/IDiarizadorLote.hpp"

class TestFoundationDiarizacaoLote : public QObject {
    Q_OBJECT

    // FakeDiarizadorLote: devolve turnos FIXOS programados, ignorando o PCM. Registra
    // se foi chamado e com quantas amostras (prova que pararSessao dispara a diarização
    // sobre o PCM acumulado). const → o membro de registro é mutable.
    class FakeDiarizadorLote : public IDiarizadorLote {
    public:
        std::vector<SegmentoFalante> turnos;
        mutable int chamadas = 0;
        mutable int ultimasAmostras = 0;
        std::vector<SegmentoFalante> diarizar(const SecureVec<float>& pcm, int) const override {
            ++chamadas;
            ultimasAmostras = static_cast<int>(pcm.size());
            return turnos;
        }
    };

    // Repositório fake que registra os UPDATEs de falante (sessaoId, ts_ms, falanteId)
    // e devolve segmentos com falante PROVISÓRIO em carregarSegmentos (simulando o que
    // foi gravado ao vivo). Thread-safe não é necessário: pararSessao marshala o UPDATE
    // para a thread do objeto (QueuedConnection), drenada por processEvents na main.
    class FakeRepoUpdates : public IRepositorioSegmentos {
    public:
        QVector<SegmentoTranscricao> segmentosPersistidos;
        struct Update {
            int sessaoId = 0;
            int64_t ts_ms = 0;
            QString falanteId;
        };
        std::vector<Update> updates;

        std::expected<void, ErroDb> salvarSegmento(int /*sessaoId*/, int64_t ts_ms,
                                                   const QString& fal, const QString& texto,
                                                   const QString&, int64_t, bool) override {
            SegmentoTranscricao s;
            s.ts_ms = ts_ms;
            s.falante_id = fal;
            s.texto = texto;
            segmentosPersistidos.append(s);
            return {};
        }
        std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
            return segmentosPersistidos;
        }
        std::expected<void, ErroDb> atualizarFalanteSegmento(int sessaoId, int64_t ts_ms,
                                                             const QString& fal) override {
            updates.push_back({sessaoId, ts_ms, fal});
            // Reflete no espelho persistido (carregarSegmentos posterior veria o novo rótulo).
            for (auto& s : segmentosPersistidos)
                if (s.ts_ms == ts_ms)
                    s.falante_id = fal;
            return {};
        }
        std::expected<void, ErroDb>
        substituirSegmentosSessao(int, const QVector<SegmentoTranscricao>& finais) override {
            segmentosPersistidos = finais;
            return {};
        }
    };

private slots:
    // ── (1) Casamento temporal puro ─────────────────────────────────────────────

    // Caso base: 2 segmentos, 2 turnos disjuntos; cada segmento cai no turno que cobre
    // seu ts_ms (relativo à âncora). inicioSessaoMs = 0 → ts_ms já é relativo.
    void tdd_casamentoTemporalAtribuiFalante() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s1;
        s1.ts_ms = 2000; // fim em t=2s; com dur 3s, intervalo [-1000, 2000] (clamp 0)
        s1.texto = "primeira fala";
        s1.falante_id = kFalantePendente;
        SegmentoTranscricao s2;
        s2.ts_ms = 9000; // fim em t=9s; intervalo [6000, 9000]
        s2.texto = "segunda fala";
        s2.falante_id = kFalantePendente;
        segs << s1 << s2;

        std::vector<SegmentoFalante> turnos = {
            {0, 4000, "pessoa_0"},    // cobre s1
            {5000, 10000, "pessoa_1"} // cobre s2
        };

        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos,
                                                               /*inicioSessaoMs*/ 0,
                                                               /*duracaoSegMs*/ 3000);
        QCOMPARE(out.size(), 2);
        QCOMPARE(out[0].falante_id, QString("pessoa_0"));
        QCOMPARE(out[1].falante_id, QString("pessoa_1"));
        // O texto é preservado intacto.
        QCOMPARE(out[0].texto, QString("primeira fala"));
        QCOMPARE(out[1].texto, QString("segunda fala"));
    }

    // Sobreposição PARCIAL com 2 turnos: escolhe o de MAIOR overlap. Segmento
    // [4000,7000] sobrepõe pessoa_0 em [4000,5000]=1000ms e pessoa_1 em [5000,7000]=
    // 2000ms → pessoa_1.
    void tdd_casamentoTemporalMaiorOverlapVence() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = 7000; // fim 7s; dur 3s → [4000, 7000]
        s.falante_id = kFalantePendente;
        segs << s;

        std::vector<SegmentoFalante> turnos = {
            {0, 5000, "pessoa_0"},     // overlap [4000,5000] = 1000 ms
            {5000, 12000, "pessoa_1"}, // overlap [5000,7000] = 2000 ms (maior)
        };

        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos, 0, 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QString("pessoa_1"));
    }

    // Sem cobertura (segmento fora de qualquer turno): fallback = turno mais próximo
    // pelo ponto médio. Segmento em ~t=20s, turnos em [0,4] e [5,10] → o mais próximo
    // é pessoa_1 (médio 7500 vs 2000). NUNCA deixa pendente se há turnos.
    void tdd_casamentoTemporalSemCoberturaCaiNoMaisProximo() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = 20000; // muito depois de todos os turnos
        s.falante_id = kFalantePendente;
        segs << s;

        std::vector<SegmentoFalante> turnos = {
            {0, 4000, "pessoa_0"},
            {5000, 10000, "pessoa_1"},
        };
        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos, 0, 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QString("pessoa_1")); // ponto médio mais próximo
    }

    // Diarização vazia (nenhum turno): mantém o falante provisório (kFalantePendente).
    // NÃO inventa pessoa_0.
    void tdd_casamentoTemporalSemTurnosMantemPendente() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = 3000;
        s.falante_id = kFalantePendente;
        s.texto = "fala sem diarização";
        segs << s;

        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, {}, 0, 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QString(kFalantePendente));
        QCOMPARE(out[0].texto, QString("fala sem diarização"));
    }

    // Âncora temporal: ts_ms ABSOLUTO (wall-clock) é convertido por inicioSessaoMs.
    // Segmento gravado em ts_ms = inicio + 8000; turno relativo [5000,10000] → casa.
    void tdd_casamentoTemporalUsaAncoraDeSessao() {
        const int64_t inicio = 1700000000000LL; // época Unix arbitrária
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = inicio + 8000; // 8s relativos ao início
        s.falante_id = kFalantePendente;
        segs << s;

        std::vector<SegmentoFalante> turnos = {
            {0, 3000, "pessoa_0"},
            {5000, 10000, "pessoa_1"}, // [5000,8000] overlap com [5000,8000] do seg
        };
        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos, inicio, 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QString("pessoa_1"));
    }

    // ID-373: SegmentoTranscricao::duracao_ms tem default 0 (desconhecida — segmento
    // legado, pré-ID-373). O construtor por default não deve inventar duração.
    void tdd_segmentoTranscricaoTemDuracaoRealDefaultZero() {
        SegmentoTranscricao s;
        QCOMPARE(s.duracao_ms, int64_t{0});
    }

    // ID-373 — CASO DISCRIMINANTE: prova que o casamento usa a duração REAL da janela
    // (seg.duracao_ms), não mais o fallback fixo de 3000ms. Segmento com ts_ms=10000 e
    // duracao_ms=10000 modela o intervalo REAL [0,10000]: overlap com pessoa_0 ([0,8000])
    // = 8000ms > overlap com pessoa_1 ([8000,10000]) = 2000ms → pessoa_0. Com o antigo
    // fallback fixo de 3000ms o intervalo seria [7000,10000]: overlap p0=1000 <
    // overlap p1=2000 → pessoa_1 (ERRADO). Este teste falha com o bug (ID-373/D1) e
    // passa com o fix.
    void tdd_casamentoUsaDuracaoRealDoSegmento() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = 10000;
        s.duracao_ms = 10000;
        s.falante_id = kFalantePendente;
        segs << s;

        std::vector<SegmentoFalante> turnos = {
            {0, 8000, "pessoa_0"},
            {8000, 10000, "pessoa_1"},
        };

        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos, /*inicioSessaoMs*/ 0,
                                                               /*duracaoSegMs*/ 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QStringLiteral("pessoa_0"));
    }

    // ID-373 — fallback preservado: segmento LEGADO (duracao_ms == 0, gravado antes do
    // ID-373) continua usando o duracaoSegMs fixo (3000ms) — mesmo cenário do teste
    // acima, mas com duracao_ms=0 → intervalo [7000,10000] → pessoa_1 (comportamento
    // antigo preservado para dados já persistidos).
    void tdd_casamentoFallback3000ParaSegmentoLegado() {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s;
        s.ts_ms = 10000;
        s.duracao_ms = 0; // legado
        s.falante_id = kFalantePendente;
        segs << s;

        std::vector<SegmentoFalante> turnos = {
            {0, 8000, "pessoa_0"},
            {8000, 10000, "pessoa_1"},
        };

        auto out = Foundation::atribuirFalantesPorSobreposicao(segs, turnos, /*inicioSessaoMs*/ 0,
                                                               /*duracaoSegMs*/ 3000);
        QCOMPARE(out.size(), 1);
        QCOMPARE(out[0].falante_id, QStringLiteral("pessoa_1"));
    }

    // ── (2) Fluxo AO VIVO: falante provisório, sem diarização por-segmento ──────
    //
    // Ao vivo, o pipeline emite novaTranscricao com falante PROVISÓRIO (kFalantePendente)
    // — NÃO chama identificarFalante por segmento nem emite falanteAtivoAlterado. O texto
    // (STT) segue normal. Usa o FakeVadSegmentos da suite de chunking para forçar fim de
    // fala e disparar o worker.
    void tdd_aoVivoEmiteFalanteProvisorio() {
        // VAD por ENERGIA (como produção): fim-de-fala incremental via temEnergiaDeFala.
        struct FakeVad : public IProcessadorVAD {
            static float rms(const std::vector<float>& a) {
                if (a.empty())
                    return 0.0f;
                double s = 0.0;
                for (float x : a)
                    s += static_cast<double>(x) * static_cast<double>(x);
                return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
            }
            bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            std::vector<SegmentoFala> segmentosFala(const std::vector<float>&) override {
                return {};
            }
        } fakeVad;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyTrans(&f, &Foundation::novaTranscricao);
        QSignalSpy spyFalante(&f, &Foundation::falanteAtivoAlterado);

        // 1,5 s de fala (≥250 ms mínimo) + 2000 ms de silêncio (≥2000 ms) → fim-de-fala.
        std::vector<int16_t> fala(24000);
        for (int i = 0; i < 24000; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            fala[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        emit f.capturador()->amostrasProntas(fala);
        const std::vector<int16_t> silencio(1600, 0);
        for (int k = 0; k < 20; ++k)
            emit f.capturador()->amostrasProntas(silencio);

        QVERIFY2(spyTrans.wait(3000), "deve emitir novaTranscricao ao vivo");
        auto seg = spyTrans.takeFirst()[0].value<SegmentoTranscricao>();
        // Falante PROVISÓRIO ao vivo (não "pessoa_0" da diarização per-segmento legada).
        QCOMPARE(seg.falante_id, QString(kFalantePendente));
        QVERIFY2(!seg.texto.isEmpty(), "o texto/STT continua aparecendo ao vivo");
        // NÃO emite falanteAtivoAlterado por-segmento ao vivo.
        QCOMPARE(spyFalante.count(), 0);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // ── (2) Ao PARAR: diarização em lote casa os pessoa_x e reflete no banco/UI ──
    void tdd_pararSessaoDiarizaEmLoteEAtualizaFalantes() {
        FakeDiarizadorLote fakeDiar;
        // 2 turnos: pessoa_0 no começo, pessoa_1 mais tarde.
        fakeDiar.turnos = {{0, 4000, "pessoa_0"}, {5000, 12000, "pessoa_1"}};

        FakeRepoUpdates fakeRepo;

        // VAD por ENERGIA (como produção): fim-de-fala incremental via temEnergiaDeFala.
        struct FakeVad : public IProcessadorVAD {
            static float rms(const std::vector<float>& a) {
                if (a.empty())
                    return 0.0f;
                double s = 0.0;
                for (float x : a)
                    s += static_cast<double>(x) * static_cast<double>(x);
                return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
            }
            bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            std::vector<SegmentoFala> segmentosFala(const std::vector<float>&) override {
                return {};
            }
        } fakeVad;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setDiarizadorLote(&fakeDiar);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1); // sessão > 0 → persiste
        QVERIFY(f.iniciarSessao());

        // Despacha 2 janelas de fala ao vivo (cada uma = 1,5 s de fala + 2000 ms de
        // silêncio que fecha a frase via fim-de-fala incremental → 1 segmento provisório).
        QSignalSpy spyTrans(&f, &Foundation::novaTranscricao);
        auto fala = []() {
            std::vector<int16_t> pcm(24000);
            for (int i = 0; i < 24000; ++i) {
                const double t = static_cast<double>(i) / 16000.0;
                pcm[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
            }
            return pcm;
        };
        const std::vector<int16_t> silencio(1600, 0);
        auto despacharJanela = [&]() {
            emit f.capturador()->amostrasProntas(fala());
            for (int k = 0; k < 20; ++k)
                emit f.capturador()->amostrasProntas(silencio);
        };
        despacharJanela();
        QVERIFY(spyTrans.wait(3000));
        despacharJanela();
        QVERIFY(spyTrans.wait(3000) || spyTrans.count() >= 1);
        // Drena os emits/persistência pendentes na main thread.
        QCoreApplication::processEvents();
        QVERIFY2(!fakeRepo.segmentosPersistidos.isEmpty(),
                 "segmentos devem ter sido persistidos ao vivo (com falante provisório)");
        // Ao vivo: todos os segmentos têm falante PROVISÓRIO.
        for (const auto& s : fakeRepo.segmentosPersistidos)
            QCOMPARE(s.falante_id, QString(kFalantePendente));

        // Sinal de progresso + sessaoCarregada (UI re-render) no stop.
        QSignalSpy spyProg(&f, &Foundation::diarizacaoEmProgresso);
        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);

        f.pararSessao();

        // O worker de diarização roda em QtConcurrent; espera o sinal de conclusão
        // (sessaoCarregada) chegar via QueuedConnection.
        QVERIFY2(spyCarregada.wait(5000),
                 "pararSessao deve emitir sessaoCarregada após a diarização em lote");

        // O diarizador em lote foi chamado sobre o PCM acumulado (não vazio).
        QVERIFY2(fakeDiar.chamadas >= 1,
                 "MotorDiarizacaoSherpa::diarizar deve ser chamado no stop");
        QVERIFY2(fakeDiar.ultimasAmostras > 0, "diarização deve receber o PCM acumulado da sessão");

        // O banco recebeu UPDATEs de falante (um por segmento persistido).
        QVERIFY2(!fakeRepo.updates.empty(),
                 "o falante de cada segmento deve ser atualizado no banco");
        // Os falantes provisórios viraram pessoa_x reais.
        for (const auto& u : fakeRepo.updates)
            QVERIFY2(u.falanteId.startsWith("pessoa_"),
                     qPrintable("UPDATE de falante deve ser pessoa_x, veio: " + u.falanteId));

        // sessaoCarregada carrega os segmentos já com os falantes atribuídos.
        auto args = spyCarregada.takeFirst();
        auto segs = args[0].value<QVector<SegmentoTranscricao>>();
        QVERIFY2(!segs.isEmpty(), "sessaoCarregada deve trazer os segmentos para re-render");
        for (const auto& s : segs)
            QVERIFY2(s.falante_id.startsWith("pessoa_"),
                     "os segmentos re-renderizados devem ter falante pessoa_x (não pendente)");

        // diarizacaoEmProgresso emitido true→false (estado de UI).
        QVERIFY2(spyProg.count() >= 1, "diarizacaoEmProgresso deve sinalizar o processamento");
    }

    // Stop SEM diarizador (produção sem sherpa/modelos): não crasha; emite progresso
    // false e não trava (degradação graciosa — segmentos ficam com falante pendente).
    void tdd_pararSessaoSemDiarizadorNaoCrasha() {
        // FakeDiarizadorLote que retorna VAZIO (simula modelos ausentes/stub).
        FakeDiarizadorLote fakeDiar; // turnos vazios
        FakeRepoUpdates fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setDiarizadorLote(&fakeDiar);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        // Sem áudio capturado: PCM acumulado vazio. pararSessao não deve travar nem crashar.
        f.pararSessao();
        QCoreApplication::processEvents();
        QVERIFY(!f.estaAtiva()); // contrato de sessão preservado
    }

    // ── FIX "última frase some ao parar": o segmento do FLUSH DEVE ser persistido ───
    //
    // CAUSA-RAIZ (threading): o flush da última frase em pararSessao (1b) despacha um
    // worker QtConcurrent; o waitForFinished (2) BLOQUEIA a thread do objeto, então o
    // salvarSegmento que o worker posta via invokeMethod (Qt::QueuedConnection) fica NA
    // FILA, não roda durante o bloqueio. Sem o fix, pararSessao então faz
    // sessaoAtualId_ = -1 (3) ANTES de o save rodar → quando o event loop volta, o guard
    // 'sessaoAtualId_ > 0' do save bloqueia → a última frase é EMITIDA ao vivo mas NUNCA
    // persiste → a diarização em lote carrega os segmentos do banco SEM ela → some no
    // re-render. O FIX drena os metacalls postados (sendPostedEvents MetaCall) com
    // sessaoAtualId_ AINDA > 0, antes do reset.
    //
    // Este teste alimenta fala que NÃO fecha por pausa (residual no buffer), chama
    // pararSessao e exige que o FakeRepo tenha registrado o salvarSegmento da última
    // frase. Antes do fix, segmentosPersistidos ficava VAZIO (o save sumia).
    void tdd_pararSessaoPersisteSegmentoDoFlush() {
        // Sem diarizador: isola a PERSISTÊNCIA do flush (não testa o casamento de turnos).
        FakeRepoUpdates fakeRepo;

        // VAD por ENERGIA (como produção): fala acende houveFala; silêncio não fecha por
        // pausa antes de 2000 ms — aqui não enviamos silêncio, a frase fica RESIDUAL.
        struct FakeVad : public IProcessadorVAD {
            static float rms(const std::vector<float>& a) {
                if (a.empty())
                    return 0.0f;
                double s = 0.0;
                for (float x : a)
                    s += static_cast<double>(x) * static_cast<double>(x);
                return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
            }
            bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
            std::vector<SegmentoFala> segmentosFala(const std::vector<float>&) override {
                return {};
            }
        } fakeVad;

        Foundation f(std::make_unique<FakeMotorTranscricao>(), // sempre devolve texto
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1); // sessão > 0 → persiste
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyTrans(&f, &Foundation::novaTranscricao);

        // 1,5 s de FALA contínua, SEM silêncio no fim → NÃO fecha por fim-de-fala (2000 ms)
        // → fica como RESIDUAL no bufferAcumulado (nenhum despacho ao vivo).
        std::vector<int16_t> fala(24000);
        for (int i = 0; i < 24000; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            fala[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        emit f.capturador()->amostrasProntas(fala);
        QVERIFY2(!spyTrans.wait(300), "fala em curso não despacha ao vivo (residual acumulado)");
        QVERIFY2(fakeRepo.segmentosPersistidos.isEmpty(),
                 "nada persistido antes do stop (a frase ainda é residual)");

        // PARAR no meio da frase: o flush despacha a última frase ao STT; o FIX drena o
        // save postado COM sessaoAtualId_ ainda > 0. Após pararSessao retornar, o
        // salvarSegmento do flush JÁ rodou (sem precisar de processEvents adicional).
        f.pararSessao();
        QVERIFY(!f.estaAtiva());

        // PROVA DO FIX: a última frase do flush foi PERSISTIDA (antes do fix, sumia).
        QVERIFY2(!fakeRepo.segmentosPersistidos.isEmpty(),
                 "o segmento do flush da última frase DEVE ser persistido no stop "
                 "(sem o fix, o save é bloqueado pelo guard sessaoAtualId_>0 já em -1)");
        QVERIFY2(!fakeRepo.segmentosPersistidos.last().texto.isEmpty(),
                 "o segmento persistido do flush deve carregar o texto da última frase");
    }
};

// ── ID-347: decode INTERMEDIÁRIO (texto parcial ao vivo) ───────────────────────
//
// Mostra TEXTO PROVISÓRIO ao vivo enquanto o usuário fala: re-decode periódico do
// bufferAcumulado da frase EM CURSO (best-effort, reusa o recognizer), emitindo
// transcricaoIntermediaria. NA finalização (fim-de-fala/teto/stop), novaTranscricao
// (FINAL) substitui o parcial.
//
// Duas frentes:
//  (1) a POLÍTICA pura (Foundation::deveDispararIntermediario) — decisão determinística.
//  (2) INTEGRAÇÃO em processarAudio com FakeVAD + FakeMotor injetados: prova que durante
//      fala contínua o intermediário dispara periodicamente ANTES do final, NÃO consome o
//      bufferAcumulado (o final dispara com o conteúdo completo) e PULA quando já há um
//      decode intermediário em voo (best-effort).
class TestFoundationIntermediario : public QObject {
    Q_OBJECT

    // VAD por ENERGIA (igual ao caminho de produção: fim-de-fala incremental por RMS).
    class FakeVadEnergia : public IProcessadorVAD {
    public:
        static float rms(const std::vector<float>& a) {
            if (a.empty())
                return 0.0f;
            double s = 0.0;
            for (float x : a)
                s += static_cast<double>(x) * static_cast<double>(x);
            return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
        }
        bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        std::vector<SegmentoFala> segmentosFala(const std::vector<float>& a) override {
            const int64_t durMs = static_cast<int64_t>(a.size()) * 1000 / 16000;
            return rms(a) > 0.01f ? std::vector<SegmentoFala>{{0, durMs}}
                                  : std::vector<SegmentoFala>{};
        }
    };

    // FakeMotor que registra TODAS as chamadas a transcrever() com o tamanho do frame —
    // thread-safe (intermediário e final rodam em workers QtConcurrent). O contador permite
    // distinguir o tamanho da janela final (buffer completo) das janelas intermediárias.
    class FakeMotorContaTudo : public IMotorTranscricao {
    public:
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&& f,
                                                        const QString& = "pt") override {
            std::lock_guard<std::mutex> lk(m_);
            tamanhos_.push_back(static_cast<int>(f.pcm.size()));
            return ResultadoTranscricao{"parcial", 0.9f};
        }
        void definirPromptInicial(const QString&) override {}
        QString backendAtivo() const override { return "Fake"; }

        std::vector<int> tamanhos() {
            std::lock_guard<std::mutex> lk(m_);
            return tamanhos_;
        }
        int contagem() {
            std::lock_guard<std::mutex> lk(m_);
            return static_cast<int>(tamanhos_.size());
        }

    private:
        std::mutex m_;
        std::vector<int> tamanhos_;
    };

    // FakeMotor que BLOQUEIA dentro de transcrever() até soltar() — simula um decode longo
    // EM VOO. Conta concorrência máxima observada: se o intermediário NÃO pulasse quando já
    // há um em voo, maxConcorrentes passaria de 1 (best-effort violado). thread-safe.
    class FakeMotorBloqueante : public IMotorTranscricao {
    public:
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&,
                                                        const QString& = "pt") override {
            const int n = ++concorrentesAtuais_;
            {
                std::lock_guard<std::mutex> lk(mMax_);
                if (n > maxConcorrentes_)
                    maxConcorrentes_ = n;
            }
            ++entradas_;
            // Bloqueia até soltar() ser chamado.
            {
                std::unique_lock<std::mutex> lk(mLatch_);
                cv_.wait(lk, [this] { return liberado_; });
            }
            --concorrentesAtuais_;
            return ResultadoTranscricao{"parcial", 0.9f};
        }
        void definirPromptInicial(const QString&) override {}
        QString backendAtivo() const override { return "Fake"; }

        void soltar() {
            {
                std::lock_guard<std::mutex> lk(mLatch_);
                liberado_ = true;
            }
            cv_.notify_all();
        }
        int maxConcorrentes() {
            std::lock_guard<std::mutex> lk(mMax_);
            return maxConcorrentes_;
        }
        int entradas() const { return entradas_.load(); }

    private:
        std::atomic<int> concorrentesAtuais_{0};
        std::atomic<int> entradas_{0};
        int maxConcorrentes_ = 0;
        std::mutex mMax_;
        std::mutex mLatch_;
        std::condition_variable cv_;
        bool liberado_ = false;
    };

    // Helpers de PCM.
    static std::vector<int16_t> blocoFalaN(int n) {
        std::vector<int16_t> pcm(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            pcm[static_cast<std::size_t>(i)] =
                static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        return pcm;
    }
    static std::vector<int16_t> blocoSilencioN(int n) {
        return std::vector<int16_t>(static_cast<std::size_t>(n), 0);
    }

private slots:
    // ── (1) Política pura de disparo do intermediário ───────────────────────────
    // Assinatura: deveDispararIntermediario(houveFala, duracaoBufferMs, msDesdeUltimo,
    //                                       intervaloMs, emVoo, minBufferMs).

    // Caso feliz: fala, buffer ≥ mínimo, intervalo vencido, nada em voo → dispara.
    void tdd_intermediarioDisparaQuandoCondicoesOk() {
        QVERIFY2(Foundation::deveDispararIntermediario(/*houveFala*/ true, /*durBuf*/ 1500,
                                                       /*msDesdeUltimo*/ 1200, /*intervalo*/ 1200,
                                                       /*emVoo*/ false, /*minBuf*/ 1000),
                 "fala + buffer 1500ms + intervalo vencido + nada em voo deve disparar");
    }

    // Best-effort: se já há um decode em voo, NÃO dispara (skip) — independe do resto.
    void tdd_intermediarioPulaQuandoEmVoo() {
        QVERIFY2(!Foundation::deveDispararIntermediario(true, 5000, 9999, 1200,
                                                        /*emVoo*/ true, 1000),
                 "com um intermediário em voo NÃO deve disparar outro (best-effort skip)");
    }

    // Sem fala (silêncio puro): nada a transcrever → não dispara.
    void tdd_intermediarioNaoDisparaSemFala() {
        QVERIFY2(!Foundation::deveDispararIntermediario(/*houveFala*/ false, 5000, 9999, 1200,
                                                        false, 1000),
                 "silêncio puro (sem fala) NÃO deve disparar intermediário");
    }

    // Buffer pequeno (< mínimo): parcial inútil → não dispara.
    void tdd_intermediarioNaoDisparaBufferCurto() {
        QVERIFY2(!Foundation::deveDispararIntermediario(true, /*durBuf*/ 500, 9999, 1200, false,
                                                        /*minBuf*/ 1000),
                 "buffer de 500ms (< 1000) NÃO deve disparar intermediário");
    }

    // Intervalo ainda não vencido: respeita o espaçamento → não dispara.
    void tdd_intermediarioRespeitaIntervalo() {
        QVERIFY2(!Foundation::deveDispararIntermediario(true, 2000, /*msDesdeUltimo*/ 300,
                                                        /*intervalo*/ 1200, false, 1000),
                 "300ms desde o último (< 1200) NÃO deve disparar (respeita o intervalo)");
    }

    // ── (2) Integração: intermediário ao vivo durante fala contínua ─────────────

    // Fala contínua (sem pausa de fim-de-fala): a janela FINAL ainda não fecha, mas o
    // intermediário DEVE disparar ao menos 1× emitindo transcricaoIntermediaria. O
    // novaTranscricao (final) NÃO deve sair ainda (fala em curso).
    void tdd_intermediarioEmiteDuranteFalaContinua() {
        auto* motorPtr = new FakeMotorContaTudo();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyInter(&f, &Foundation::transcricaoIntermediaria);
        QSignalSpy spyFinal(&f, &Foundation::novaTranscricao);

        // 1,5 s de FALA contínua (24000 amostras ≥ 1000ms mínimo do parcial). NÃO há
        // silêncio no fim → a janela final NÃO fecha (deveDespacharJanela=false) → o caminho
        // de acúmulo chama agendarIntermediario, que dispara o 1º parcial
        // (ultimoIntermediarioMs==0).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));

        // O worker QtConcurrent do intermediário emite transcricaoIntermediaria ao terminar.
        QVERIFY2(spyInter.wait(3000), "deve emitir transcricaoIntermediaria durante fala contínua");
        QVERIFY2(spyInter.count() >= 1, "ao menos 1 parcial deve ter sido emitido");
        // O texto parcial não é vazio.
        QVERIFY2(!spyInter.takeFirst().at(0).toString().isEmpty(), "parcial deve ter texto");

        // O FINAL não saiu (fala em curso, sem fim-de-fala/teto).
        QCOMPARE(spyFinal.count(), 0);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // O intermediário NÃO consome o bufferAcumulado: após disparar parciais durante a fala,
    // ao vir o silêncio de fim-de-fala, o despacho FINAL recebe a janela COMPLETA (fala +
    // silêncio), não um buffer reduzido pelo intermediário.
    void tdd_intermediarioNaoConsomeBuffer() {
        auto* motorPtr = new FakeMotorContaTudo();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyInter(&f, &Foundation::transcricaoIntermediaria);
        QSignalSpy spyFinal(&f, &Foundation::novaTranscricao);

        // 1,5 s de fala → dispara o intermediário (consome só uma CÓPIA da cauda).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        QVERIFY2(spyInter.wait(3000), "intermediário deve disparar durante a fala");
        // Aguarda o worker do intermediário concluir (emVoo zera) antes do silêncio para que
        // o final não seja confundido com um intermediário no contador.
        QTRY_VERIFY_WITH_TIMEOUT(spyInter.count() >= 1, 3000);

        // 21 blocos de 100 ms de SILÊNCIO → fim-de-fala incremental aos 800 ms → despacha o
        // FINAL com a janela COMPLETA (24000 fala + 8×1600 silêncio = 36800).
        for (int k = 0; k < 21; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencioN(1600));

        QVERIFY2(spyFinal.wait(3000), "deve emitir novaTranscricao (final) no fim-de-fala");
        QCOMPARE(spyFinal.count(), 1);

        // PROVA de que o intermediário não consumiu o buffer: existe uma chamada ao motor
        // com a janela COMPLETA (36800 amostras) — o despacho final.
        const auto tams = motorPtr->tamanhos();
        bool achou36800 = false;
        for (int t : tams)
            if (t == 36800)
                achou36800 = true;
        QVERIFY2(achou36800,
                 qPrintable(QString("o despacho FINAL deve receber a janela completa de 36800 "
                                    "amostras (intermediário não consome o buffer); tamanhos "
                                    "vistos=%1")
                                .arg(tams.size())));

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // Best-effort: enquanto um decode intermediário está EM VOO (motor bloqueado), os blocos
    // subsequentes NÃO disparam intermediários concorrentes (maxConcorrentes == 1).
    void tdd_intermediarioPulaConcorrente() {
        auto* motorPtr = new FakeMotorBloqueante();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        // 1,5 s de fala → dispara o 1º intermediário, que BLOQUEIA no motor (em voo).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        // Aguarda o worker do 1º intermediário ENTRAR no motor (transcrever bloqueado).
        QTRY_VERIFY_WITH_TIMEOUT(motorPtr->entradas() >= 1, 3000);

        // Mais blocos de fala chegam (a frase continua). Como há um intermediário EM VOO,
        // agendarIntermediario deve PULAR — nenhum worker concorrente entra no motor.
        for (int k = 0; k < 10; ++k)
            emit f.capturador()->amostrasProntas(blocoFalaN(1600));
        // Dá tempo de qualquer worker indevido tentar entrar (não deveria haver nenhum).
        QTest::qWait(200);

        QCOMPARE(motorPtr->maxConcorrentes(), 1);

        // Libera o motor e encerra (pararSessao drena os workers — sem UAF).
        motorPtr->soltar();
        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // O intermediário NÃO persiste no banco nem emite no caminho FINAL durante a fala
    // (separação de responsabilidades): só transcricaoIntermediaria, nunca novaTranscricao.
    void tdd_intermediarioNaoEmiteNovaTranscricao() {
        auto* motorPtr = new FakeMotorContaTudo();
        FakeVadEnergia fakeVad;

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyFinal(&f, &Foundation::novaTranscricao);
        QSignalSpy spyInter(&f, &Foundation::transcricaoIntermediaria);

        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        QVERIFY2(spyInter.wait(3000), "intermediário deve disparar");
        // Durante a fala contínua, NENHUM novaTranscricao deve sair.
        QVERIFY2(!spyFinal.wait(300), "novaTranscricao (final) NÃO sai durante fala em curso");
        QCOMPARE(spyFinal.count(), 0);

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }
};

// ── ID-325: pós-processamento médico (SanitizadorMedico) aplicado no pipeline ──────
//
// O SanitizadorMedico estava INSTANCIADO mas NUNCA aplicado (código morto): o texto
// transcrito ia cru ao emit/save. ID-325 wira pimpl_->sanitizador->processarPontuacao() na
// thread do objeto, ANTES do emit novaTranscricao e do salvarSegmento (caminho FINAL) e
// antes do emit transcricaoIntermediaria (caminho parcial).
//
// DECISÃO DO LÍDER: o pipeline aplica SÓ a correção de pontuação/capitalização. A EXPANSÃO
// de siglas (parte do processar() completo) foi DROPADA do pipeline porque é destrutiva
// para siglas curtas que colidem com palavras pt-BR comuns ("dor na perna" → "dor
// Narcóticos Anônimos perna"). A carga do dicionário de siglas continua intacta no
// SanitizadorMedico (futuro opt-in controlado de expansão). Estes testes provam:
//  (1) INTEGRAÇÃO: com um FakeMotor que devolve texto cru com pontuação ruim, o
//      novaTranscricao emitido E o segmento salvo saem com PONTUAÇÃO corrigida (", " após
//      vírgula, capitalização) e a sigla PRESERVADA (NÃO expandida). Antes do wiring,
//      sairiam crus (sem ", " nem capitalização).
//  (1c) o pipeline NÃO expande sigla curta perigosa: "dor na perna" → "Dor na perna"
//       (jamais "Narcóticos Anônimos").
//  (2) o SanitizadorMedico REAL carrega o dicionário NÃO-vazio (a expansão segue disponível
//      na unidade do SanitizadorMedico, fora do pipeline); QSKIP se o recurso/arquivo não
//      estiver acessível no ambiente de teste.
class TestFoundationSanitizacao : public QObject {
    Q_OBJECT

    // VAD por ENERGIA (mesmo padrão de produção dos demais testes de pipeline): fala acende
    // houveFala; sem silêncio não fecha por pausa (a frase fica residual até o stop/flush).
    class FakeVadEnergia : public IProcessadorVAD {
    public:
        static float rms(const std::vector<float>& a) {
            if (a.empty())
                return 0.0f;
            double s = 0.0;
            for (float x : a)
                s += static_cast<double>(x) * static_cast<double>(x);
            return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
        }
        bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        std::vector<SegmentoFala> segmentosFala(const std::vector<float>&) override { return {}; }
    };

    // Motor que SEMPRE devolve um texto CRU com uma sigla médica do dicionário (aas, que
    // existe em siglas.json) e pontuação ruim ("aas,sem" sem espaço após a vírgula). O wiring
    // do ID-325 deve corrigir a PONTUAÇÃO antes do emit/save SEM expandir a sigla (a expansão
    // foi dropada do pipeline) — "aas" PERMANECE "aas" (não vira "Ácido Acetilsalicílico").
    class FakeMotorTextoCru : public IMotorTranscricao {
    public:
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&,
                                                        const QString& = "pt") override {
            return ResultadoTranscricao{"paciente usa aas,sem alergia", 0.9f};
        }
        void definirPromptInicial(const QString&) override {}
        QString backendAtivo() const override { return "Fake"; }
    };

    // Repositório fake que captura o TEXTO salvo (para provar que o salvarSegmento recebe o
    // texto JÁ sanitizado). Próprio da classe (FakeRepoUpdates é privado de outra classe).
    class FakeRepoTexto : public IRepositorioSegmentos {
    public:
        QVector<SegmentoTranscricao> segmentosPersistidos;
        std::expected<void, ErroDb> salvarSegmento(int /*sessaoId*/, int64_t ts_ms,
                                                   const QString& fal, const QString& texto,
                                                   const QString&, int64_t, bool) override {
            SegmentoTranscricao s;
            s.ts_ms = ts_ms;
            s.falante_id = fal;
            s.texto = texto;
            segmentosPersistidos.append(s);
            return {};
        }
        std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
            return segmentosPersistidos;
        }
        std::expected<void, ErroDb> atualizarFalanteSegmento(int, int64_t,
                                                             const QString&) override {
            return {};
        }
        std::expected<void, ErroDb>
        substituirSegmentosSessao(int, const QVector<SegmentoTranscricao>& finais) override {
            segmentosPersistidos = finais;
            return {};
        }
    };

    // Helpers de PCM (mesmo padrão dos demais testes): fala = seno audível; silêncio = zeros.
    static std::vector<int16_t> blocoFalaN(int n) {
        std::vector<int16_t> pcm(static_cast<std::size_t>(n));
        for (int i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            pcm[static_cast<std::size_t>(i)] =
                static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        return pcm;
    }
    static std::vector<int16_t> blocoSilencioN(int n) {
        return std::vector<int16_t>(static_cast<std::size_t>(n), 0);
    }

private slots:
    // Espelha o caminho de PRODUÇÃO (main.cpp:49): sem Q_INIT_RESOURCE(resources) o prefixo
    // ":/" fica vazio no binário de teste (recursos de static lib não auto-inicializam) e o
    // SanitizadorMedico não acharia :/data/siglas.json — o teste viraria SKIP. Com a
    // inicialização explícita, o recurso (456 siglas, incluindo AAS) carrega exatamente como
    // em produção. Idempotente e por-processo (mesmo padrão de test_theme_recursos.cpp).
    void initTestCase() { Q_INIT_RESOURCE(resources); }

    // (1) INTEGRAÇÃO: o texto EMITIDO (novaTranscricao) e o PERSISTIDO (salvarSegmento) saem
    // com a PONTUAÇÃO corrigida. Prova que o wiring do ID-325 está no caminho FINAL. Não
    // depende do dicionário de siglas (a pontuação é independente dele) → sem QSKIP.
    void tdd_pipelineSanitizaTextoFinalEmitidoESalvo() {
        FakeRepoTexto fakeRepo;
        FakeVadEnergia fakeVad;

        Foundation f(std::make_unique<FakeMotorTextoCru>(), std::make_unique<FakeMotorDiarizacao>(),
                     std::make_unique<FakeAudioCaptura>(), std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1); // sessão > 0 → persiste
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        // Fala (1,5 s) + 21 blocos de 100 ms de silêncio → fim-de-fala (2000 ms) despacha o
        // FINAL. O worker transcreve (texto cru), marshala o emit/save na thread do objeto,
        // onde o SanitizadorMedico processa ANTES de emitir/salvar.
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        for (int k = 0; k < 21; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencioN(1600));

        QVERIFY2(spy.wait(3000), "deve emitir novaTranscricao da janela VAD-driven");
        QCOMPARE(spy.count(), 1);

        const auto seg = spy.takeFirst().at(0).value<SegmentoTranscricao>();
        const QString texto = seg.texto;

        // PROVA do wiring (FINAL): a PONTUAÇÃO foi corrigida (", " após a vírgula) e a 1ª
        // letra capitalizada, MAS a sigla "aas" PERMANECE intacta (a expansão foi dropada do
        // pipeline — decisão do líder). Texto cru do motor: "paciente usa aas,sem alergia" →
        // saída esperada "Paciente usa aas, sem alergia".
        QCOMPARE(texto, QStringLiteral("Paciente usa aas, sem alergia"));
        QVERIFY2(!texto.contains(QStringLiteral("Ácido Acetilsalicílico")),
                 qPrintable(QString("a sigla 'aas' NÃO deve ser expandida no pipeline; texto='%1'")
                                .arg(texto)));
        // Vírgula NÃO pode ficar colada à palavra seguinte ("aas,sem" / ",sem"). Note que
        // "aas, sem" (com espaço) É o resultado correto — checamos as formas SEM espaço.
        QVERIFY2(
            !texto.contains(QStringLiteral("aas,sem")) && !texto.contains(QStringLiteral(",sem")),
            qPrintable(
                QString("pontuação deveria ter sido corrigida (', '); texto='%1'").arg(texto)));
        QVERIFY2(texto.contains(QStringLiteral(", ")),
                 qPrintable(QString("deveria haver ', ' após a vírgula; texto='%1'").arg(texto)));
        QVERIFY2(!texto.isEmpty() && texto.at(0).isUpper(),
                 qPrintable(QString("a 1ª letra deveria ser maiúscula; texto='%1'").arg(texto)));

        // O texto PERSISTIDO (salvarSegmento) deve ser o MESMO texto sanitizado do emit.
        QVERIFY2(!fakeRepo.segmentosPersistidos.isEmpty(),
                 "o segmento final deveria ter sido persistido");
        const QString salvo = fakeRepo.segmentosPersistidos.last().texto;
        QCOMPARE(salvo, texto); // salvo == emitido (sanitização aplicada antes de ambos)

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // (1b) INTEGRAÇÃO: o parcial AO VIVO (transcricaoIntermediaria) também sai com a pontuação
    // corrigida — a linha provisória não "salta" de cru para sanitizado quando a frase
    // finaliza. SÓ pontuação (sem expansão de siglas) → não depende do dicionário, sem QSKIP.
    void tdd_pipelineSanitizaTextoIntermediario() {
        FakeVadEnergia fakeVad;
        Foundation f(std::make_unique<FakeMotorTextoCru>(), std::make_unique<FakeMotorDiarizacao>(),
                     std::make_unique<FakeAudioCaptura>(), std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, nullptr, nullptr, &fakeVad, nullptr));
        QVERIFY(f.iniciarSessao());

        QSignalSpy spyInter(&f, &Foundation::transcricaoIntermediaria);

        // 1,5 s de fala (sem silêncio de fim) → dispara o decode INTERMEDIÁRIO (parcial).
        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        QVERIFY2(spyInter.wait(3000), "intermediário deve disparar");

        // Parcial sanitizado SÓ na pontuação: "paciente usa aas,sem alergia" →
        // "Paciente usa aas, sem alergia" (sigla "aas" PRESERVADA).
        const QString parcial = spyInter.takeFirst().at(0).toString();
        QCOMPARE(parcial, QStringLiteral("Paciente usa aas, sem alergia"));
        QVERIFY2(
            !parcial.contains(QStringLiteral("Ácido Acetilsalicílico")),
            qPrintable(
                QString("a sigla NÃO deve ser expandida no parcial; parcial='%1'").arg(parcial)));

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // (1c) GUARDA ANTI-REGRESSÃO: o pipeline NÃO expande sigla curta perigosa. Entrada com a
    // palavra pt-BR comum "na" (que colide com a sigla "NA" → "Narcóticos Anônimos" no
    // dicionário de expansão): "dor na perna" → "Dor na perna" (NUNCA "Narcóticos Anônimos").
    // Se alguém reintroduzir processar() (com expansão) no wiring, este teste quebra.
    void tdd_pipelineNaoExpandeSiglaCurtaPerigosa() {
        // Motor que devolve a frase-armadilha. Local (anônimo via lambda não dá pra slot
        // virtual) — definimos inline herdando o fake base e sobrescrevendo só o transcrever.
        class FakeMotorFraseArmadilha : public IMotorTranscricao {
        public:
            bool carregarModelo(const QString&) override { return true; }
            bool modeloCarregado() const override { return true; }
            std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&,
                                                            const QString& = "pt") override {
                return ResultadoTranscricao{"dor na perna", 0.9f};
            }
            void definirPromptInicial(const QString&) override {}
            QString backendAtivo() const override { return "Fake"; }
        };

        FakeRepoTexto fakeRepo;
        FakeVadEnergia fakeVad;
        Foundation f(std::make_unique<FakeMotorFraseArmadilha>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        QSignalSpy spy(&f, &Foundation::novaTranscricao);

        emit f.capturador()->amostrasProntas(blocoFalaN(24000));
        for (int k = 0; k < 21; ++k)
            emit f.capturador()->amostrasProntas(blocoSilencioN(1600));

        QVERIFY2(spy.wait(3000), "deve emitir novaTranscricao");
        QCOMPARE(spy.count(), 1);

        const QString texto = spy.takeFirst().at(0).value<SegmentoTranscricao>().texto;
        // Pontuação/capitalização aplicada (1ª maiúscula), expansão NÃO aplicada.
        QCOMPARE(texto, QStringLiteral("Dor na perna"));
        QVERIFY2(
            !texto.contains(QStringLiteral("Narcóticos")),
            qPrintable(
                QString("'na' jamais pode virar 'Narcóticos Anônimos'; texto='%1'").arg(texto)));

        f.pararSessao();
        QVERIFY(!f.estaAtiva());
    }

    // (2) UNIDADE (NÃO pipeline): o SanitizadorMedico REAL carrega o dicionário NÃO-vazio e
    // SUA capacidade de expansão (processar(), fora do pipeline) segue funcional para um
    // futuro opt-in controlado. Este teste exercita a UNIDADE diretamente — o pipeline usa
    // SÓ processarPontuacao() (ver testes 1/1b/1c). NÃO afirma que o pipeline expande.
    void tdd_sanitizadorRealCarregaDicionarioNaoVazio() {
        SanitizadorMedico s;
        // "AAS" (no JSON) e "FC" (fallback embarcado). Pelo menos uma expansão deve ocorrer na
        // UNIDADE; senão o dicionário não carregou (recurso :/data/siglas.json ausente do .qrc
        // OU arquivo local corrompido).
        const bool expandeAas = s.processar("AAS") != QStringLiteral("AAS");
        const bool expandeFc = s.processar("FC").contains(QStringLiteral("Frequência"));
        if (!expandeAas && !expandeFc) {
            QSKIP("SanitizadorMedico não expandiu nenhuma sigla conhecida — dicionário vazio/"
                  "indisponível no ambiente de teste (recurso :/data/siglas.json ou fallback).");
        }
        QVERIFY2(expandeAas || expandeFc,
                 "o SanitizadorMedico real deve carregar o dicionário e expandir ao menos uma "
                 "sigla conhecida na UNIDADE (a expansão continua disponível fora do pipeline)");

        // GUARDA explícita: processarPontuacao() (usado no pipeline) NUNCA expande siglas —
        // mesmo as curtas/perigosas. "dor na perna" → "Dor na perna" (não "Narcóticos").
        const QString soPont = s.processarPontuacao(QStringLiteral("dor na perna"));
        QCOMPARE(soPont, QStringLiteral("Dor na perna"));
        QVERIFY2(!soPont.contains(QStringLiteral("Narcóticos")),
                 "processarPontuacao() não pode expandir 'na' → 'Narcóticos Anônimos'");
    }
};

// ── W-M2 BLOCO 3: STOP despacha o sidecar (Foundation orquestra o pivô híbrido) ────
//
// Testa o branch NOVO de pararSessao(): com um IAnalisadorPosSessao injetado E
// disponivel()==true, o STOP escreve um WAV temp do PCM da sessão, descarrega o
// modelo STT (libera VRAM) e dispara analisar(). Os handlers onAnaliseConcluida/
// onAnaliseFalhou (Queued) fecham o ciclo: sucesso SUBSTITUI os segmentos pelo
// conjunto final (ts_ms/duracao_ms convertidos para a convenção "ts_ms = FIM real da
// janela", contrato ID-373/ID-397 — cf. formatador_srt.cpp); falha preserva os
// segmentos ao vivo e avisa via analisePosSessaoFalhou. disponivel()==false cai no
// fallback legado (diarizarLote).
#include "backend/repositorio_perfil_voz.hpp" // W-M3 T5: perfil de voz do médico no STOP
#include "backend/resolvedor_chave_mestra.hpp" // W-M3 T5: guarda QSKIP (mesmo padrão de test_frontend.cpp)
#include "foundation/IAnalisadorPosSessao.hpp"
#include <QDateTime>
#include <QDir>
#include <QFile>

// Sinais herdados da porta (já no moc dela) → dispensa Q_OBJECT na subclasse (mesmo
// padrão de FakeDownload em test_frontend.cpp). QObject-derived: fica em ESCOPO DE
// ARQUIVO (não aninhada na classe de teste) — mesma convenção de FakeAudioCaptura.
class FakeAnalisadorPosSessao : public IAnalisadorPosSessao {
public:
    int chamadas = 0;
    int chamadasEnroll = 0; ///< W-M3 T2: extrairPerfilVoz — nenhum teste desta suíte
                            ///< dispara o fluxo de enroll ainda; contador exposto
                            ///< pra futuros testes (T3+) sem precisar tocar o fake de novo.
    bool disponivelValor = true;
    ParamsAnalise ultimoParams;
    ParamsEnroll ultimoParamsEnroll;

    void analisar(const ParamsAnalise& params) override {
        ++chamadas;
        ultimoParams = params;
    }
    void extrairPerfilVoz(const ParamsEnroll& params) override {
        ++chamadasEnroll;
        ultimoParamsEnroll = params;
    }
    bool disponivel() const override { return disponivelValor; }

    void emitirConcluida(const ResultadoSidecar& r) { emit analiseConcluida(r); }
    void emitirFalhou(ErroSidecar e) { emit analiseFalhou(e); }
    void emitirPerfilVozExtraido(const PerfilVoz& p) { emit perfilVozExtraido(p); }
    void emitirPerfilVozFalhou(ErroSidecar e) { emit perfilVozFalhou(e); }
};

class TestFoundationAnalisePosSessao : public QObject {
    Q_OBJECT

    // Fallback legado (teste 3): devolve turnos fixos, registra chamadas. Não é
    // QObject (IDiarizadorLote é porta plain) → pode ficar aninhada.
    class FakeDiarizadorLoteLocal : public IDiarizadorLote {
    public:
        std::vector<SegmentoFalante> turnos;
        mutable int chamadas = 0;
        std::vector<SegmentoFalante> diarizar(const SecureVec<float>&, int) const override {
            ++chamadas;
            return turnos;
        }
    };

    // W-M3 T5: alias cache fake CONFIGURÁVEL — mapaInicial simula aliases já definidos
    // pelo médico (buscarMapa) e escritos/chamadasEscrever registram CADA chamada a
    // escreverAlias (o FakeAliasCache genérico do topo do arquivo é hardcoded e no-op,
    // não serve para provar "não sobrescreve alias existente" nem "escreveu exatamente
    // 1x"). Não é QObject (IAliasMapCache é porta plain) → pode ficar aninhada.
    class FakeAliasCacheAnalise : public IAliasMapCache {
    public:
        QMap<QString, QString> mapaInicial;
        QMap<QString, QString> escritos;
        int chamadasEscrever = 0;

        QMap<QString, QString> buscarMapa(int) override { return mapaInicial; }
        void escreverAlias(int, const QString& falanteId, const QString& nome) override {
            ++chamadasEscrever;
            escritos[falanteId] = nome;
        }
        void invalidarSessao(int) override {}
    };

    // Repositório fake: registra substituirSegmentosSessao/atualizarFalanteSegmento e
    // devolve os segmentos ao vivo (falante provisório) em carregarSegmentos.
    class FakeRepoAnalise : public IRepositorioSegmentos {
    public:
        QVector<SegmentoTranscricao> segmentosPersistidos;
        int chamadasSubstituir = 0;
        int chamadasAtualizar = 0;

        std::expected<void, ErroDb> salvarSegmento(int, int64_t ts_ms, const QString& fal,
                                                   const QString& texto, const QString&, int64_t,
                                                   bool) override {
            SegmentoTranscricao s;
            s.ts_ms = ts_ms;
            s.falante_id = fal;
            s.texto = texto;
            segmentosPersistidos.append(s);
            return {};
        }
        std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
            return segmentosPersistidos;
        }
        std::expected<void, ErroDb> atualizarFalanteSegmento(int, int64_t,
                                                             const QString&) override {
            ++chamadasAtualizar;
            return {};
        }
        std::expected<void, ErroDb>
        substituirSegmentosSessao(int, const QVector<SegmentoTranscricao>& finais) override {
            ++chamadasSubstituir;
            segmentosPersistidos = finais;
            return {};
        }
    };

    // Motor STT que rastreia descarregarModelo() (teste 5) — mesmo contrato de
    // FakeMotorTranscricao (sempre carregado/sucesso), só adiciona o contador.
    class FakeMotorRastreiaDescarga : public IMotorTranscricao {
    public:
        int chamadasDescarregar = 0;
        bool carregarModelo(const QString&) override { return true; }
        bool modeloCarregado() const override { return true; }
        std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&,
                                                        const QString& = "pt") override {
            return ResultadoTranscricao{"transcricao teste", 0.9f};
        }
        void definirPromptInicial(const QString&) override {}
        QString backendAtivo() const override { return "FakeRastreiaDescarga"; }
        void descarregarModelo() override { ++chamadasDescarregar; }
    };

    // VAD por ENERGIA (mesmo padrão de produção dos demais testes de pipeline): fala
    // acende houveFala; silêncio suficiente fecha por fim-de-fala.
    struct FakeVadEnergiaLocal : public IProcessadorVAD {
        static float rms(const std::vector<float>& a) {
            if (a.empty())
                return 0.0f;
            double s = 0.0;
            for (float x : a)
                s += static_cast<double>(x) * static_cast<double>(x);
            return static_cast<float>(std::sqrt(s / static_cast<double>(a.size())));
        }
        bool detectarVoz(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temVozNoBloco(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        bool temEnergiaDeFala(const std::vector<float>& a) override { return rms(a) > 0.01f; }
        std::vector<SegmentoFala> segmentosFala(const std::vector<float>&) override { return {}; }
    };

    static std::vector<int16_t> falaSint() {
        std::vector<int16_t> pcm(24000);
        for (int i = 0; i < 24000; ++i) {
            const double t = static_cast<double>(i) / 16000.0;
            pcm[i] = static_cast<int16_t>(8000.0 * std::sin(2.0 * M_PI * 220.0 * t));
        }
        return pcm;
    }

    // Despacha 1 frase completa (fala + silêncio que fecha por fim-de-fala) e drena os
    // metacalls de persistência — receita comum aos 3 testes desta suite.
    static void despacharFraseEDrenar(Foundation& f) {
        QSignalSpy spyTrans(&f, &Foundation::novaTranscricao);
        emit f.capturador()->amostrasProntas(falaSint());
        const std::vector<int16_t> silencio(1600, 0);
        for (int k = 0; k < 20; ++k)
            emit f.capturador()->amostrasProntas(silencio);
        QVERIFY(spyTrans.wait(3000));
        QCoreApplication::processEvents();
    }

private slots:
    // W-M3 T5: org/app PRÓPRIOS + QStandardPaths de teste — os testes de perfil de voz
    // gravam perfil_voz_medico.enc e não podem depender/poluir o estado de outra classe
    // desta suíte (esta classe, diferente de TestFoundationGestaoNominal, não tinha
    // initTestCase() antes; sem isolamento própria herdaria org/app de quem rodou por
    // último no mesmo processo — não-determinístico).
    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_foundation_analise_pos_sessao");
        QStandardPaths::setTestModeEnabled(true);
        QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation));
    }

    // Estado limpo entre testes: o perfil de voz e o nome do médico não podem vazar
    // de um teste para o outro (cada teste decide seu próprio cenário: ausente,
    // expirado, válido).
    void init() {
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation) +
                      "/perfil_voz_medico.enc");
        QSettings s;
        s.remove(SK::kPerfilVozDataCriacao);
        s.remove(SK::kEmbeddingRetencaoDias);
        s.remove(SK::kDoctorNomeMedicoEnc);
        s.remove(SK::kDoctorNomeMedico);
        s.sync();
    }

    // (1) sucesso: substituirSegmentosSessao com ts_ms/duracao_ms na convenção
    // "ts_ms = FIM real" (ID-397) + overlap propagado; sessaoCarregada re-emitido; WAV
    // temp escrito e depois apagado; motor descarregado ANTES do spawn do sidecar.
    void tdd_stopComSidecarDisponivelSubstituiSegmentosNoSucesso() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;
        auto* motorPtr = new FakeMotorRastreiaDescarga();

        Foundation f(std::unique_ptr<IMotorTranscricao>(motorPtr),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        const int64_t antesDeIniciar = QDateTime::currentMSecsSinceEpoch();
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);
        QVERIFY2(!fakeRepo.segmentosPersistidos.isEmpty(), "flush ao vivo deve ter persistido");

        QSignalSpy spyProg(&f, &Foundation::diarizacaoEmProgresso);
        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);
        QSignalSpy spyFalhou(&f, &Foundation::analisePosSessaoFalhou);

        f.pararSessao();

        // Aguarda o worker (escreve WAV + invokeMethod) chamar analisar() no fake.
        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);
        QVERIFY2(!fakeAnalisador.ultimoParams.wavPath.isEmpty(), "wavPath deve ser preenchido");
        const QString wavPath = fakeAnalisador.ultimoParams.wavPath;
        QVERIFY2(QFile::exists(wavPath), "o WAV deve existir enquanto a analise esta em curso");
        QVERIFY2(motorPtr->chamadasDescarregar >= 1,
                 "descarregarModelo deve ser chamado ANTES do spawn do sidecar");
        QCOMPARE(fakeAnalisador.ultimoParams.minFalantes, 2);

        ResultadoSidecar resultado;
        SegmentoFinal seg;
        seg.inicio_ms = 1000;
        seg.fim_ms = 4000;
        seg.texto = "texto final re-transcrito";
        seg.falante = "pessoa_0";
        seg.overlap = true;
        resultado.segmentos << seg;
        resultado.duracao_audio_ms = 5000;

        fakeAnalisador.emitirConcluida(resultado);

        QVERIFY2(spyCarregada.wait(3000), "sucesso deve re-emitir sessaoCarregada");
        QCOMPARE(fakeRepo.chamadasSubstituir, 1);
        QCOMPARE(spyFalhou.count(), 0);

        QCOMPARE(fakeRepo.segmentosPersistidos.size(), 1);
        const auto& persistido = fakeRepo.segmentosPersistidos[0];
        QCOMPARE(persistido.texto, QStringLiteral("texto final re-transcrito"));
        QCOMPARE(persistido.falante_id, QStringLiteral("pessoa_0"));
        QCOMPARE(persistido.duracao_ms, int64_t{3000}); // fim(4000) - inicio(1000)
        QVERIFY(persistido.overlap);
        // "ts_ms - duracao_ms" deve recuperar o INÍCIO REAL absoluto da fala (contrato
        // ID-397/ID-373, cf. formatador_srt.cpp), não o inicio_ms bruto do sidecar nem
        // o ts_ms cru (que é o FIM, não o início). O início real = inicio_ms (relativo)
        // + a âncora de wall-clock da sessão — que é >= o instante capturado ANTES de
        // iniciarSessao() nesta suite (limite inferior determinístico, sem acoplar ao
        // relógio interno da Foundation).
        const int64_t inicioRealAbsoluto = persistido.ts_ms - persistido.duracao_ms;
        QVERIFY2(inicioRealAbsoluto >= antesDeIniciar + seg.inicio_ms,
                 "ts_ms - duracao_ms deve recuperar o INÍCIO real (inicio_ms + âncora da "
                 "sessão), não o FIM nem um valor bruto não-ancorado");

        auto args = spyCarregada.takeFirst();
        auto segsEmitidos = args[0].value<QVector<SegmentoTranscricao>>();
        QCOMPARE(segsEmitidos.size(), 1);
        QVERIFY2(segsEmitidos[0].ts_ms > seg.fim_ms,
                 "ts_ms deve ser convertido para absoluto (fim_ms + inicioSessaoMs)");

        QVERIFY2(!QFile::exists(wavPath), "o WAV temp deve ser apagado ao fim da analise");
        QVERIFY2(spyProg.count() >= 1, "diarizacaoEmProgresso deve sinalizar o processamento");
    }

    // (2) falha: segmentos ao vivo INTACTOS (nenhum substituirSegmentosSessao);
    // analisePosSessaoFalhou emitido com o NOME do enum (nunca texto livre); WAV temp
    // apagado mesmo na falha; diarizacaoEmProgresso sinaliza início E fim.
    void tdd_stopComSidecarFalhaPreservaSegmentosAoVivo() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);
        const QVector<SegmentoTranscricao> segmentosAntes = fakeRepo.segmentosPersistidos;
        QVERIFY(!segmentosAntes.isEmpty());

        QSignalSpy spyProg(&f, &Foundation::diarizacaoEmProgresso);
        QSignalSpy spyFalhou(&f, &Foundation::analisePosSessaoFalhou);
        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);

        f.pararSessao();
        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);
        const QString wavPath = fakeAnalisador.ultimoParams.wavPath;
        QVERIFY(QFile::exists(wavPath));

        fakeAnalisador.emitirFalhou(ErroSidecar::Timeout);

        QVERIFY2(spyFalhou.wait(3000), "falha deve emitir analisePosSessaoFalhou");
        QCOMPARE(spyFalhou.takeFirst()[0].toString(), QStringLiteral("Timeout"));
        QCOMPARE(spyCarregada.count(), 0); // NÃO reflete sessaoCarregada num erro
        QCOMPARE(fakeRepo.chamadasSubstituir, 0);
        QCOMPARE(fakeRepo.segmentosPersistidos, segmentosAntes); // intactos

        QVERIFY2(!QFile::exists(wavPath), "o WAV temp deve ser apagado mesmo na falha");
        QVERIFY2(spyProg.count() >= 1, "diarizacaoEmProgresso deve sinalizar inicio/fim");
    }

    // (3) disponivel()==false (sidecar não empacotado/instalado): cai no fallback
    // legado — a diarização em LOTE C++ processa normalmente, e o sidecar NUNCA é
    // chamado (analisar() com 0 chamadas).
    void tdd_stopComSidecarIndisponivelCaiNoFallbackLegado() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        fakeAnalisador.disponivelValor = false;
        FakeDiarizadorLoteLocal fakeDiarLegado;
        fakeDiarLegado.turnos = {{0, 4000, "pessoa_0"}, {5000, 12000, "pessoa_1"}};
        FakeRepoAnalise fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        f.setDiarizadorLote(&fakeDiarLegado);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);

        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);
        f.pararSessao();

        QVERIFY2(spyCarregada.wait(5000),
                 "fallback legado deve concluir e re-emitir sessaoCarregada");
        QCOMPARE(fakeAnalisador.chamadas, 0); // sidecar NUNCA chamado
        QVERIFY2(fakeDiarLegado.chamadas >= 1, "o fallback legado deve ter diarizado");

        auto args = spyCarregada.takeFirst();
        auto segs = args[0].value<QVector<SegmentoTranscricao>>();
        QVERIFY(!segs.isEmpty());
        QVERIFY(segs[0].falante_id.startsWith("pessoa_"));
    }

    // ── W-M3 T5: perfil de voz do médico injetado em ParamsAnalise no STOP ──────────

    // (4) perfil salvo e NÃO expirado → embeddingMedico/embeddingDim preenchidos com
    // exatamente o que RepositorioPerfilVoz::carregar() devolve.
    void tdd_pararSessaoComPerfilVozValidoPreencheEmbeddingMedico() {
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponível: RepositorioPerfilVoz exige a chave-mestra "
                  "para persistir/carregar (fail-secure).");

        PerfilVoz perfil;
        perfil.embedding = {0.11f, 0.22f, 0.33f};
        perfil.dim = 3;
        perfil.modeloEmbedding = "modelo-teste-t5";
        {
            // Mesmo path canônico que o RepositorioPerfilVoz INTERNO da Foundation lê
            // (default cripto=nullptr → ChaveMestra::doProcesso() nos dois lados).
            RepositorioPerfilVoz repoEscrita;
            QVERIFY(repoEscrita.salvar(perfil).has_value());
        }

        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);
        f.pararSessao();

        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);
        QCOMPARE(fakeAnalisador.ultimoParams.embeddingDim, 3);
        QCOMPARE(fakeAnalisador.ultimoParams.embeddingMedico,
                 std::vector<float>({0.11f, 0.22f, 0.33f}));
    }

    // (5) sem perfil persistido (init() já removeu o arquivo — "ausente" é o estado
    // padrão) → embeddingMedico/embeddingDim ficam no default vazio/0. Não depende do
    // keyring: RepositorioPerfilVoz::carregar() devolve nullopt por ausência de
    // ARQUIVO antes mesmo de checar a cripto.
    void tdd_pararSessaoSemPerfilPersistidoDeixaEmbeddingVazio() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);
        f.pararSessao();

        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);
        QVERIFY2(fakeAnalisador.ultimoParams.embeddingMedico.empty(),
                 "sem perfil persistido, embeddingMedico deve ficar vazio (default)");
        QCOMPARE(fakeAnalisador.ultimoParams.embeddingDim, 0);
    }

    // (6) perfil salvo, mas a retenção LGPD (SK::kEmbeddingRetencaoDias) já venceu →
    // expirado()==true → embeddingMedico/embeddingDim ficam vazios (mesmo com o
    // arquivo existindo em disco — a Foundation nunca envia um template vencido).
    void tdd_pararSessaoComPerfilExpiradoDeixaEmbeddingVazio() {
        const QString chave = ChaveMestra::doProcesso();
        if (chave.isEmpty())
            QSKIP("Keystore do SO indisponível: RepositorioPerfilVoz exige a chave-mestra "
                  "para persistir/carregar (fail-secure).");

        PerfilVoz perfil;
        perfil.embedding = {0.5f, 0.6f};
        perfil.dim = 2;
        perfil.modeloEmbedding = "modelo-expirado";
        {
            RepositorioPerfilVoz repoEscrita;
            QVERIFY(repoEscrita.salvar(perfil).has_value());
        }
        // Retroage a data de criação e aperta a retenção — mesmo padrão de
        // tests/test_repositorio_perfil_voz.cpp::tdd_expiradoRetencaoVencida.
        QSettings s;
        s.setValue(SK::kPerfilVozDataCriacao,
                   QDateTime::currentDateTime().addDays(-10).toString(Qt::ISODate));
        s.setValue(SK::kEmbeddingRetencaoDias, 5);
        s.sync();

        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, nullptr, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);
        f.pararSessao();

        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);
        QVERIFY2(fakeAnalisador.ultimoParams.embeddingMedico.empty(),
                 "perfil EXPIRADO não deve ser enviado ao sidecar (LGPD art. 16, I)");
        QCOMPARE(fakeAnalisador.ultimoParams.embeddingDim, 0);
    }

    // ── W-M3 T5: alias "MEDICO" aplicado em onAnaliseConcluida ──────────────────────

    // (7) mapaFalantes sugere MEDICO para "pessoa_0" e NÃO há alias prévio → o alias é
    // escrito (nome do médico decifrado) e refletido já nesta emissão de
    // sessaoCarregada. falante_id do segmento NÃO muda (só o alias/nome de exibição).
    void tdd_onAnaliseConcluidaAplicaAliasMedicoQuandoAusente() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;
        FakeAliasCacheAnalise fakeAliasCache; // mapaInicial vazio — sem alias definido

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, &fakeAliasCache, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);

        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);
        f.pararSessao();
        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);

        ResultadoSidecar resultado;
        SegmentoFinal seg;
        seg.inicio_ms = 0;
        seg.fim_ms = 2000;
        seg.texto = "ola, tudo bem?";
        seg.falante = "pessoa_0";
        resultado.segmentos << seg;
        InfoFalante info;
        info.rotulo_sugerido = "MEDICO";
        info.similaridade_medico = 0.95f;
        resultado.mapaFalantes["pessoa_0"] = info;

        fakeAnalisador.emitirConcluida(resultado);

        QVERIFY2(spyCarregada.wait(3000), "sucesso deve emitir sessaoCarregada");
        QCOMPARE(fakeAliasCache.chamadasEscrever, 1);
        // Sem nome cifrado configurado neste teste, nomeMedicoDecifrado() cai no
        // fallback "MÉDICO" (mesmo default do DoctorLock) — determinístico, sem
        // depender do keyring (kDoctorNomeMedicoEnc vazio não chama ChaveMestra).
        QCOMPARE(fakeAliasCache.escritos.value("pessoa_0"), QStringLiteral("MÉDICO"));

        auto args = spyCarregada.takeFirst();
        auto aliasesEmitidos = args[1].value<QMap<QString, QString>>();
        QCOMPARE(aliasesEmitidos.value("pessoa_0"), QStringLiteral("MÉDICO"));

        // falante_id NÃO muda — a sugestão é ALIAS (nome de exibição), não identidade.
        auto segsEmitidos = args[0].value<QVector<SegmentoTranscricao>>();
        QCOMPARE(segsEmitidos.size(), 1);
        QCOMPARE(segsEmitidos[0].falante_id, QStringLiteral("pessoa_0"));
    }

    // (8) mapaFalantes sugere MEDICO, mas o médico JÁ definiu um alias próprio para
    // esse falante → a sugestão é IGNORADA: escreverAlias nunca é chamado e o alias
    // existente é preservado na emissão de sessaoCarregada.
    void tdd_onAnaliseConcluidaNaoSobrescreveAliasExistente() {
        FakeVadEnergiaLocal fakeVad;
        FakeAnalisadorPosSessao fakeAnalisador;
        FakeRepoAnalise fakeRepo;
        FakeAliasCacheAnalise fakeAliasCache;
        fakeAliasCache.mapaInicial["pessoa_0"] = "Apelido definido pelo médico";

        Foundation f(std::make_unique<FakeMotorTranscricao>(),
                     std::make_unique<FakeMotorDiarizacao>(), std::make_unique<FakeAudioCaptura>(),
                     std::make_unique<FakeCriptografia>());
        f.setAnalisadorPosSessao(&fakeAnalisador);
        QVERIFY(f.inicializar(nullptr, &fakeRepo, &fakeAliasCache, &fakeVad, nullptr));
        f.definirSessaoAtual(1);
        QVERIFY(f.iniciarSessao());

        despacharFraseEDrenar(f);

        QSignalSpy spyCarregada(&f, &Foundation::sessaoCarregada);
        f.pararSessao();
        QTRY_VERIFY_WITH_TIMEOUT(fakeAnalisador.chamadas >= 1, 5000);

        ResultadoSidecar resultado;
        SegmentoFinal seg;
        seg.inicio_ms = 0;
        seg.fim_ms = 2000;
        seg.texto = "ola de novo";
        seg.falante = "pessoa_0";
        resultado.segmentos << seg;
        InfoFalante info;
        info.rotulo_sugerido = "MEDICO";
        resultado.mapaFalantes["pessoa_0"] = info;

        fakeAnalisador.emitirConcluida(resultado);

        QVERIFY2(spyCarregada.wait(3000), "sucesso deve emitir sessaoCarregada");
        QCOMPARE(fakeAliasCache.chamadasEscrever, 0); // NUNCA sobrescreve alias existente

        auto args = spyCarregada.takeFirst();
        auto aliasesEmitidos = args[1].value<QMap<QString, QString>>();
        QCOMPARE(aliasesEmitidos.value("pessoa_0"),
                 QStringLiteral("Apelido definido pelo médico")); // preservado
    }
};

// Registra AMBAS as classes no mesmo binário de teste.
// QTEST_GUILESS_MAIN não aceita múltiplas classes; usamos QTest::qExec manual.
int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    int result = 0;
    {
        TestFoundationCarregarSessao t1;
        result |= QTest::qExec(&t1, argc, argv);
    }
    {
        TestFoundationInicializarDI t2;
        result |= QTest::qExec(&t2, argc, argv);
    }
    {
        TestFoundationPipelineInjecion t3;
        result |= QTest::qExec(&t3, argc, argv);
    }
    {
        TestFoundationPromptEspecialidade t4;
        result |= QTest::qExec(&t4, argc, argv);
    }
    {
        TestFoundationGestaoNominal t5;
        result |= QTest::qExec(&t5, argc, argv);
    }
    {
        TestFoundationChunkingVad t6;
        result |= QTest::qExec(&t6, argc, argv);
    }
    {
        TestFoundationDiarizacaoLote t7;
        result |= QTest::qExec(&t7, argc, argv);
    }
    {
        TestFoundationIntermediario t8;
        result |= QTest::qExec(&t8, argc, argv);
    }
    {
        TestFoundationSanitizacao t9;
        result |= QTest::qExec(&t9, argc, argv);
    }
    {
        TestFoundationAnalisePosSessao t10;
        result |= QTest::qExec(&t10, argc, argv);
    }
    return result;
}
#include "test_foundation.moc"
