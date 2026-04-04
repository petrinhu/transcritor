/**
 * @file test_alias_map.cpp
 * @brief Testes ATDD + TDD do AliasMap persistido no SQLite (ID-16)
 *
 * Cobertura: salvar alias criptografado, carregar mapa por sessão,
 *            atualizar alias (upsert), isolamento entre sessões,
 *            DELETE CASCADE na remoção de sessão.
 *
 * Nota: cada teste usa QTemporaryDir para banco isolado.
 */

#include <QtTest>
#include <QTemporaryDir>
#include <QMap>
#include "backend/gerenciador_banco.hpp"

class TestAliasMap : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ─── ATDD ID-16: salvar e recuperar alias ────────────────────────────────

    /**
     * @brief ATDD ID-16 — Alias salvo numa sessão pode ser recuperado.
     *
     * Critério de aceitação: após salvarAlias("PACIENTE 1", "Dr. João"),
     * carregarAliasMap() retorna {"PACIENTE 1" → "Dr. João"}.
     */
    void atdd_salvarERecuperarAlias() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Sessão Teste"));
        int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 1", "Dr. João"));

        QMap<QString, QString> mapa = banco.carregarAliasMap(sessaoId);
        QCOMPARE(mapa.size(), 1);
        QCOMPARE(mapa["PACIENTE 1"], QString("Dr. João"));
    }

    /**
     * @brief ATDD ID-16 — display_name não está em plaintext no disco.
     *
     * Critério de aceitação: a string "Maria Souza" não aparece literalmente
     * no arquivo de banco de dados (está criptografada com AES-256-GCM).
     */
    void atdd_aliasNaoEstaEmPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha"));
            QVERIFY(banco.salvarSessao("Sessão Segura"));
            int id = banco.sessaoAtualId();
            QVERIFY(banco.salvarAlias(id, "PACIENTE 1", "Maria Souza"));
        }

        // Ler bytes do arquivo e verificar que "Maria Souza" não aparece literalmente
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray bytes = f.readAll();
        QVERIFY2(!bytes.contains("Maria Souza"), "PII em plaintext no banco!");
    }

    /**
     * @brief ATDD ID-16 — Atualizar alias reflete novo nome no carregarAliasMap.
     *
     * Critério de aceitação: após atualizarAlias("PACIENTE 1", "Dra. Ana"),
     * carregarAliasMap retorna o novo nome (não o antigo).
     */
    void atdd_atualizarAliasRefletidoNaRecuperacao() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Sessão Rename"));
        int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 1", "Paciente Original"));
        QVERIFY(banco.atualizarAlias(sessaoId, "PACIENTE 1", "Dra. Ana"));

        QMap<QString, QString> mapa = banco.carregarAliasMap(sessaoId);
        QCOMPARE(mapa["PACIENTE 1"], QString("Dra. Ana"));
    }

    /**
     * @brief ATDD ID-16 — Alias de sessão A não vaza para sessão B.
     *
     * Critério de aceitação: carregarAliasMap(sessaoB) retorna mapa vazio
     * quando só sessaoA tem aliases.
     */
    void atdd_isolamentoEntreSessoes() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));

        QVERIFY(banco.salvarSessao("Sessão A"));
        int sessaoA = banco.sessaoAtualId();
        QVERIFY(banco.salvarAlias(sessaoA, "PACIENTE 1", "Paciente de A"));

        QVERIFY(banco.salvarSessao("Sessão B"));
        int sessaoB = banco.sessaoAtualId();

        QMap<QString, QString> mapaB = banco.carregarAliasMap(sessaoB);
        QVERIFY(mapaB.isEmpty());
    }

    // ─── TDD ID-16: comportamentos unitários ─────────────────────────────────

    /**
     * @brief TDD — salvarAlias sem banco aberto retorna false.
     */
    void tdd_salvarAliasSemBancoRetornaFalse() {
        GerenciadorBanco banco; // sem abrirBanco
        QVERIFY(!banco.salvarAlias(1, "PACIENTE 1", "Nome"));
    }

    /**
     * @brief TDD — carregarAliasMap com sessão inexistente retorna mapa vazio.
     */
    void tdd_carregarMapaSessaoInexistenteRetornaVazio() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));

        QMap<QString, QString> mapa = banco.carregarAliasMap(9999);
        QVERIFY(mapa.isEmpty());
    }

    /**
     * @brief TDD — Múltiplos falantes salvos → mapa contém todos.
     */
    void tdd_multiplosFalantesSalvos() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Sessão Multi"));
        int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco.salvarAlias(sessaoId, "MÉDICO",    "Dr. Carlos"));
        QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 1", "Ana"));
        QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 2", "Bruno"));

        QMap<QString, QString> mapa = banco.carregarAliasMap(sessaoId);
        QCOMPARE(mapa.size(), 3);
        QCOMPARE(mapa["MÉDICO"],     QString("Dr. Carlos"));
        QCOMPARE(mapa["PACIENTE 1"], QString("Ana"));
        QCOMPARE(mapa["PACIENTE 2"], QString("Bruno"));
    }

    /**
     * @brief TDD — atualizarAlias cria entrada se falante_id ainda não existe (upsert).
     */
    void tdd_atualizarAliasCriaSeNaoExiste() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Sessão Upsert"));
        int sessaoId = banco.sessaoAtualId();

        // atualizarAlias sem salvarAlias prévio → deve criar
        QVERIFY(banco.atualizarAlias(sessaoId, "PACIENTE 1", "Novo Nome"));

        QMap<QString, QString> mapa = banco.carregarAliasMap(sessaoId);
        QCOMPARE(mapa["PACIENTE 1"], QString("Novo Nome"));
    }

    /**
     * @brief TDD — DELETE CASCADE: deletar sessão remove os aliases dela.
     */
    void tdd_deletarSessaoRemoveAliases() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha"));
        QVERIFY(banco.salvarSessao("Sessão Deletável"));
        int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 1", "Paciente Temporário"));

        // Confirma que existia
        QCOMPARE(banco.carregarAliasMap(sessaoId).size(), 1);

        // Deleta a sessão (CASCADE deve limpar alias_map)
        QVERIFY(banco.deletarSessao(sessaoId));

        // Alias deve ter sido removido por CASCADE
        QVERIFY(banco.carregarAliasMap(sessaoId).isEmpty());
    }

    /**
     * @brief TDD — Alias persiste após fechar e reabrir o banco (durabilidade).
     */
    void tdd_aliasPersisteFechaEAbre() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        int sessaoId;

        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-persistencia"));
            QVERIFY(banco.salvarSessao("Sessão Durável"));
            sessaoId = banco.sessaoAtualId();
            QVERIFY(banco.salvarAlias(sessaoId, "PACIENTE 1", "João Persistente"));
        } // destrutor fecha banco

        // Reabre e verifica que alias ainda está lá
        GerenciadorBanco banco2;
        QVERIFY(banco2.abrirBanco(dbPath, "senha-persistencia"));
        QVERIFY(banco2.carregarSessao(sessaoId));

        QMap<QString, QString> mapa = banco2.carregarAliasMap(sessaoId);
        QCOMPARE(mapa["PACIENTE 1"], QString("João Persistente"));
    }
};

QTEST_GUILESS_MAIN(TestAliasMap)
#include "test_alias_map.moc"
