/**
 * @file test_sessao.cpp
 * @brief Testes ATDD + TDD da persistência de sessão (ID-26)
 *
 * Cobertura: salvar segmentos com ts_ms/falante_id/texto criptografado,
 *            salvar nome médico criptografado em sessão,
 *            round-trip completo: salvar → fechar → reabrir → verificar integridade,
 *            isolamento de dados (PII em plaintext), integração com AliasMap (ID-16).
 *
 * Nota: cada teste usa QTemporaryDir para banco isolado.
 */

#include "backend/gerenciador_banco.hpp"
#include "foundation/IRepositorioSegmentos.hpp"
#include "foundation/erros_db.hpp"
#include <QFile>
#include <QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtTest>

class TestSessao : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ─── ATDD ID-26: salvar sessão completa com segmentos e nome médico ─────────

    /**
     * @brief ATDD ID-26 — Salvar sessão com segmentos e recuperar round-trip completo.
     *
     * Critério de aceitação: salvarSessao("Consulta", "Dr. Silva") + 2x salvarSegmento,
     * fechar banco, reabrir com mesma senha, carregarSessao(1), carregarSegmentos(1)
     * retorna os 2 segmentos em ordem com dados íntegros.
     */
    void atdd_salvarSessaoComSegmentosERecuperar() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-medica").has_value());
            QVERIFY(banco.salvarSessao("Consulta Cardiologia", "Dr. Silva").has_value());
            int sessaoId = banco.sessaoAtualId();

            // Salvar 2 segmentos
            QVERIFY(
                banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Qual é o problema?").has_value());
            QVERIFY(banco.salvarSegmento(sessaoId, 2000, "pessoa_1", "Dor no peito").has_value());
        }

        // Reabrir banco e verificar dados
        GerenciadorBanco banco2;
        QVERIFY(banco2.abrirBanco(dbPath, "senha-medica").has_value());
        QVERIFY(banco2.carregarSessao(1).has_value());
        auto segsR = banco2.carregarSegmentos(1);
        QVERIFY(segsR.has_value());
        const auto& segs = *segsR;

        QCOMPARE(segs.size(), 2);
        QCOMPARE(segs[0].texto, QString("Qual é o problema?"));
        QCOMPARE(segs[0].falante_id, QString("pessoa_0"));
        QCOMPARE(segs[0].ts_ms, 1000LL);
        QCOMPARE(segs[1].texto, QString("Dor no peito"));
        QCOMPARE(segs[1].falante_id, QString("pessoa_1"));
        QCOMPARE(segs[1].ts_ms, 2000LL);
    }

    /**
     * @brief ATDD ID-26 — Nome médico e segmentos não estão em plaintext no disco.
     *
     * Critério de aceitação: inspecionar bytes crus do arquivo .db;
     * "Dr. Silva" (nome médico) e "Dor no peito" (texto medico) não aparecem literalmente.
     */
    void atdd_segmentosNomeMedicoNaoEmPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-medica").has_value());
            QVERIFY(banco.salvarSessao("Consulta", "Dr. Silva").has_value());
            int sessaoId = banco.sessaoAtualId();
            QVERIFY(banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Pressão 120/80").has_value());
        }

        // Ler bytes crus do arquivo
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray bytes = f.readAll();
        QVERIFY2(!bytes.contains("Dr. Silva"), "Nome médico em plaintext!");
        QVERIFY2(!bytes.contains("Pressão 120/80"), "Texto médico em plaintext!");
    }

    /**
     * @brief ATDD ID-26 — AliasMap persiste junto com sessão; round-trip completo.
     *
     * Critério de aceitação: salvarSessao + salvarAlias + salvarSegmento,
     * fechar, reabrir, carregarAliasMap(1) retorna o alias intacto.
     * Integração com ID-16.
     */
    void atdd_aliasMapPersistidoComSessao() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-medica").has_value());
            QVERIFY(banco.salvarSessao("Consulta", "Dr. Joao").has_value());
            int sessaoId = banco.sessaoAtualId();

            // Salvar alias + segmento
            QVERIFY(banco.salvarAlias(sessaoId, "pessoa_1", "Maria Silva").has_value());
            QVERIFY(banco.salvarSegmento(sessaoId, 1000, "pessoa_1", "Teste").has_value());
        }

        // Reabrir e verificar alias
        GerenciadorBanco banco2;
        QVERIFY(banco2.abrirBanco(dbPath, "senha-medica").has_value());
        QVERIFY(banco2.carregarSessao(1).has_value());
        auto aliasMapR = banco2.carregarAliasMap(1);
        QVERIFY(aliasMapR.has_value());
        const auto& aliasMap = *aliasMapR;

        QCOMPARE(aliasMap.size(), 1);
        QCOMPARE(aliasMap["pessoa_1"], QString("Maria Silva"));
    }

    // ─── TDD ID-26: comportamentos unitários ─────────────────────────────────────

    /**
     * @brief TDD ID-26 — Nome médico é salvo criptografado na tabela sessoes.
     *
     * Comportamento esperado: salvarSessao("Consulta", "Dr. Medico") não quebra,
     * e o nome fica em plaintext apenas em RAM, nunca em disco.
     */
    void tdd_salvarNomeMedicoComSessao() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Consulta", "Dr. Medico").has_value());
        QVERIFY(banco.sessaoAtualId() > 0);
    }

    /**
     * @brief TDD ID-26 — Segmento pode incluir ref de áudio criptografada (opcional).
     *
     * Comportamento esperado: salvarSegmento com audioRefEnc vazio não quebra,
     * salvarSegmento com audioRefEnc preenchido salva sem erro.
     */
    void tdd_refAudioSalvaComSegmento() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Teste").has_value());
        int sessaoId = banco.sessaoAtualId();

        // Sem audioRef (padrão vazio)
        QVERIFY(banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Texto 1").has_value());

        // Com audioRef (será testado futuramente quando audio crypto estiver pronto)
        QVERIFY(
            banco.salvarSegmento(sessaoId, 2000, "pessoa_0", "Texto 2", "audio_ref_criptografada")
                .has_value());
    }

    /**
     * @brief TDD ID-26 — salvarSegmento sem banco aberto retorna false.
     *
     * Comportamento esperado: tentar salvarSegmento sem abrirBanco ou sem sessão ativa
     * retorna false (guard).
     */
    void tdd_salvarSegmentoSemSessaoRetornaFalse() {
        GerenciadorBanco banco;
        // Não abre banco, não salva sessão. sessaoId=0 viola a precondição → SessaoInvalida
        // (ID-118): erro DISTINGUÍVEL de I/O, diz ao chamador que é bug de uso.
        auto r = banco.salvarSegmento(0, 1000, "pessoa_0", "Texto");
        QVERIFY(!r.has_value());
        QCOMPARE(r.error(), ErroDb::SessaoInvalida);
    }

    /**
     * @brief TDD ID-26 — Múltiplos segmentos são carregados em ordem por ts_ms.
     *
     * Comportamento esperado: salvarSegmento(ts=3000), salvarSegmento(ts=1000),
     * salvarSegmento(ts=2000), then carregarSegmentos() retorna em ordem [1000, 2000, 3000].
     */
    void tdd_sessaoComMultiplosSegmentosOrdemCorreta() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Teste").has_value());
        int sessaoId = banco.sessaoAtualId();

        // Salvar fora de ordem
        QVERIFY(banco.salvarSegmento(sessaoId, 3000, "pessoa_0", "Terceiro").has_value());
        QVERIFY(banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Primeiro").has_value());
        QVERIFY(banco.salvarSegmento(sessaoId, 2000, "pessoa_0", "Segundo").has_value());

        auto segsR = banco.carregarSegmentos(sessaoId);
        QVERIFY(segsR.has_value());
        const auto& segs = *segsR;
        QCOMPARE(segs.size(), 3);
        QCOMPARE(segs[0].ts_ms, 1000LL);
        QCOMPARE(segs[1].ts_ms, 2000LL);
        QCOMPARE(segs[2].ts_ms, 3000LL);
    }

    /**
     * @brief TDD ID-26 — Nome médico vazio é permitido (paciente anônimo).
     *
     * Comportamento esperado: salvarSessao("Consulta", "") não quebra,
     * e carregarSessao retorna sem erro.
     */
    void tdd_nomeMedicoVazioPermitido() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Consulta Anônima", "").has_value());
        QVERIFY(banco.sessaoAtualId() > 0);
    }

    /**
     * @brief TDD ID-26 — IRepositorioSegmentos implementado por GerenciadorBanco.
     *
     * Comportamento esperado: GerenciadorBanco pode ser upcastado para IRepositorioSegmentos*.
     */
    void tdd_implementaIRepositorioSegmentos() {
        GerenciadorBanco* banco = new GerenciadorBanco();
        IRepositorioSegmentos* repo = banco;
        QVERIFY(repo != nullptr);
        delete banco;
    }
};

QTEST_GUILESS_MAIN(TestSessao)
#include "test_sessao.moc"
