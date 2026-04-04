/**
 * @file test_banco.cpp
 * @brief Testes ATDD + TDD do GerenciadorBanco (ID-07)
 *
 * Cobertura: PBKDF2-HMAC-SHA256 KEK, DEK por sessão, WAL mode,
 *            implementação de IRepositorioSessao (DIP), dados criptografados.
 *
 * Nota: PBKDF2 com 100K iterações é propositalmente lento (~200ms/teste).
 *       Cada teste usa QTemporaryDir para banco isolado.
 */

#include <QtTest>
#include <QTemporaryDir>
#include "backend/gerenciador_banco.hpp"
#include "foundation/IRepositorioSessao.hpp"

class TestBanco : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ─── ATDD ID-07: acesso com senha ─────────────────────────────────────────

    /**
     * @brief ATDD ID-07 — Banco abre com senha correta.
     */
    void atdd_abrirBancoSenhaCorreta() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha-medica-segura"));
    }

    /**
     * @brief ATDD ID-07 — Segunda abertura com senha errada retorna false.
     *
     * Verifica que "sem senha = sem acesso": o kek_check armazenado no SQLite
     * não pode ser descriptografado com uma KEK derivada de senha diferente.
     */
    void atdd_abrirBancoSenhaErradaRetornaFalse() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-certa"));
        } // destrutor fecha e remove conexão nomeada
        GerenciadorBanco banco2;
        QVERIFY(!banco2.abrirBanco(dbPath, "senha-errada"));
    }

    // ─── TDD ID-07: WAL mode e DIP ────────────────────────────────────────────

    /**
     * @brief TDD ID-07 — PRAGMA journal_mode=WAL ativo após abrirBanco.
     */
    void tdd_walModeAtivado() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QCOMPARE(banco.journalMode(), QString("wal"));
    }

    /**
     * @brief TDD ID-07 — GerenciadorBanco implementa IRepositorioSessao (DIP).
     *
     * Se compilar, o DIP está satisfeito: Foundation pode usar IRepositorioSessao*.
     */
    void tdd_implementaIRepositorioSessao() {
        GerenciadorBanco* banco = new GerenciadorBanco();
        IRepositorioSessao* repo = banco;
        QVERIFY(repo != nullptr);
        delete banco;
    }

    // ─── TDD ID-07: sessões e segmentos ──────────────────────────────────────

    /**
     * @brief TDD ID-07 — salvarSessao aparece em listarSessoes.
     */
    void tdd_salvarSessaoApareceLista() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Consulta Cardiologia"));
        QStringList lista = banco.listarSessoes();
        QVERIFY(!lista.isEmpty());
        QVERIFY(lista.first().contains("Consulta Cardiologia"));
    }

    /**
     * @brief TDD ID-07 — carregarSessao recupera segmentos descriptografados.
     */
    void tdd_carregarSessaoRecuperaSegmentos() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Teste"));
        banco.salvarSegmento(banco.sessaoAtualId(), 1000, "MÉDICO", "Paciente refere dor");
        QVERIFY(banco.carregarSessao(banco.sessaoAtualId()));
        auto segs = banco.carregarSegmentos(banco.sessaoAtualId());
        QCOMPARE(static_cast<int>(segs.size()), 1);
        QCOMPARE(segs[0].texto, QString("Paciente refere dor"));
    }

    /**
     * @brief TDD ID-07 — deletarSessao remove entrada de listarSessoes.
     */
    void tdd_deletarSessaoSomeLista() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Para Deletar"));
        int id = banco.sessaoAtualId();
        QVERIFY(banco.deletarSessao(id));
        QVERIFY(banco.listarSessoes().isEmpty());
    }

    /**
     * @brief TDD ID-07 — texto salvo como BLOB cifrado, nunca plaintext no .db.
     */
    void tdd_segmentoSalvoNaoEhPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
            QVERIFY(banco.salvarSessao("Teste"));
            banco.salvarSegmento(banco.sessaoAtualId(), 0, "MÉDICO", "texto secreto unico");
        }
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray raw = f.readAll();
        QVERIFY2(!raw.contains("texto secreto unico"),
                 "Texto plaintext encontrado no arquivo SQLite — DEK não funcionou");
    }
};

QTEST_GUILESS_MAIN(TestBanco)
#include "test_banco.moc"
