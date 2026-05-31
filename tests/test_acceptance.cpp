/**
 * @file test_acceptance.cpp
 * @brief ATDD — Critérios de Aceitação do Sistema
 *
 * ID 00: Verifica que Foundation depende de abstrações (DIP), não de concretos.
 * Os mocks aqui substituem as implementações reais — se Foundation chamar os
 * métodos corretos via interface, o teste passa sem hardware real.
 */

#include <QtTest>
#include "foundation/foundation.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IMotorDiarizacao.hpp"
#include "foundation/IAudioCaptura.hpp"
#include "foundation/ICriptografia.hpp"
#include <vector>    // ID-231: historicoChaves agora é std::vector<SecureString>
#include <utility>   // ID-231: std::move da SecureString no spy

// ── Mocks ────────────────────────────────────────────────────────────────────

class MockCriptografia : public ICriptografia {
public:
    // ID-231: setChaveMestre recebe SecureString; o spy guarda cada chave recebida.
    void setChaveMestre(SecureString chave) override { historicoChaves.push_back(std::move(chave)); }
    std::expected<QByteArray, ErroCripto> criptografarTexto(const QString&) override { return QByteArray{}; }
    std::expected<SecureString, ErroCripto> descriptografarTexto(const QByteArray&) override { return SecureString{}; }
    std::expected<void, ErroCripto> criptografarArquivo(const QString&, const QString&) override { return {}; }
    std::expected<QByteArray, ErroCripto> descriptografarArquivo(const QString&) override { return QByteArray{}; }
    std::vector<SecureString> historicoChaves;
};

class MockMotorTranscricao : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(
        const std::vector<float>&, const QString&) override
    {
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
    std::vector<float> extrairEmbedding(const std::vector<float>&) override { return {}; }
    float compararEmbeddings(const std::vector<float>&, const std::vector<float>&) override { return 0.0f; }
    void registrarMedico(const std::vector<float>&) override {}
    QString identificarFalante(const std::vector<float>&) override { return "médico"; }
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
        auto mockDiar  = std::make_unique<MockMotorDiarizacao>();
        auto mockCap   = std::make_unique<MockAudioCaptura>();

        Foundation foundation(
            std::move(mockMotor),
            std::move(mockDiar),
            std::move(mockCap)
        );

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
        auto mockDiar  = std::make_unique<MockMotorDiarizacao>();
        auto mockCap   = std::make_unique<MockAudioCaptura>();

        Foundation foundation(std::move(mockMotor), std::move(mockDiar),
                              std::move(mockCap), std::move(mockCripto));
        foundation.inicializar();

        foundation.iniciarSessao();  // → setChaveMestre(seed1)
        foundation.pararSessao();    // → setChaveMestre("") limpa chave

        foundation.iniciarSessao();  // → setChaveMestre(seed2)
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
};

QTEST_MAIN(TestAcceptance)
#include "test_acceptance.moc"
