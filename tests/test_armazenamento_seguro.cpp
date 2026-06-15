/**
 * @file test_armazenamento_seguro.cpp
 * @brief Testes do resolvedor de chave-mestra (ID-169, ADR-0002).
 *
 * Cobre a migração QSettings→keystore com a INVARIANTE crítica (a chave/senha
 * Argon2id não muda → KEK preservada) e o comportamento fail-secure (keyring
 * indisponível NÃO gera chave nova). Usa FakeArmazenamentoSeguro em memória —
 * o backend QtKeychain real é validado manualmente em sessão KDE (QSKIP headless).
 */

#include <QHash>
#include <QRandomGenerator>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "backend/resolvedor_chave_mestra.hpp"
#include "foundation/IArmazenamentoSeguro.hpp"

namespace {

/// Fake em memória de IArmazenamentoSeguro — determinístico, <1µs.
class FakeArmazenamentoSeguro : public IArmazenamentoSeguro {
public:
    QHash<QString, QString> dados;
    bool disponivel_ = true;
    std::optional<ErroArmazenamento> erroForcado; // simula indisponível/bloqueado
    int gravacoes = 0;

    std::expected<void, ErroArmazenamento> armazenar(const QString& chave,
                                                     const QString& segredo) override {
        if (erroForcado)
            return std::unexpected(*erroForcado);
        dados.insert(chave, segredo);
        ++gravacoes;
        return {};
    }
    std::expected<std::optional<QString>, ErroArmazenamento>
    recuperar(const QString& chave) override {
        if (erroForcado)
            return std::unexpected(*erroForcado);
        auto it = dados.constFind(chave);
        if (it == dados.constEnd())
            return std::optional<QString>{};
        return std::optional<QString>{*it};
    }
    std::expected<void, ErroArmazenamento> remover(const QString& chave) override {
        if (erroForcado)
            return std::unexpected(*erroForcado);
        dados.remove(chave);
        return {};
    }
    bool disponivel() const override { return disponivel_; }
};

constexpr const char* kLegada = "backup/chave_enc";

} // namespace

class TestArmazenamentoSeguro : public QObject {
    Q_OBJECT

    QTemporaryDir tempDir_;
    QString iniPath_;

    QSettings novoSettings() { return QSettings(iniPath_, QSettings::IniFormat); }

private slots:
    void init() {
        // Arquivo .ini limpo por teste.
        iniPath_ = tempDir_.path() + "/cfg_" +
                   QString::number(QRandomGenerator::global()->generate()) + ".ini";
    }

    // INVARIANTE: banco existente → migra o MESMO valor, apaga do QSettings.
    void tdd_migracaoBancoExistente_preservaChaveEapagaLegado() {
        const QString chaveLegada = "Qk9CTw==chave+exemplo+base64"; // valor arbitrário fixo
        {
            auto s = novoSettings();
            s.setValue(kLegada, chaveLegada);
            s.sync();
        }

        FakeArmazenamentoSeguro store;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);

        QVERIFY(r.has_value());
        QCOMPARE(*r, chaveLegada); // valor idêntico → KEK preservada
        QCOMPARE(store.dados.value(ChaveMestra::kEntradaKeystore), chaveLegada); // foi pro keystore
        QVERIFY(s.value(kLegada).toString().isEmpty()); // apagado do QSettings
    }

    // LGPD/ID-213: após migração, a chave legada é EXPURGADA do QSettings (expurgarLegado).
    // O wipe da cópia em RAM (OPENSSL_cleanse) não é observável de fora; o efeito de
    // segurança verificável é a ausência da chave no .ini persistente após resolver().
    void tdd_resolverZeraLegadoPosUso() {
        const QString chaveLegada = "Qk9CTw==legado+a+expurgar"; // valor fixo arbitrário
        {
            auto s = novoSettings();
            s.setValue(kLegada, chaveLegada);
            s.sync();
        }
        QVERIFY(novoSettings().contains(kLegada)); // pré-condição: legado presente

        FakeArmazenamentoSeguro store;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);
        s.sync();

        QVERIFY(r.has_value());
        // Releitura de um QSettings novo confirma persistência (não só o cache em memória).
        QVERIFY(!novoSettings().contains(kLegada)); // chave legada removida do .ini
        QVERIFY(novoSettings().value(kLegada).toString().isEmpty()); // e vazia ao reler
    }

    // Instalação nova: gera chave, NUNCA toca QSettings com a chave.
    void tdd_instalacaoNova_geraEnaoGravaNoQSettings() {
        FakeArmazenamentoSeguro store;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);

        QVERIFY(r.has_value());
        QVERIFY(!r->isEmpty());
        QCOMPARE(store.dados.value(ChaveMestra::kEntradaKeystore), *r);
        QVERIFY(s.value(kLegada).toString().isEmpty()); // chave nunca foi pro QSettings
    }

    // Idempotência: 2ª chamada cai em "já migrado", não regrava.
    void tdd_idempotente_segundaChamadaNaoRegrava() {
        FakeArmazenamentoSeguro store;
        {
            auto s = novoSettings();
            auto r1 = ChaveMestra::resolver(store, s, kLegada);
            QVERIFY(r1.has_value());
        }
        int gravsApos1 = store.gravacoes;

        auto s = novoSettings();
        auto r2 = ChaveMestra::resolver(store, s, kLegada);
        QVERIFY(r2.has_value());
        QCOMPARE(store.gravacoes, gravsApos1); // não regravou
        QCOMPARE(*r2, store.dados.value(ChaveMestra::kEntradaKeystore));
    }

    // FAIL-SECURE: keyring indisponível + banco existente → usa legado, NÃO migra/gera.
    void tdd_failSecure_indisponivelComLegado_usaLegadoSemApagar() {
        const QString chaveLegada = "legado+existente";
        {
            auto s = novoSettings();
            s.setValue(kLegada, chaveLegada);
            s.sync();
        }

        FakeArmazenamentoSeguro store;
        store.disponivel_ = false;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);

        QVERIFY(r.has_value());
        QCOMPARE(*r, chaveLegada);
        QVERIFY(!s.value(kLegada).toString().isEmpty()); // NÃO apagou (keyring fora)
        QVERIFY(store.dados.isEmpty());                  // NÃO migrou
    }

    // FAIL-SECURE: keyring indisponível + instalação nova → erro, NÃO gera chave.
    void tdd_failSecure_indisponivelInstalacaoNova_naoGeraChave() {
        FakeArmazenamentoSeguro store;
        store.disponivel_ = false;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);

        QVERIFY(!r.has_value());
        QCOMPARE(r.error(), ErroArmazenamento::Indisponivel);
        QVERIFY(store.dados.isEmpty()); // nenhuma chave gerada
    }

    // FAIL-SECURE: recuperar retorna erro (bloqueado) → não trata como vazio.
    void tdd_failSecure_recuperarErro_propagaNaoGera() {
        FakeArmazenamentoSeguro store;
        store.erroForcado = ErroArmazenamento::Bloqueado;
        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);

        QVERIFY(!r.has_value());
        QCOMPARE(r.error(), ErroArmazenamento::Bloqueado);
    }

    // Migração interrompida (resíduo no QSettings após chave já no keystore) → limpa.
    void tdd_migracaoInterrompida_limpaResiduo() {
        const QString chave = "chave+ja+migrada";
        FakeArmazenamentoSeguro store;
        store.dados.insert(ChaveMestra::kEntradaKeystore, chave); // já no keystore
        {
            auto s = novoSettings();
            s.setValue(kLegada, chave);
            s.sync();
        } // resíduo legado

        auto s = novoSettings();
        auto r = ChaveMestra::resolver(store, s, kLegada);
        QVERIFY(r.has_value());
        QCOMPARE(*r, chave);
        QVERIFY(s.value(kLegada).toString().isEmpty()); // resíduo expurgado
    }
};

QTEST_MAIN(TestArmazenamentoSeguro)
#include "test_armazenamento_seguro.moc"
