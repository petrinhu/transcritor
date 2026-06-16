#include "foundation/IRepositorioAliasMap.hpp"
#include "middleware/alias_map_lru_cache.hpp"
#include <QMap>
#include <QString>
#include <QtTest/QtTest>
#include <map>

struct FakeRepositorioAlias : public IRepositorioAliasMap {
    std::map<int, QMap<QString, QString>> dados;
    int carregarCount = 0;
    int salvarCount = 0;
    int atualizarCount = 0;

    std::expected<QMap<QString, QString>, ErroDb> carregarAliasMap(int sessaoId) override {
        ++carregarCount;
        auto it = dados.find(sessaoId);
        return (it != dados.end()) ? it->second : QMap<QString, QString>{};
    }
    std::expected<void, ErroDb> salvarAlias(int sessaoId, const QString& falanteId,
                                            const QString& nome) override {
        ++salvarCount;
        dados[sessaoId][falanteId] = nome;
        return {};
    }
    std::expected<void, ErroDb> atualizarAlias(int sessaoId, const QString& falanteId,
                                               const QString& nome) override {
        ++atualizarCount;
        dados[sessaoId][falanteId] = nome;
        return {};
    }
};

class AliasMapLRUCacheTest : public QObject {
    Q_OBJECT

private slots:

    void tdd_missCarregaDoRepositorio() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"pessoa_0", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        QMap<QString, QString> mapa = cache.buscarMapa(1);

        QCOMPARE(fake.carregarCount, 1);
        QCOMPARE(mapa["pessoa_0"], QString("Dr. Silva"));
    }

    void tdd_hitNaoChamaBanco() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"pessoa_0", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        cache.buscarMapa(1);
        cache.buscarMapa(1);

        QCOMPARE(fake.carregarCount, 1);
    }

    void tdd_escreverAliasGravaNoRepo() {
        FakeRepositorioAlias fake;
        AliasMapLRUCache cache(&fake);

        cache.escreverAlias(1, "pessoa_1", "Maria");

        QCOMPARE(fake.salvarCount, 1);
        QCOMPARE(fake.dados[1]["pessoa_1"], QString("Maria"));
    }

    void tdd_escreverAliasAtualizaCache() {
        FakeRepositorioAlias fake;
        AliasMapLRUCache cache(&fake);

        cache.escreverAlias(1, "pessoa_0", "Dr. Costa");

        QMap<QString, QString> mapa = cache.buscarMapa(1);
        QCOMPARE(fake.carregarCount, 0);
        QCOMPARE(mapa["pessoa_0"], QString("Dr. Costa"));
    }

    void tdd_escreverAliasAtualizaQuandoJaExisteNoCache() {
        FakeRepositorioAlias fake;
        AliasMapLRUCache cache(&fake);

        // Primeira escrita: sessao fria -> chama salvarAlias
        cache.escreverAlias(1, "pessoa_0", "Dr. Silva");
        QCOMPARE(fake.salvarCount, 1);
        QCOMPARE(fake.atualizarCount, 0);

        // Segunda escrita: alias ja existe no cache -> chama atualizarAlias
        cache.escreverAlias(1, "pessoa_0", "Dr. Costa");
        QCOMPARE(fake.salvarCount, 1);
        QCOMPARE(fake.atualizarCount, 1);

        // Cache reflete o novo valor sem chamar carregarAliasMap
        QMap<QString, QString> mapa = cache.buscarMapa(1);
        QCOMPARE(fake.carregarCount, 0);
        QCOMPARE(mapa["pessoa_0"], QString("Dr. Costa"));
    }

    void tdd_invalidarForcaRecarga() {
        FakeRepositorioAlias fake;
        fake.dados[1] = {{"pessoa_0", "Dr. Silva"}};
        AliasMapLRUCache cache(&fake);

        cache.buscarMapa(1);
        cache.invalidarSessao(1);
        cache.buscarMapa(1);

        QCOMPARE(fake.carregarCount, 2);
    }

    void tdd_evicaoLRUQuandoCapacidadeExcedida() {
        FakeRepositorioAlias fake;
        for (int i = 0; i <= 20; ++i)
            fake.dados[i] = {{"FALANTE", QString::number(i)}};
        AliasMapLRUCache cache(&fake);

        for (int i = 0; i < 20; ++i)
            cache.buscarMapa(i);
        QCOMPARE(cache.tamanho(), 20);
        QCOMPARE(fake.carregarCount, 20);

        cache.buscarMapa(20);
        QCOMPARE(cache.tamanho(), 20);

        int countAntes = fake.carregarCount;
        cache.buscarMapa(0);
        QCOMPARE(fake.carregarCount, countAntes + 1);
    }

    void tdd_acessoRecentePreventeEvicao() {
        FakeRepositorioAlias fake;
        for (int i = 0; i <= 20; ++i)
            fake.dados[i] = {{"FALANTE", QString::number(i)}};
        AliasMapLRUCache cache(&fake);

        for (int i = 0; i < 20; ++i)
            cache.buscarMapa(i);

        cache.buscarMapa(0);
        cache.buscarMapa(20);

        int countAntes = fake.carregarCount;
        cache.buscarMapa(1);
        QCOMPARE(fake.carregarCount, countAntes + 1);

        int countAntes2 = fake.carregarCount;
        cache.buscarMapa(0);
        QCOMPARE(fake.carregarCount, countAntes2);
    }
};

QTEST_MAIN(AliasMapLRUCacheTest)
#include "test_alias_map_lru_cache.moc"
