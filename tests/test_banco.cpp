/**
 * @file test_banco.cpp
 * @brief Testes ATDD + TDD do GerenciadorBanco (ID-07)
 *
 * Cobertura: Argon2id KEK, DEK por sessao, WAL mode,
 *            implementacao de IRepositorioSessao (DIP), dados criptografados.
 *
 * Nota: Argon2id com m=65536/t=3/p=4 leva ~300ms/teste (propositalmente lento).
 *       Cada teste usa QTemporaryDir para banco isolado.
 */

#include <QtTest>
#include <QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include "backend/gerenciador_banco.hpp"
#include "foundation/IRepositorioSessao.hpp"

class TestBanco : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // --- ATDD: KDF Argon2id --------------------------------------------------

    /**
     * @brief ATDD -- kdf_algorithm = "argon2id" gravado no config apos abrirBanco.
     *
     * Criterio de aceitacao: o banco deve registrar qual algoritmo de KDF foi
     * usado para que futuras aberturas possam detectar e migrar se necessario.
     */
    void atdd_kdfAlgorithmEhArgon2id() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
        }

        // Abrir SQLite diretamente e verificar config
        QString connName = "audit_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());

            QSqlQuery q("SELECT valor FROM config WHERE chave='kdf_algorithm'", db);
            QVERIFY2(q.next(), "Chave 'kdf_algorithm' nao encontrada no config");
            QCOMPARE(q.value(0).toString(), QString("argon2id"));

            db.close();
        }
        QSqlDatabase::removeDatabase(connName);
    }

    /**
     * @brief ATDD -- Parametros Argon2id persistidos no config.
     *
     * Criterio de aceitacao: m_cost, t_cost e p_cost gravados para permitir
     * reproductibilidade da derivacao em qualquer abertura futura do banco.
     */
    void atdd_parametrosArgon2idPersistidos() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
        }

        QString connName = "audit2_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());

            QSqlQuery qm("SELECT valor FROM config WHERE chave='argon2_m_cost'", db);
            QVERIFY2(qm.next(), "argon2_m_cost ausente");
            QCOMPARE(qm.value(0).toInt(), 65536);

            QSqlQuery qt("SELECT valor FROM config WHERE chave='argon2_t_cost'", db);
            QVERIFY2(qt.next(), "argon2_t_cost ausente");
            QCOMPARE(qt.value(0).toInt(), 3);

            QSqlQuery qp("SELECT valor FROM config WHERE chave='argon2_p_cost'", db);
            QVERIFY2(qp.next(), "argon2_p_cost ausente");
            QCOMPARE(qp.value(0).toInt(), 4);

            db.close();
        }
        QSqlDatabase::removeDatabase(connName);
    }

    // --- ATDD ID-07: acesso com senha ----------------------------------------

    void atdd_abrirBancoSenhaCorreta() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha-medica-segura"));
    }

    void atdd_abrirBancoSenhaErradaRetornaFalse() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-certa"));
        }
        GerenciadorBanco banco2;
        QVERIFY(!banco2.abrirBanco(dbPath, "senha-errada"));
    }

    // ID-172: banco novo aceitava qualquer senha (gravava kek_check com ela).
    // Senha vazia deve ser rejeitada imediatamente.
    void tdd_senhaVaziaRejeitada() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY2(!banco.abrirBanco(dir.filePath("test.db"), ""),
                 "Senha vazia não deve abrir banco (ID-172)");
    }

    // ID-172: banco existente com kek_check não pode ser aberto com senha errada
    // — já coberto por atdd_abrirBancoSenhaErradaRetornaFalse.
    // Caso adicional: banco recém-criado com senha A não pode ser reaberto com senha B.
    void tdd_bancoNovoNaoAbreComSenhaDiferente() {
        QTemporaryDir dir;
        const QString path = dir.filePath("test.db");
        { GerenciadorBanco b; QVERIFY(b.abrirBanco(path, "senha-original")); }
        GerenciadorBanco b2;
        QVERIFY2(!b2.abrirBanco(path, "senha-invasora"),
                 "Banco inicializado com senha-A deve rejeitar senha-B");
    }

    // --- TDD ID-07: WAL mode e DIP -------------------------------------------

    void tdd_walModeAtivado() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QCOMPARE(banco.journalMode(), QString("wal"));
    }

    void tdd_implementaIRepositorioSessao() {
        GerenciadorBanco* banco = new GerenciadorBanco();
        IRepositorioSessao* repo = banco;
        QVERIFY(repo != nullptr);
        delete banco;
    }

    // --- TDD ID-07: sessoes e segmentos --------------------------------------

    void tdd_salvarSessaoApareceLista() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Consulta Cardiologia"));
        QStringList lista = banco.listarSessoes();
        QVERIFY(!lista.isEmpty());
        QVERIFY(lista.first().contains("Consulta Cardiologia"));
    }

    void tdd_carregarSessaoRecuperaSegmentos() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Teste"));
        banco.salvarSegmento(banco.sessaoAtualId(), 1000, "MEDICO", "Paciente refere dor");
        QVERIFY(banco.carregarSessao(banco.sessaoAtualId()));
        auto segs = banco.carregarSegmentos(banco.sessaoAtualId());
        QCOMPARE(static_cast<int>(segs.size()), 1);
        QCOMPARE(segs[0].texto, QString("Paciente refere dor"));
    }

    void tdd_deletarSessaoSomeLista() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Para Deletar"));
        int id = banco.sessaoAtualId();
        // Segmento garante que o CASCADE + secure_delete tem o que expurgar.
        banco.salvarSegmento(id, 0, "MEDICO", "texto a expurgar");
        QVERIFY(banco.deletarSessao(id));
        QVERIFY(banco.listarSessoes().isEmpty());
        QVERIFY(banco.carregarSegmentos(id).isEmpty());  // CASCADE removeu segmentos
    }

    // ID-152: secure_delete=ON zera páginas liberadas → PII não recuperável.
    void tdd_secureDeleteAtivoAposAbrir() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY2(banco.secureDeleteAtivo(), "PRAGMA secure_delete não habilitado");
    }

    void tdd_segmentoSalvoNaoEhPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
            QVERIFY(banco.salvarSessao("Teste"));
            banco.salvarSegmento(banco.sessaoAtualId(), 0, "MEDICO", "texto secreto unico");
        }
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray raw = f.readAll();
        QVERIFY2(!raw.contains("texto secreto unico"),
                 "Texto plaintext encontrado no arquivo SQLite -- DEK nao funcionou");
    }

    // ID-216: titulo da sessao pode conter nome do paciente → deve ser cifrado no .db,
    // mas voltar em claro via listarSessoes (round-trip pela KEK).
    void tdd_tituloSessaoNaoEhPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        const QString marcador = "PACIENTE_JOAO_DA_SILVA_XYZ";
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
            QVERIFY(banco.salvarSessao(marcador));
            // round-trip: listarSessoes decifra o titulo_enc com a KEK
            const QStringList sessoes = banco.listarSessoes();
            QVERIFY2(sessoes.size() == 1 && sessoes.first().contains(marcador),
                     "listarSessoes nao recuperou o titulo decifrado (round-trip KEK falhou)");
        }
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray raw = f.readAll();
        QVERIFY2(!raw.contains(marcador.toUtf8()),
                 "Titulo plaintext encontrado no .db -- titulo_enc nao cifrou (ID-216)");
    }
};

QTEST_GUILESS_MAIN(TestBanco)
#include "test_banco.moc"
