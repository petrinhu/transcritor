/**
 * @file test_hot_swap_model.cpp
 * @brief Testes do HotSwapModel (ID-166) — troca de engine STT em runtime.
 *
 * Cobre: guarda de motor nulo, sucesso/falha de troca, reset RAII de emTroca_
 * após exceção (bug que travava o flag em true permanentemente), e serialização
 * por mutex sob acesso concorrente.
 */

#include <QtTest>
#include <atomic>
#include <stdexcept>
#include <thread>
#include <vector>
#include <memory>

#include "middleware/hot_swap_model.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/IEngineFactory.hpp"

namespace {

/// Fake configurável de IMotorTranscricao para isolar HotSwapModel.
class FakeMotor : public IMotorTranscricao {
public:
    std::atomic<bool> retornoCarregar{true};
    std::atomic<bool> deveLancar{false};
    std::atomic<int>  chamadasCarregar{0};

    // Detector de concorrência: prova que o mutex serializa carregarModelo().
    std::atomic<int>  concorrentesAtuais{0};
    std::atomic<int>  maxConcorrentes{0};

    bool carregarModelo(const QString&) override {
        int atual = concorrentesAtuais.fetch_add(1) + 1;
        int prev = maxConcorrentes.load();
        while (atual > prev && !maxConcorrentes.compare_exchange_weak(prev, atual)) {}
        chamadasCarregar.fetch_add(1);

        struct Sair { std::atomic<int>& c; ~Sair() { c.fetch_sub(1); } } sair{concorrentesAtuais};

        if (deveLancar.load())
            throw std::runtime_error("falha simulada de carregamento");
        return retornoCarregar.load();
    }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(
        IAudioFrame&&, const QString&) override { return std::nullopt; }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return QStringLiteral("FAKE"); }
};

/// Fake de IEngineFactory: criar() devolve um FakeMotor novo ou nullptr (falha).
class FakeEngineFactory : public IEngineFactory {
public:
    bool retornarNulo{false};      ///< true → criar() devolve nullptr (engine inválido)
    int  chamadasCriar{0};
    QString ultimaChave;

    std::unique_ptr<IMotorTranscricao> criar(const QString& key) override {
        ++chamadasCriar;
        ultimaChave = key;
        if (retornarNulo) return nullptr;
        return std::make_unique<FakeMotor>();
    }
    bool temEngine(const QString&) const override { return !retornarNulo; }
    std::vector<EngineMetadata> listarEngines() const override { return {}; }
};

}  // namespace

class TestHotSwapModel : public QObject {
    Q_OBJECT

private slots:
    void tdd_motorNuloRetornaFalse() {
        HotSwapModel swap(nullptr);
        QCOMPARE(swap.trocarModelo(QStringLiteral("qualquer.bin")), false);
        QCOMPARE(swap.emTroca(), false);
    }

    void tdd_estadoInicialNaoEmTroca() {
        auto motor = std::make_shared<FakeMotor>();
        HotSwapModel swap(motor);
        QCOMPARE(swap.emTroca(), false);
    }

    void tdd_trocaComSucesso() {
        auto motor = std::make_shared<FakeMotor>();
        motor->retornoCarregar = true;
        HotSwapModel swap(motor);
        QCOMPARE(swap.trocarModelo(QStringLiteral("modelo.bin")), true);
        QCOMPARE(motor->chamadasCarregar.load(), 1);
        QCOMPARE(swap.emTroca(), false);  // flag liberado após troca
    }

    void tdd_trocaComFalhaRetornaFalse() {
        auto motor = std::make_shared<FakeMotor>();
        motor->retornoCarregar = false;
        HotSwapModel swap(motor);
        QCOMPARE(swap.trocarModelo(QStringLiteral("modelo.bin")), false);
        QCOMPARE(swap.emTroca(), false);
    }

    // Bug ID-166: exceção em carregarModelo() deixava emTroca_=true permanentemente.
    void tdd_excecaoNaoTravaFlagEmTroca() {
        auto motor = std::make_shared<FakeMotor>();
        motor->deveLancar = true;
        HotSwapModel swap(motor);

        // trocarModelo engole a exceção e retorna false (não propaga ao chamador).
        bool resultado = true;
        QVERIFY_THROWS_NO_EXCEPTION(resultado = swap.trocarModelo(QStringLiteral("ruim.bin")));
        QCOMPARE(resultado, false);

        // RAII garante reset mesmo após exceção: flag deve estar false.
        QCOMPARE(swap.emTroca(), false);

        // E uma troca subsequente deve funcionar (flag não ficou travado).
        motor->deveLancar = false;
        motor->retornoCarregar = true;
        QCOMPARE(swap.trocarModelo(QStringLiteral("bom.bin")), true);
        QCOMPARE(swap.emTroca(), false);
    }

    void tdd_acessoConcorrenteSerializadoPorMutex() {
        auto motor = std::make_shared<FakeMotor>();
        HotSwapModel swap(motor);

        constexpr int kThreads = 8;
        std::vector<std::thread> ts;
        ts.reserve(kThreads);
        for (int i = 0; i < kThreads; ++i)
            ts.emplace_back([&swap]() {
                swap.trocarModelo(QStringLiteral("concorrente.bin"));
            });
        for (auto& t : ts) t.join();

        QCOMPARE(motor->chamadasCarregar.load(), kThreads);  // todas executaram
        QCOMPARE(motor->maxConcorrentes.load(), 1);           // nunca em paralelo
        QCOMPARE(swap.emTroca(), false);                      // flag limpo ao fim
    }

    // ── ID-136: troca de ENGINE em runtime (não só de modelo) ──────────────────

    // Troca de engine via factory que devolve um FakeMotor: swap completa e o flag
    // emTroca_ volta a false (resume).
    void tdd_trocarEngineComFakeFactory() {
        auto motorInicial = std::make_shared<FakeMotor>();
        HotSwapModel swap(motorInicial);

        FakeEngineFactory factory;
        QVERIFY(swap.trocarEngine(QStringLiteral("fake"), factory, QString()));
        QCOMPARE(factory.chamadasCriar, 1);
        QCOMPARE(factory.ultimaChave, QStringLiteral("fake"));
        QVERIFY(!swap.emTroca());  // swap completo: flag liberado
    }

    // Factory devolve nullptr (engine inválido): trocarEngine retorna false, o motor
    // original permanece ativo e emTroca_ não trava.
    void tdd_trocarEngineFactoryFalhaReverte() {
        auto motorInicial = std::make_shared<FakeMotor>();
        HotSwapModel swap(motorInicial);

        FakeEngineFactory nullFactory;
        nullFactory.retornarNulo = true;

        QVERIFY(!swap.trocarEngine(QStringLiteral("invalido"), nullFactory, QString()));
        QCOMPARE(nullFactory.chamadasCriar, 1);
        QVERIFY(!swap.emTroca());  // flag não travou após falha

        // Motor original ainda ativo: uma troca de MODELO subsequente o exercita
        // (chamadasCarregar no FakeMotor original incrementa → prova que não foi trocado).
        motorInicial->retornoCarregar = true;
        QVERIFY(swap.trocarModelo(QStringLiteral("modelo.bin")));
        QCOMPARE(motorInicial->chamadasCarregar.load(), 1);
    }

    // Troca de engine COM caminho de modelo: o novo motor recebe carregarModelo().
    // Cobre o ramo de carregamento bem-sucedido antes do swap.
    void tdd_trocarEngineCarregaModeloNoNovoMotor() {
        auto motorInicial = std::make_shared<FakeMotor>();
        HotSwapModel swap(motorInicial);

        FakeEngineFactory factory;
        QVERIFY(swap.trocarEngine(QStringLiteral("fake"),
                                  factory,
                                  QStringLiteral("modelo.bin")));
        QVERIFY(!swap.emTroca());
        // O motor INICIAL não deve ter recebido o carregarModelo — quem carrega é o
        // NOVO motor criado pela factory (prova que o swap apontou para o novo).
        QCOMPARE(motorInicial->chamadasCarregar.load(), 0);
    }
};

QTEST_MAIN(TestHotSwapModel)
#include "test_hot_swap_model.moc"
