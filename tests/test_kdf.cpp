/**
 * @file test_kdf.cpp
 * @brief ATDD + TDD para IDerivadorChave (port) + DerivadorArgon2id (adapter) — ID-90
 *
 * CONTRACT.md §8.3 — Argon2id Mandate
 *
 * ATDD — comportamento aceitável do sistema com KDF modular:
 *   - GerenciadorBanco aceita derivador injetado e o usa
 *   - Derivação é determinística (reproduzível com mesmo input)
 *   - Banco novo grava "kdf_salt"; banco legado com "pbkdf2_salt" ainda abre
 *
 * TDD — unidade DerivadorArgon2id e injeção:
 *   - Sempre produz 32 bytes
 *   - Inputs diferentes → saídas diferentes
 *   - Mock injetado é efetivamente chamado durante abrirBanco()
 */

#include <QtTest/QtTest>
#include <QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>

#include "foundation/IDerivadorChave.hpp"
#include "backend/derivador_argon2id.hpp"
#include "backend/gerenciador_banco.hpp"

// ─── Test Double ─────────────────────────────────────────────────────────────

/**
 * @brief KDF fake determinístico para isolar GerenciadorBanco do custo de Argon2id.
 *
 * Argon2id consome 64MB RAM e ~200ms por derivação — impraticável em suítes de testes.
 * Este fake produz saída determinística e única por (senha, salt) usando XOR simples,
 * permitindo testar o wiring de injeção sem overhead de memória.
 */
class DerivadorFake final : public IDerivadorChave {
public:
    mutable int numChamadas = 0;

    QByteArray derivarChave(const QString& senha, const QByteArray& salt) const override {
        ++numChamadas;
        QByteArray input = senha.toUtf8() + salt;
        QByteArray out(32, 0);
        for (int i = 0; i < 32; ++i) {
            const char base = input.isEmpty() ? 0 : input[i % input.size()];
            out[i] = static_cast<char>(base ^ static_cast<char>(i + 1));
        }
        return out;
    }
};

// ─── Helper ──────────────────────────────────────────────────────────────────

static QByteArray lerConfigSQLite(const QString& dbPath, const QString& chave,
                                   const QString& connName) {
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
    db.setDatabaseName(dbPath);
    if (!db.open()) return {};
    QSqlQuery q(db);
    q.prepare("SELECT valor FROM config WHERE chave=?");
    q.addBindValue(chave);
    QByteArray resultado;
    if (q.exec() && q.next()) resultado = q.value(0).toByteArray();
    db.close();
    QSqlDatabase::removeDatabase(connName);
    return resultado;
}

// ─── Suite de Testes ─────────────────────────────────────────────────────────

class TestKdf : public QObject {
    Q_OBJECT

private slots:
    // ── ATDD ─────────────────────────────────────────────────────────────────

    /**
     * @brief ATDD: GerenciadorBanco aceita IDerivadorChave injetado e o usa em abrirBanco().
     *
     * Critério de aceitação: após injetar DerivadorFake, a propriedade numChamadas
     * deve ser > 0 ao término de abrirBanco() com sucesso.
     */
    void atdd_bancoAbreComDerivadorInjetado();

    /**
     * @brief ATDD: GerenciadorBanco sem injeção usa DerivadorArgon2id por padrão.
     *
     * Garante que o construtor padrão (sem args) ainda funciona após refatoração DIP.
     * Regressão para todos os testes existentes de test_banco.cpp e test_sessao.cpp.
     */
    void atdd_bancoAbreSemInjecao_UsaDerivadorPadrao();

    /**
     * @brief ATDD: derivação é determinística — mesmo input → mesma chave.
     *
     * Critério: abrir banco → fechar → reabrir com MESMA senha deve funcionar.
     * (Implicitamente valida determinismo: se a chave mudasse entre aberturas, o
     * kek_check falharia na segunda abertura.)
     */
    void atdd_derivacaoConsistente_reaberturaBancoFunciona();

    /**
     * @brief ATDD: banco novo usa "kdf_salt" (não "pbkdf2_salt") na tabela config.
     *
     * Critério de aceitação CONTRACT.md §8.3 KDF-04: renomear chave de salt.
     * Verificado inspecionando diretamente a tabela config do SQLite.
     */
    void atdd_novoBancoUsaKdfSaltNaoColunaLegada();

    /**
     * @brief ATDD: banco com "pbkdf2_salt" legado ainda abre (migração additive).
     *
     * Backward compatibility: DBs criados antes de ID-90 (com coluna "pbkdf2_salt")
     * continuam funcionando após a migração. Evita perda de dados do usuário.
     */
    void atdd_bancoLegadoComPbkdf2SaltAindaAbre();

    // ── TDD ──────────────────────────────────────────────────────────────────

    /**
     * @brief TDD: DerivadorArgon2id::derivarChave() retorna exatamente 32 bytes.
     *
     * CONTRACT.md §8.3 KDF-03: OUTPUT MUST be exactly 32 bytes (256-bit KEK).
     */
    void tdd_derivarProduze32Bytes();

    /**
     * @brief TDD: senhas diferentes com mesmo salt produzem chaves diferentes.
     */
    void tdd_senhaDiferenteChaveDiferente();

    /**
     * @brief TDD: salts diferentes com mesma senha produzem chaves diferentes.
     */
    void tdd_saltDiferenteChaveDiferente();

    /**
     * @brief TDD: derivarChave com senha vazia e salt não-vazio não retorna vazio.
     *
     * Caso de borda: senha vazia é tecnicamente válida (embora insegura).
     * Argon2id deve tratar IKM vazio sem crash.
     */
    void tdd_derivarSenhaVaziaRetorna32Bytes();

    /**
     * @brief TDD: mock injetado é chamado durante abrirBanco() — não o DerivadorArgon2id.
     *
     * Valida que GerenciadorBanco usa o derivador_ injetado via construtor,
     * e não chama código hardcoded.
     */
    void tdd_mockInjetadoEChamado();

    /**
     * @brief TDD: senha errada com derivador injetado → abrirBanco retorna false.
     *
     * Garante que a verificação kek_check funciona com derivador customizado:
     * a chave derivada com senha errada não passa na verificação de autenticidade.
     */
    void tdd_senhaErradaComDerivadorInjetadoFalha();
};

// ─── Implementações ATDD ─────────────────────────────────────────────────────

void TestKdf::atdd_bancoAbreComDerivadorInjetado() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    DerivadorFake fake;
    QCOMPARE(fake.numChamadas, 0);

    GerenciadorBanco banco(&fake);
    const bool abriu = banco.abrirBanco(dir.filePath("injetado.db"), "senha_medica").has_value();

    QVERIFY(abriu);
    QVERIFY2(fake.numChamadas > 0,
             "DerivadorFake injetado deve ser chamado durante abrirBanco()");
}

void TestKdf::atdd_bancoAbreSemInjecao_UsaDerivadorPadrao() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    // Construtor padrão (sem args) — deve usar DerivadorArgon2id internamente
    GerenciadorBanco banco;
    QVERIFY2(banco.abrirBanco(dir.filePath("padrao.db"), "senha_padrao").has_value(),
             "GerenciadorBanco() sem injeção deve funcionar com DerivadorArgon2id padrão");
}

void TestKdf::atdd_derivacaoConsistente_reaberturaBancoFunciona() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("consistente.db");
    const QString senha = "Dr. Silva / Cardiologia";

    // Primeira abertura: cria banco, grava salt, deriva KEK
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY(banco.abrirBanco(dbPath, senha).has_value());
    }

    // Segunda abertura: lê salt, deriva KEK, verifica kek_check
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY2(banco.abrirBanco(dbPath, senha).has_value(),
                 "Segunda abertura com mesma senha deve funcionar (derivação determinística)");
    }
}

void TestKdf::atdd_novoBancoUsaKdfSaltNaoColunaLegada() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("novo_salt.db");

    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
    }

    // Verificar diretamente na tabela config
    const QByteArray kdfSalt    = lerConfigSQLite(dbPath, "kdf_salt",    "check_novo_kdf");
    const QByteArray pbkdf2Salt = lerConfigSQLite(dbPath, "pbkdf2_salt", "check_novo_pbk");

    QVERIFY2(!kdfSalt.isEmpty(),
             "Banco novo deve ter coluna 'kdf_salt' na tabela config");
    QVERIFY2(pbkdf2Salt.isEmpty(),
             "Banco novo NÃO deve ter coluna legada 'pbkdf2_salt' (apenas 'kdf_salt')");
}

void TestKdf::atdd_bancoLegadoComPbkdf2SaltAindaAbre() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("legado.db");
    const QString senha  = "senha_legada";

    // Passo 1: criar banco (escreve "kdf_salt")
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY(banco.abrirBanco(dbPath, senha).has_value());
    }

    // Passo 2: simular banco legado — renomear "kdf_salt" → "pbkdf2_salt"
    {
        const QString conn = "legado_sim";
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", conn);
        db.setDatabaseName(dbPath);
        QVERIFY(db.open());
        QSqlQuery q(db);
        q.exec("UPDATE config SET chave='pbkdf2_salt' WHERE chave='kdf_salt'");
        db.close();
        QSqlDatabase::removeDatabase(conn);
    }

    // Passo 3: reabrir banco com "pbkdf2_salt" (legado) → deve funcionar
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY2(banco.abrirBanco(dbPath, senha).has_value(),
                 "Banco legado com 'pbkdf2_salt' deve ainda abrir (migração additive)");
    }
}

// ─── Implementações TDD ──────────────────────────────────────────────────────

void TestKdf::tdd_derivarProduze32Bytes() {
    DerivadorArgon2id kdf;
    QByteArray salt(16, static_cast<char>(0x11));

    const QByteArray chave = kdf.derivarChave("senha_teste", salt);

    QVERIFY2(!chave.isEmpty(), "derivarChave não deve retornar vazio");
    QCOMPARE(chave.size(), 32);
}

void TestKdf::tdd_senhaDiferenteChaveDiferente() {
    DerivadorArgon2id kdf;
    QByteArray salt(16, static_cast<char>(0xAA));

    const QByteArray c1 = kdf.derivarChave("senha_a", salt);
    const QByteArray c2 = kdf.derivarChave("senha_b", salt);

    QCOMPARE(c1.size(), 32);
    QCOMPARE(c2.size(), 32);
    QVERIFY2(c1 != c2, "Senhas diferentes com mesmo salt devem produzir chaves diferentes");
}

void TestKdf::tdd_saltDiferenteChaveDiferente() {
    DerivadorArgon2id kdf;
    QByteArray salt1(16, static_cast<char>(0x11));
    QByteArray salt2(16, static_cast<char>(0x22));

    const QByteArray c1 = kdf.derivarChave("senha", salt1);
    const QByteArray c2 = kdf.derivarChave("senha", salt2);

    QVERIFY2(c1 != c2, "Mesma senha com salts diferentes deve produzir chaves diferentes");
}

void TestKdf::tdd_derivarSenhaVaziaRetorna32Bytes() {
    DerivadorArgon2id kdf;
    QByteArray salt(16, static_cast<char>(0xFF));

    const QByteArray chave = kdf.derivarChave("", salt);

    QVERIFY2(!chave.isEmpty(), "Argon2id com senha vazia não deve retornar vazio");
    QCOMPARE(chave.size(), 32);
}

void TestKdf::tdd_mockInjetadoEChamado() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    DerivadorFake fake;
    GerenciadorBanco banco(&fake);
    // [[nodiscard]]: o teste só verifica que o derivador foi chamado, mas consumimos
    // o resultado para não vazar warning (e documentar que o sucesso é irrelevante aqui).
    [[maybe_unused]] auto r = banco.abrirBanco(dir.filePath("mock_test.db"), "qualquer_senha");

    QVERIFY2(fake.numChamadas > 0,
             "Mock injetado via construtor deve ser chamado em abrirBanco() — "
             "GerenciadorBanco não deve chamar derivação hardcoded");
}

void TestKdf::tdd_senhaErradaComDerivadorInjetadoFalha() {
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString dbPath = dir.filePath("senha_errada.db");

    // Criar banco com "senha_correta"
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        QVERIFY(banco.abrirBanco(dbPath, "senha_correta").has_value());
    }

    // Tentar abrir com "senha_errada" → deve falhar
    {
        DerivadorFake fake;
        GerenciadorBanco banco(&fake);
        const bool abriu = banco.abrirBanco(dbPath, "senha_errada").has_value();
        QVERIFY2(!abriu,
                 "Senha incorreta com derivador injetado deve retornar false em abrirBanco()");
    }
}

QTEST_MAIN(TestKdf)
#include "test_kdf.moc"
