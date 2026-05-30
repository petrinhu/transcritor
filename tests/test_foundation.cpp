#include <QtTest/QtTest>
#include "foundation/foundation.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IAliasMapCache.hpp"
#include "foundation/IProcessadorComandos.hpp"  // ID-183: porta só-sinais
#include "foundation/IAudioCaptura.hpp"          // ID-230: porta QObject
#include "foundation/segmento_transcricao.hpp"
#include <QSignalSpy>
#include <QVector>
#include <QMap>
#include <type_traits>
#include <vector>
#include <cstdint>

class FakeRepositorioSegmentos : public IRepositorioSegmentos {
public:
    std::expected<void, ErroDb>
    salvarSegmento(int, int64_t, const QString&, const QString&, const QString&) override {
        return {};
    }
    std::expected<QVector<SegmentoTranscricao>, ErroDb> carregarSegmentos(int) override {
        QVector<SegmentoTranscricao> segs;
        SegmentoTranscricao s1;
        s1.ts_ms      = 1000;
        s1.falante_id = "MEDICO";
        s1.texto      = "Olá";
        s1.confianca  = 0.95f;
        SegmentoTranscricao s2;
        s2.ts_ms      = 2000;
        s2.falante_id = "PACIENTE 1";
        s2.texto      = "Bom dia";
        s2.confianca  = 0.90f;
        segs << s1 << s2;
        return segs;
    }
};

class FakeAliasCache : public IAliasMapCache {
public:
    QMap<QString, QString> buscarMapa(int) override {
        return {{"MEDICO", "Dr. Silva"}, {"PACIENTE 1", "João"}};
    }
    void escreverAlias(int, const QString&, const QString&) override {}
    void invalidarSessao(int) override {}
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
        auto args    = spy.takeFirst();
        auto segs    = args[0].value<QVector<SegmentoTranscricao>>();
        auto aliases = args[1].value<QMap<QString, QString>>();
        QCOMPARE(segs.size(), 2);
        QCOMPARE(segs[0].falante_id, QString("MEDICO"));
        QCOMPARE(aliases.value("MEDICO"), QString("Dr. Silva"));
    }

    void tdd_carregarSessaoSemAliasCache() {
        Foundation f;
        FakeRepositorioSegmentos fakeRepo;
        f.setRepositorioSegmentos(&fakeRepo);
        // aliasCache NÃO configurado

        QSignalSpy spy(&f, &Foundation::sessaoCarregada);
        f.carregarSessao(1);

        QCOMPARE(spy.count(), 1);
        auto args    = spy.takeFirst();
        auto aliases = args[1].value<QMap<QString, QString>>();
        QVERIFY(aliases.isEmpty());  // sem crash, aliases vazio
    }

    void tdd_carregarSessaoRepositorioVazio() {
        struct FakeVazio : public IRepositorioSegmentos {
            std::expected<void, ErroDb>
            salvarSegmento(int, int64_t, const QString&, const QString&, const QString&) override {
                return {};
            }
            std::expected<QVector<SegmentoTranscricao>, ErroDb>
            carregarSegmentos(int) override { return QVector<SegmentoTranscricao>{}; }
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
            std::is_same_v<decltype(std::declval<Foundation>().comandos()),
                           IProcessadorComandos*>,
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

        auto conecta = [&](auto sinal) {
            return QObject::connect(c, sinal, &f, [] {});
        };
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
            std::is_same_v<decltype(std::declval<Foundation>().capturador()),
                           IAudioCaptura*>,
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
        bool c1 = QObject::connect(cap, &IAudioCaptura::amostrasProntas,
                                   &f, [](const std::vector<int16_t>&) {});
        bool c2 = QObject::connect(cap, &IAudioCaptura::nivelVolume,
                                   &f, [](float) {});
        bool c3 = QObject::connect(cap, &IAudioCaptura::capturaIniciada, &f, [] {});
        bool c4 = QObject::connect(cap, &IAudioCaptura::capturaParada, &f, [] {});
        bool c5 = QObject::connect(cap, &IAudioCaptura::erro,
                                   &f, [](const QString&) {});
        bool c6 = QObject::connect(cap, &IAudioCaptura::dispositivoDesconectado, &f, [] {});
        QVERIFY(c1 && c2 && c3 && c4 && c5 && c6);
    }
};

QTEST_GUILESS_MAIN(TestFoundationCarregarSessao)
#include "test_foundation.moc"
