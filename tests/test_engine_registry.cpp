// tests/test_engine_registry.cpp
#include <QCoreApplication>
#include <QRegularExpression>
#include <QtTest/QtTest>
#include <optional>

#include "backend/EngineRegistry.hpp"
#include "foundation/IMotorTranscricao.hpp"
#include "foundation/foundation.hpp"
#include "utils/settings_keys.hpp"

class MockMotorSTT : public IMotorTranscricao {
public:
    bool carregarModelo(const QString&) override { return true; }
    bool modeloCarregado() const override { return true; }
    std::optional<ResultadoTranscricao> transcrever(IAudioFrame&&, const QString&) override {
        return std::nullopt;
    }
    void definirPromptInicial(const QString&) override {}
    QString backendAtivo() const override { return "MockSTT"; }
};

class TestEngineRegistry : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("TranscritorTest");
        QCoreApplication::setApplicationName("test_engine_registry");
    }

    void tdd_registrarECriar() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock", "MockSTT", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        reg.freeze();
        auto motor = reg.criar("mock");
        QVERIFY2(motor != nullptr, "criar() deve retornar instancia nao-nula apos registrar");
        QCOMPARE(motor->backendAtivo(), QString("MockSTT"));
    }

    void tdd_temEngine_true() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock", "MockSTT", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        QVERIFY2(reg.temEngine("mock"), "temEngine deve retornar true para engine registrado");
    }

    void tdd_temEngine_false() {
        EngineRegistry reg;
        QVERIFY2(!reg.temEngine("ausente"),
                 "temEngine deve retornar false para engine nao registrado");
    }

    void tdd_criarKeyInexistente() {
        EngineRegistry reg;
        reg.freeze();
        auto motor = reg.criar("inexistente");
        QVERIFY2(motor == nullptr, "criar() com key inexistente deve retornar nullptr sem throw");
    }

    void tdd_listarEngines_metadata() {
        EngineRegistry reg;
        EngineMetadata meta{"mock", "MockSTT", {"pt-BR", "en"}, 1024, "Descricao mock"};
        reg.registrar("mock", meta, [] { return std::make_unique<MockMotorSTT>(); });

        auto lista = reg.listarEngines();
        QCOMPARE(static_cast<int>(lista.size()), 1);
        QCOMPARE(lista[0].key, QString("mock"));
        QCOMPARE(lista[0].nomeDisplay, QString("MockSTT"));
        QCOMPARE(lista[0].vramMinMB, 1024);
        QVERIFY(lista[0].idiomas.contains("pt-BR"));
    }

    void tdd_registrarMultiplos() {
        EngineRegistry reg;
        reg.registrar("e1", EngineMetadata{"e1", "E1", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        reg.registrar("e2", EngineMetadata{"e2", "E2", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        reg.registrar("e3", EngineMetadata{"e3", "E3", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        QCOMPARE(static_cast<int>(reg.listarEngines().size()), 3);
        QVERIFY(reg.temEngine("e1") && reg.temEngine("e2") && reg.temEngine("e3"));
    }

    void tdd_criarInstanciasFrescas() {
        EngineRegistry reg;
        reg.registrar("mock", EngineMetadata{"mock", "MockSTT", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        reg.freeze();
        auto a = reg.criar("mock");
        auto b = reg.criar("mock");
        QVERIFY2(a.get() != b.get(), "criar() deve retornar instancias distintas a cada chamada");
    }

    // ── ID-235: freeze() — imutabilidade do registry pos-boot ────────────────
    //
    // Nota sobre build type: registrar() pos-freeze e criar() pre-freeze tem um
    // Q_ASSERT_X de fail-fast. Em build Debug (QT_NO_DEBUG indefinido) o assert
    // aborta o processo (qFatal) — o QtTest NAO consegue interceptar isso, entao
    // os dois testes negativos abaixo so exercitam o caminho qCritical+return em
    // Release (NDEBUG), onde o Q_ASSERT_X vira no-op. Em Debug eles fazem QSKIP.
    // O caminho positivo (freeze depois registra tudo, depois cria) e coberto
    // pelos tdd_* acima em qualquer build type.

    void tdd_registryFreezeBloqueaNovoRegistro() {
        EngineRegistry reg;
        reg.registrar("e1", EngineMetadata{"e1", "E1", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        reg.freeze();

#ifdef QT_NO_DEBUG
        // Pos-freeze: registrar() deve recusar (qCritical) e NAO mutar entries_.
        QTest::ignoreMessage(QtCriticalMsg,
                             QRegularExpression(QStringLiteral("registry congelado")));
        reg.registrar("e2", EngineMetadata{"e2", "E2", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });

        QCOMPARE(static_cast<int>(reg.listarEngines().size()), 1);
        QVERIFY2(reg.temEngine("e1"), "engine pre-freeze deve permanecer registrado");
        QVERIFY2(!reg.temEngine("e2"), "engine pos-freeze NAO deve ter sido registrado");
#else
        QSKIP("registrar() pos-freeze dispara Q_ASSERT_X (abort) em build Debug; "
              "caminho qCritical+return e testado em Release");
#endif
    }

    void tdd_registryCriarAntesDeFreezeRetornaNull() {
        EngineRegistry reg;
        reg.registrar("x", EngineMetadata{"x", "X", {}, 0, ""},
                      [] { return std::make_unique<MockMotorSTT>(); });
        // sem freeze() — registry ainda mutavel

#ifdef QT_NO_DEBUG
        // Pre-freeze: criar() recusa (qCritical) e retorna nullptr.
        QTest::ignoreMessage(QtCriticalMsg,
                             QRegularExpression(QStringLiteral("registry nao congelado")));
        auto engine = reg.criar("x");
        QVERIFY2(!engine, "criar() antes de freeze() deve retornar nullptr (registry nao-frozen)");
#else
        QSKIP("criar() pre-freeze dispara Q_ASSERT_X (abort) em build Debug; "
              "caminho qCritical+nullptr e testado em Release");
#endif
    }

    void atdd_foundationUsaFactory() {
        class MockFactory : public IEngineFactory {
        public:
            QString ultimaKey;
            bool criarChamado = false;

            std::unique_ptr<IMotorTranscricao> criar(const QString& key) override {
                ultimaKey = key;
                criarChamado = true;
                return std::make_unique<MockMotorSTT>();
            }
            bool temEngine(const QString& key) const override { return key == "test-engine"; }
            std::vector<EngineMetadata> listarEngines() const override { return {}; }
        };

        QSettings s;
        s.setValue(SK::kAiEngine, "test-engine");

        MockFactory factory;
        Foundation foundation;
        // ID-232: wiring por parâmetro (substitui setEngineFactory + inicializar()).
        foundation.inicializar(&factory, /*repo=*/nullptr, /*aliasCache=*/nullptr);

        QVERIFY2(
            factory.criarChamado,
            "Foundation::inicializar() deve chamar factory->criar() quando factory configurada");
        QCOMPARE(factory.ultimaKey, QString("test-engine"));

        s.remove(SK::kAiEngine);
    }
};

QTEST_MAIN(TestEngineRegistry)
#include "test_engine_registry.moc"
