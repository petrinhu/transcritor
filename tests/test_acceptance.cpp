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

// ── Mocks ────────────────────────────────────────────────────────────────────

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

class MockAudioCaptura : public QObject, public IAudioCaptura {
    Q_OBJECT
public:
    explicit MockAudioCaptura(QObject* parent = nullptr) : QObject(parent) {}

    bool iniciar(const QString&) override { return true; }
    void parar() override {}
    bool estaCapturando() const override { return false; }
    void pausar() override {}
    void retomar() override {}
    QObject* asQObject() override { return this; }

signals:
    // Sinal necessário para o pipeline da Foundation
    void amostrasProntas(const std::vector<int16_t>& dados);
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
};

QTEST_MAIN(TestAcceptance)
#include "test_acceptance.moc"
