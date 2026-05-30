#include <QtTest/QtTest>
#include "foundation/foundation.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/IAliasMapCache.hpp"
#include "foundation/segmento_transcricao.hpp"
#include <QSignalSpy>
#include <QVector>
#include <QMap>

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
};

QTEST_GUILESS_MAIN(TestFoundationCarregarSessao)
#include "test_foundation.moc"
