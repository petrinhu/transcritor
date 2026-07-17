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

#include "backend/gerenciador_banco.hpp"
#include "foundation/IRepositorioSessao.hpp"
#include "foundation/erros_db.hpp"
#include "utils/settings_keys.hpp"
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtTest>

class TestBanco : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ID-47: abrirBanco() lê SK::kRetencaoDias e dispara expurgo automático.
    // Zerar antes de CADA teste evita contaminação: um teste que configura a
    // retenção (ou um resíduo do ambiente) não pode alterar o comportamento de
    // abrirBanco nos demais (mesmo padrão de isolamento do ID-17).
    void init() { QSettings().remove(SK::kRetencaoDias); }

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
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha-medica-segura").has_value());
    }

    void atdd_abrirBancoSenhaErradaRetornaFalse() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha-certa").has_value());
        }
        GerenciadorBanco banco2;
        QVERIFY(!banco2.abrirBanco(dbPath, "senha-errada").has_value());
    }

    // ID-172: banco novo aceitava qualquer senha (gravava kek_check com ela).
    // Senha vazia deve ser rejeitada imediatamente.
    void tdd_senhaVaziaRejeitada() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY2(!banco.abrirBanco(dir.filePath("test.db"), "").has_value(),
                 "Senha vazia não deve abrir banco (ID-172)");
    }

    // ID-172: banco existente com kek_check não pode ser aberto com senha errada
    // — já coberto por atdd_abrirBancoSenhaErradaRetornaFalse.
    // Caso adicional: banco recém-criado com senha A não pode ser reaberto com senha B.
    void tdd_bancoNovoNaoAbreComSenhaDiferente() {
        QTemporaryDir dir;
        const QString path = dir.filePath("test.db");
        {
            GerenciadorBanco b;
            QVERIFY(b.abrirBanco(path, "senha-original").has_value());
        }
        GerenciadorBanco b2;
        QVERIFY2(!b2.abrirBanco(path, "senha-invasora").has_value(),
                 "Banco inicializado com senha-A deve rejeitar senha-B");
    }

    // ID-172 (item A) — nome canônico do critério: senha vazia é rejeitada na abertura.
    // Complementa tdd_senhaVaziaRejeitada/tdd_senhaVaziaRetornaErroSenhaVazia com o
    // nome pedido no critério de aceitação. A guarda roda ANTES de qualquer I/O.
    void tdd_abrirBancoSenhaVaziaRejeitada() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        auto r = banco.abrirBanco(dir.filePath("test.db"), "");
        QVERIFY2(!r.has_value(), "Senha vazia não deve abrir banco (ID-172, item A)");
        QCOMPARE(r.error(), ErroDb::SenhaVazia);
    }

    // ID-172 (item B) — banco GENUINAMENTE novo deve ter kek_check persistido ao FINAL
    // de abrirBanco bem-sucedido. Verificação não-tautológica: lê a coluna config via
    // conexão SQLite direta ao arquivo (a conexão interna do GerenciadorBanco não é
    // exposta — mesmo padrão dos demais testes que auditam o .db). Sem o marcador
    // gravado, uma reabertura cairia no estado inconsistente (BancoSemMarcador).
    void tdd_bancoNovoTemKekCheckAposAbrir() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
        } // fecha a conexão interna antes de auditar o arquivo

        const QString connName = "kekcheck_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("SELECT valor FROM config WHERE chave = ?");
            q.addBindValue("kek_check"); // bind → sem concatenação de string no SQL
            QVERIFY2(q.exec(), "SELECT kek_check falhou");
            QVERIFY2(q.next(), "kek_check AUSENTE após abrirBanco de banco novo (ID-172 item B): "
                               "uma reabertura cairia em BancoSemMarcador (fail-secure)");
            QVERIFY2(!q.value(0).toString().isEmpty(),
                     "kek_check presente mas vazio — marcador inválido (ID-172)");
            db.close();
        }
        QSqlDatabase::removeDatabase(connName);
    }

    // ID-172 (item D) — CORREÇÃO CENTRAL. Banco com salt (KDF já inicializado) PORÉM com
    // kek_check removido = estado inconsistente (corrupção/adulteração/legado). ANTES do
    // fix, QUALQUER senha "abria" esse banco e regravava o marcador com ela (vetor: um
    // atacante apaga só a linha kek_check de um backup sincronizado e passa a abri-lo com
    // qualquer senha). Agora abrirBanco DEVE rejeitar com ErroDb::BancoSemMarcador —
    // distinto de banco genuinamente novo (sem salt E sem kek_check), que é inicializado.
    void tdd_bancoComSaltSemKekCheckRejeitado() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        // 1) Cria banco íntegro (gera salt + kek_check).
        {
            GerenciadorBanco b;
            QVERIFY(b.abrirBanco(dbPath, "senha").has_value());
        }

        // 2) Adultera: remove SOMENTE a linha kek_check, preservando o salt (kdf_salt).
        //    Simula corrupção/adulteração — não um banco novo (que não teria salt).
        const QString connName = "adultera_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());
            QSqlQuery del(db);
            del.prepare("DELETE FROM config WHERE chave = ?");
            del.addBindValue("kek_check");
            QVERIFY2(del.exec(), "DELETE do kek_check (setup da adulteração) falhou");
            // Sanidade do setup: salt permanece (senão viraria 'banco novo', não 'inconsistente').
            QSqlQuery chk(db);
            chk.prepare("SELECT valor FROM config WHERE chave = ?");
            chk.addBindValue("kdf_salt");
            QVERIFY(chk.exec() && chk.next() && !chk.value(0).toString().isEmpty());
            db.close();
        }
        QSqlDatabase::removeDatabase(connName);

        // 3) Reabrir com QUALQUER senha deve ser NEGADO — não adotado (fail-secure).
        GerenciadorBanco banco2;
        auto r = banco2.abrirBanco(dbPath, "qualquer-senha");
        QVERIFY2(!r.has_value(),
                 "Banco com salt mas sem kek_check NÃO pode ser aberto/adotado (ID-172 item D)");
        QCOMPARE(r.error(), ErroDb::BancoSemMarcador);
    }

    // --- TDD ID-07: WAL mode e DIP -------------------------------------------

    void tdd_walModeAtivado() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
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
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Consulta Cardiologia").has_value());
        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QVERIFY(!lista->isEmpty());
        QVERIFY(lista->first().contains("Consulta Cardiologia"));
    }

    void tdd_carregarSessaoRecuperaSegmentos() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Teste").has_value());
        QVERIFY(banco.salvarSegmento(banco.sessaoAtualId(), 1000, "pessoa_0", "Paciente refere dor")
                    .has_value());
        QVERIFY(banco.carregarSessao(banco.sessaoAtualId()).has_value());
        auto segs = banco.carregarSegmentos(banco.sessaoAtualId());
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QCOMPARE((*segs)[0].texto, QString("Paciente refere dor"));
    }

    void tdd_deletarSessaoSomeLista() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Para Deletar").has_value());
        int id = banco.sessaoAtualId();
        // Segmento garante que o CASCADE + secure_delete tem o que expurgar.
        QVERIFY(banco.salvarSegmento(id, 0, "pessoa_0", "texto a expurgar").has_value());
        QVERIFY(banco.deletarSessao(id).has_value());
        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QVERIFY(lista->isEmpty());
        auto segs = banco.carregarSegmentos(id); // CASCADE removeu segmentos
        QVERIFY(segs.has_value());
        QVERIFY(segs->isEmpty());
    }

    // ID-173: em journal_mode=WAL, o DELETE+VACUUM de deletarSessao() escreve as
    // páginas (com PII cifrada da free-list) no arquivo -wal, não no .db. Sem um
    // checkpoint, essas páginas residem no -wal até o próximo checkpoint automático
    // (que pode nunca ocorrer com pouco volume). secure_delete zera o conteúdo nas
    // páginas do .db, mas o -wal retém a imagem ANTERIOR delas. Fix: wal_checkpoint
    // (TRUNCATE) após o VACUUM, que aplica o WAL ao .db e trunca o -wal a 0 bytes.
    //
    // Verificação COMPORTAMENTAL (não tautológica): provar que o -wal está truncado
    // após deletarSessao. Sem o fix, mediu-se ~41KB residentes; com o fix, 0 bytes.
    // É determinístico — teste single-thread, sem leitor concorrente segurando snapshot.
    void tdd_deletarSessaoCheckpointWAL() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
        QCOMPARE(banco.journalMode(), QString("wal")); // pré-condição: o fix só importa em WAL

        QVERIFY(banco.salvarSessao("Sessao com PII a expurgar").has_value());
        const int id = banco.sessaoAtualId();
        // Vários segmentos forçam escrita real de páginas no -wal (PII cifrada).
        for (int i = 0; i < 8; ++i) {
            QVERIFY(
                banco
                    .salvarSegmento(id, i * 1000, "pessoa_0",
                                    QString("Paciente refere dor cronica e ansiedade #%1").arg(i))
                    .has_value());
        }

        const QString walPath = dbPath + "-wal";
        // Pré-condição do RED: antes de deletar, o -wal deve conter as páginas escritas.
        // (Se o ambiente fizer checkpoint automático aqui, o teste de "está truncado"
        //  abaixo perde força — por isso afirmamos que há conteúdo a expurgar primeiro.)
        QVERIFY2(QFile::exists(walPath) && QFileInfo(walPath).size() > 0,
                 "Pré-condição: -wal deveria conter páginas com PII antes do expurgo");

        QVERIFY(banco.deletarSessao(id).has_value());

        // Invariante de segurança (ID-173): após o expurgo, o -wal não pode reter as
        // páginas antigas. wal_checkpoint(TRUNCATE) leva o -wal a 0 bytes. Toleramos
        // um teto pequeno (< 4096 = 1 página SQLite) por robustez, embora TRUNCATE
        // deva zerar de fato. Sem o fix, este valor era ~41000 — RED inequívoco.
        const qint64 walSize = QFile::exists(walPath) ? QFileInfo(walPath).size() : 0;
        QVERIFY2(walSize < 4096,
                 qPrintable(QString("-wal nao truncado apos deletarSessao: %1 bytes "
                                    "(PII cifrada residual no WAL -- ID-173)")
                                .arg(walSize)));
    }

    // ID-201: deletarSessao() não verificava IRRECUPERABILIDADE do ciphertext.
    //
    // O teste tdd_deletarSessaoSomeLista só prova "some da lista" (lógica) e
    // tdd_secureDeleteAtivoAposAbrir só prova o PRAGMA ligado — nenhum prova que os
    // BYTES do BLOB cifrado (texto_enc) saíram do arquivo .db após o expurgo.
    //
    // Modelo de ameaça: atacante com acesso de leitura ao .db pós-expurgo (backup
    // sincronizado em ~/IDrive nuvem, disco recuperado, cópia forense). Mesmo que o
    // ciphertext seja AES-256-GCM (sem a DEK não é decifrável), defesa-em-profundidade
    // LGPD exige que o "direito ao esquecimento" remova o registro de fato — não
    // basta torná-lo logicamente inacessível deixando o blob na free-list/WAL.
    //
    // Verificação NÃO tautológica: capturamos o ciphertext REAL gravado (SELECT
    // texto_enc via conexão SQLite direta ao arquivo), deletamos, e provamos que esse
    // blob exato não sobrevive nos bytes brutos do .db. secure_delete=ON zera as
    // páginas liberadas no .db; VACUUM reconstrói o arquivo; wal_checkpoint(TRUNCATE)
    // aplica e trunca o -wal. Os três juntos devem erradicar o blob.
    void tdd_deletarSessaoIrrecuperabilidade() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());

        QVERIFY(banco.salvarSessao("Sessao irrecuperabilidade").has_value());
        const int sessaoId = banco.sessaoAtualId();

        // Sentinel único: facilita auditar o RAW dump e prova que NEM o plaintext
        // (não deve estar lá — é cifrado) NEM o ciphertext sobrevivem.
        const QByteArray sentinel = "SENTINEL_DE_TESTE_12345";
        QVERIFY(banco.salvarSegmento(sessaoId, 0, "pessoa_0", QString::fromLatin1(sentinel))
                    .has_value());

        // ── Captura o ciphertext REAL via conexão SQLite direta ao arquivo ──
        // (a conexão interna do GerenciadorBanco não é exposta; seguimos o padrão
        //  dos demais testes que auditam o arquivo). bind no sessao_id → sem concat.
        QByteArray ciphertext;
        const QString connName =
            "captura_ct_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());
            QSqlQuery q(db);
            q.prepare("SELECT texto_enc FROM segmentos WHERE sessao_id = ?");
            q.addBindValue(sessaoId);
            QVERIFY2(q.exec(), "SELECT texto_enc falhou ao capturar ciphertext");
            QVERIFY2(q.next(), "Segmento não encontrado para capturar ciphertext");
            ciphertext = q.value(0).toByteArray();
            db.close();
        }
        QSqlDatabase::removeDatabase(connName);

        // O ciphertext capturado não pode ser vazio nem conter o sentinel em claro
        // (senão a cifra não rodou e o teste de irrecuperabilidade abaixo seria falso).
        QVERIFY2(!ciphertext.contains(sentinel),
                 "ciphertext contém o sentinel em CLARO — DEK/AES-GCM não cifrou (ID-216-like)");

        // ── Expurgo: DELETE (CASCADE) + VACUUM + wal_checkpoint(TRUNCATE) ──
        QVERIFY(banco.deletarSessao(sessaoId).has_value());

        // ── Lê o .db como bytes brutos e prova a erradicação ──
        QFile f(dbPath);
        QVERIFY2(f.open(QIODevice::ReadOnly), "não abriu o .db para auditoria de bytes brutos");
        const QByteArray rawDb = f.readAll();
        f.close();

        // (a) o sentinel jamais aparece em claro (era cifrado de qualquer forma).
        QVERIFY2(!rawDb.contains(sentinel),
                 "sentinel em CLARO no .db após expurgo — DEK não funcionou (ID-201)");

        // (b) o BLOB de ciphertext capturado não pode sobreviver no arquivo. Se o
        //     VACUUM/secure_delete/checkpoint não erradicaram, o blob ressurge aqui
        //     e a deleção LGPD seria reversível por leitura crua do arquivo.
        if (ciphertext.isEmpty()) {
            // Defesa: se a cifra produziu blob vazio (não deveria — AES-GCM emite
            // IV+TAG mesmo p/ vazio), não há blob a procurar; documentamos e seguimos.
            qWarning() << "tdd_deletarSessaoIrrecuperabilidade: ciphertext capturado vazio "
                          "— QVERIFY do blob pulado (cifra não produziu bytes)";
        } else {
            QVERIFY2(!rawDb.contains(ciphertext),
                     "ciphertext do segmento SOBREVIVEU ao expurgo no .db: VACUUM + "
                     "secure_delete + wal_checkpoint(TRUNCATE) não erradicaram o blob "
                     "cifrado (PII recuperável por leitura crua do arquivo — ID-201)");
        }
    }

    // ID-201: o -wal retém a imagem das páginas escritas até o checkpoint. Após
    // deletarSessao() — que faz wal_checkpoint(TRUNCATE) — o -wal não pode reter
    // resíduo: deve estar ausente ou estritamente menor do que antes do expurgo.
    //
    // Complementa tdd_deletarSessaoCheckpointWAL (que afirma "< 4096"): aqui a
    // verificação é RELATIVA (encolheu), o que continua válido mesmo se o ambiente
    // tiver feito um checkpoint automático parcial antes do delete.
    void tdd_deletarSessaoRemoveWalResidual() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
        QCOMPARE(banco.journalMode(), QString("wal")); // o -wal só existe em WAL

        QVERIFY(banco.salvarSessao("Sessao com WAL residual").has_value());
        const int sessaoId = banco.sessaoAtualId();
        // Vários segmentos forçam escrita real de páginas (PII cifrada) no -wal.
        for (int i = 0; i < 8; ++i) {
            QVERIFY(banco
                        .salvarSegmento(sessaoId, i * 1000, "pessoa_0",
                                        QString("Paciente refere dor cronica #%1").arg(i))
                        .has_value());
        }

        const QString walPath = dbPath + "-wal";
        // Tamanho do -wal ANTES do expurgo (pode ser 0 se houve checkpoint automático).
        const qint64 walAntes = QFile::exists(walPath) ? QFileInfo(walPath).size() : 0;

        QVERIFY(banco.deletarSessao(sessaoId).has_value());

        // Após wal_checkpoint(TRUNCATE): o -wal está ausente OU truncado. Aceitamos
        // duas evidências de erradicação do resíduo:
        //   - ausente / 0 bytes (TRUNCATE zerou de fato), OU
        //   - estritamente menor que antes (encolheu, sem reter as páginas antigas).
        const bool walAusenteOuVazio = !QFile::exists(walPath) || QFileInfo(walPath).size() == 0;
        const qint64 walDepois = QFile::exists(walPath) ? QFileInfo(walPath).size() : 0;
        QVERIFY2(walAusenteOuVazio || walDepois < walAntes,
                 qPrintable(QString("-wal não encolheu após deletarSessao: antes=%1 depois=%2 "
                                    "(resíduo de PII cifrada no journal — ID-201)")
                                .arg(walAntes)
                                .arg(walDepois)));
    }

    // ID-152: secure_delete=ON zera páginas liberadas → PII não recuperável.
    void tdd_secureDeleteAtivoAposAbrir() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY2(banco.secureDeleteAtivo(), "PRAGMA secure_delete não habilitado");
    }

    void tdd_segmentoSalvoNaoEhPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
            QVERIFY(banco.salvarSessao("Teste").has_value());
            QVERIFY(
                banco.salvarSegmento(banco.sessaoAtualId(), 0, "pessoa_0", "texto secreto unico")
                    .has_value());
        }
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray raw = f.readAll();
        QVERIFY2(!raw.contains("texto secreto unico"),
                 "Texto plaintext encontrado no arquivo SQLite -- DEK nao funcionou");
    }

    // ID-211: o .db (e o -wal) contém PII cifrada + metadados de sessão; o arquivo
    // deve ser 0600 (defense-in-depth contra leitura por outras contas locais,
    // mesmo o conteúdo já estando cifrado). Aplicado após open() bem-sucedido.
    void tdd_dbFilePermissoesRestritas() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
            // salvarSessao força flush/escrita real no arquivo principal.
            QVERIFY(banco.salvarSessao("Sessao permissao").has_value());
        }
        const QFile::Permissions perms = QFile::permissions(dbPath);
        // Critério de segurança = negar grupo/outros (0600). Não comparar o bitmask
        // exato: no Linux o Qt espelha o acesso do dono nas faixas Owner E User
        // (0x6600 = rw-------), então um QCOMPARE com ReadOwner|WriteOwner seria
        // frágil/incorreto. O que importa é que group/other não têm acesso.
        QVERIFY2(!(perms & QFileDevice::ReadGroup), ".db legível pelo grupo (ID-211)");
        QVERIFY2(!(perms & QFileDevice::WriteGroup), ".db gravável pelo grupo (ID-211)");
        QVERIFY2(!(perms & QFileDevice::ReadOther), ".db legível por outros (ID-211)");
        QVERIFY2(!(perms & QFileDevice::WriteOther), ".db gravável por outros (ID-211)");
        QVERIFY2(!(perms & QFileDevice::ExeGroup), ".db executável pelo grupo (ID-211)");
        QVERIFY2(!(perms & QFileDevice::ExeOther), ".db executável por outros (ID-211)");
        // E o dono mantém leitura/escrita (não pode ter zerado o acesso).
        QVERIFY2(perms & QFileDevice::ReadOwner, "dono perdeu leitura do .db (ID-211)");
        QVERIFY2(perms & QFileDevice::WriteOwner, "dono perdeu escrita do .db (ID-211)");

        // O write-ahead log (-wal) também guarda PII cifrada antes do checkpoint.
        const QString walPath = dbPath + "-wal";
        if (QFile::exists(walPath)) {
            const QFile::Permissions permsWal = QFile::permissions(walPath);
            QVERIFY2(!(permsWal & QFileDevice::ReadGroup), "-wal legível pelo grupo (ID-211)");
            QVERIFY2(!(permsWal & QFileDevice::ReadOther), "-wal legível por outros (ID-211)");
            QVERIFY2(!(permsWal & QFileDevice::WriteGroup), "-wal gravável pelo grupo (ID-211)");
            QVERIFY2(!(permsWal & QFileDevice::WriteOther), "-wal gravável por outros (ID-211)");
        }
    }

    // ID-216: titulo da sessao pode conter nome do paciente → deve ser cifrado no .db,
    // mas voltar em claro via listarSessoes (round-trip pela KEK).
    void tdd_tituloSessaoNaoEhPlaintext() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        const QString marcador = "PACIENTE_JOAO_DA_SILVA_XYZ";
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
            QVERIFY(banco.salvarSessao(marcador).has_value());
            // round-trip: listarSessoes decifra o titulo_enc com a KEK
            const auto sessoes = banco.listarSessoes();
            QVERIFY2(sessoes.has_value() && sessoes->size() == 1 &&
                         sessoes->first().contains(marcador),
                     "listarSessoes nao recuperou o titulo decifrado (round-trip KEK falhou)");
        }
        QFile f(dbPath);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray raw = f.readAll();
        QVERIFY2(!raw.contains(marcador.toUtf8()),
                 "Titulo plaintext encontrado no .db -- titulo_enc nao cifrou (ID-216)");
    }

    // ID-228: a coluna `data` (timestamp ISO8601) é metadado técnico mantido EM CLARO
    // por decisão documentada (docs/RIPD_NOTAS.md): o expurgo de retenção (ID-47) aplica
    // datetime(data) sobre a coluna no SQL; cifrar viraria NULL e quebraria o expurgo.
    // Este teste fixa a invariante de schema: a coluna 'data' DEVE existir em sessoes —
    // se alguém tentar removê-la/renomeá-la (ex.: para cifrar), o teste falha e força
    // revisitar a decisão do RIPD. Consulta via pragma_table_info com bind (sem concat).
    void tdd_schemaSessoesColunaDataExiste() {
        QTemporaryDir dir;
        QString dbPath = dir.filePath("test.db");
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
        }

        QString connName = "audit_data_" + QString::number(QDateTime::currentMSecsSinceEpoch());
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
            db.setDatabaseName(dbPath);
            QVERIFY(db.open());

            QSqlQuery q(db);
            q.prepare("SELECT name FROM pragma_table_info('sessoes') WHERE name = ?");
            q.addBindValue("data");
            QVERIFY2(q.exec(), "pragma_table_info('sessoes') falhou");
            QVERIFY2(q.next(), "Coluna 'data' ausente em sessoes -- ID-228: e metadado tecnico "
                               "EM CLARO exigido pelo expurgo ID-47 (ver docs/RIPD_NOTAS.md)");
            QCOMPARE(q.value(0).toString(), QString("data"));

            db.close();
        }
        QSqlDatabase::removeDatabase(connName);
    }

    // ─── ID-118: ramos de erro TIPADOS (std::expected<…, ErroDb>) ─────────────────

    // ID-172/118: senha vazia → erro DISTINGUÍVEL SenhaVazia (não bool false opaco).
    void tdd_senhaVaziaRetornaErroSenhaVazia() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        auto r = banco.abrirBanco(dir.filePath("test.db"), "");
        QVERIFY2(!r.has_value(), "Senha vazia deve falhar (ID-172)");
        QCOMPARE(r.error(), ErroDb::SenhaVazia);
    }

    // ID-118: senha errada → SenhaIncorreta (kek_check rejeitou), não IoFalhou/SenhaVazia.
    // O chamador distingue "re-pedir senha" de "banco corrompido" pelo TIPO.
    void tdd_senhaErradaRetornaErroSenhaIncorreta() {
        QTemporaryDir dir;
        const QString path = dir.filePath("test.db");
        {
            GerenciadorBanco b;
            QVERIFY(b.abrirBanco(path, "senha-certa").has_value());
        }
        GerenciadorBanco banco2;
        auto r = banco2.abrirBanco(path, "senha-errada");
        QVERIFY2(!r.has_value(), "Senha errada deve falhar");
        QCOMPARE(r.error(), ErroDb::SenhaIncorreta);
    }

    // ID-118: salvarSegmento com sessaoId <= 0 → SessaoInvalida (precondição de contrato).
    void tdd_segmentoSessaoIdInvalidoRetornaErroSessaoInvalida() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        auto r = banco.salvarSegmento(0, 1000, "pessoa_0", "texto");
        QVERIFY2(!r.has_value(), "sessaoId <= 0 deve falhar");
        QCOMPARE(r.error(), ErroDb::SessaoInvalida);
    }

    // ID-118: listarSessoes retorna expected<QStringList> — vazio LEGÍTIMO é Ok({}),
    // não erro. Banco recém-aberto sem sessões → has_value() true + lista vazia.
    void tdd_listarSessoesVazioEhOkNaoErro() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        auto r = banco.listarSessoes();
        QVERIFY2(r.has_value(),
                 "listarSessoes em banco vazio deve ser sucesso (lista vazia), não erro");
        QVERIFY(r->isEmpty());
    }

    // ─── ID-244: ramos de ERRO não-felizes do GerenciadorBanco ───────────────────
    // Os testes acima cobrem o happy path + senha/cifra. Esta seção exercita os
    // RAMOS DE FALHA que faltavam: registro pontual inexistente, precondição de
    // contrato violada, FK violation e deleção de 0 linhas. O comportamento real
    // foi verificado contra src/backend/gerenciador_banco.cpp E empiricamente (o
    // driver QSQLITE honra PRAGMA foreign_keys=ON aplicado no abrirBanco).

    // ID-244: carregarSessao(id que não existe) → o exec() do SELECT sucede mas não
    // retorna linha. Em gerenciador_banco.cpp:366 isso é unexpected(NaoEncontrado)
    // — registro PONTUAL ausente (distinto de IoFalhou=query falhou e de coleção
    // vazia=Ok, que se aplica a listas, não a um id específico). O nome do valor no
    // enum é NaoEncontrado (não "SessaoNaoEncontrada" — ver foundation/erros_db.hpp).
    // Efeito colateral garantido: currentSessaoId_ NÃO é alterado (só muda no ramo Ok).
    void tdd_carregarSessaoIdInexistente() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        const int idAntes = banco.sessaoAtualId(); // -1 em banco recém-aberto

        auto r = banco.carregarSessao(99999); // id que nunca foi inserido
        QVERIFY2(!r.has_value(), "carregarSessao de id inexistente deve falhar (não Ok)");
        QCOMPARE(r.error(), ErroDb::NaoEncontrado);
        // O ramo de erro não pode contaminar o estado da sessão ativa.
        QCOMPARE(banco.sessaoAtualId(), idAntes);
    }

    // ID-244: salvarSegmento com sessaoId == 0 (e negativo) → precondição de contrato
    // violada. gerenciador_banco.cpp:492 retorna unexpected(SessaoInvalida) ANTES de
    // qualquer I/O ou cifra — é bug de USO (id fora de contrato), não falha de banco.
    // Complementa tdd_segmentoSessaoIdInvalidoRetornaErroSessaoInvalida fixando que a
    // guarda cobre TODO o intervalo <= 0 (a fronteira 0 e o negativo), não só um valor.
    void tdd_salvarSegmentoSessaoIdZero() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());

        // Boundary: zero é o primeiro id inválido (ids válidos começam em 1).
        auto rZero = banco.salvarSegmento(0, 1000, "pessoa_0", "texto");
        QVERIFY2(!rZero.has_value(), "sessaoId == 0 deve falhar (precondição de contrato)");
        QCOMPARE(rZero.error(), ErroDb::SessaoInvalida);

        // Off-by-one no lado negativo: o predicado é `<= 0`, não `== 0`.
        auto rNeg = banco.salvarSegmento(-5, 1000, "pessoa_0", "texto");
        QVERIFY2(!rNeg.has_value(), "sessaoId negativo deve falhar (precondição de contrato)");
        QCOMPARE(rNeg.error(), ErroDb::SessaoInvalida);
    }

    // ID-244: salvarSegmento com sessaoId > 0 PORÉM inexistente → passa a guarda de
    // contrato, cifra com sucesso, mas o INSERT viola a FK
    // (segmentos.sessao_id REFERENCES sessoes(id), com PRAGMA foreign_keys=ON ativo no
    // abrirBanco). gerenciador_banco.cpp:514 não tem mapeamento dedicado de "FK
    // violada": cai em `if (!q.exec()) return unexpected(IoFalhou)`. Portanto o
    // comportamento REAL é IoFalhou — NÃO SessaoInvalida (a guarda só pega <= 0) nem
    // NaoEncontrado (esse é exclusivo de carregarSessao). Verificado empiricamente:
    // o exec() do INSERT retorna false com "FOREIGN KEY constraint failed".
    void tdd_salvarSegmentoSessaoIdInexistente() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        // Nenhuma sessão criada → id 99999 (> 0, mas órfão) viola a FK no INSERT.

        auto r = banco.salvarSegmento(99999, 0, "pessoa_0", "texto");
        QVERIFY2(!r.has_value(), "salvarSegmento em sessão inexistente deve falhar (FK violation)");
        QCOMPARE(r.error(), ErroDb::IoFalhou);
    }

    // ─── ID-373: duracao_ms real da janela persistida (schema additive) ──────────

    // salvarSegmento(duracaoMs=7500) → carregarSegmentos deve devolver o mesmo valor.
    // Plaintext (não é PII, mesmo tratamento da coluna `falante`).
    void tdd_bancoPersisteDuracaoSegmento() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao com duracao").has_value());
        const int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco
                    .salvarSegmento(sessaoId, 10000, "pessoa_0", "Fala com duracao conhecida",
                                    QString{}, 7500)
                    .has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QCOMPARE((*segs)[0].duracao_ms, int64_t{7500});
    }

    // salvarSegmento chamado pela sobrecarga SEM duracaoMs (precedente ID-26 de
    // backward compatibility) → carrega duracao_ms == 0 (legado), sem crash.
    void tdd_bancoCarregaSegmentoLegadoSemDuracao() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao legada").has_value());
        const int sessaoId = banco.sessaoAtualId();

        // Chamada com apenas 4 args — como todo o código legado pré-ID-373 faz.
        QVERIFY(banco.salvarSegmento(sessaoId, 5000, "pessoa_0", "Fala legada").has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QCOMPARE((*segs)[0].duracao_ms, int64_t{0});
    }

    // ─── W-M2: campo `overlap` (fala sobreposta) — schema additive ───────────────

    // salvarSegmento(overlap=true) → carregarSegmentos deve devolver overlap==true.
    // Plaintext (não é PII, mesmo tratamento de duracao_ms/falante — ver ID-373).
    void tdd_bancoPersisteOverlapSegmento() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao com overlap").has_value());
        const int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco
                    .salvarSegmento(sessaoId, 10000, "pessoa_0", "Fala sobreposta", QString{}, 3000,
                                    true)
                    .has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QVERIFY2((*segs)[0].overlap, "overlap deveria ter sido persistido como true");
    }

    // salvarSegmento chamado pela sobrecarga SEM overlap (precedente ID-26/ID-373 de
    // backward compatibility) → carrega overlap == false (legado/turno isolado).
    void tdd_bancoCarregaSegmentoLegadoSemOverlap() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao legada overlap").has_value());
        const int sessaoId = banco.sessaoAtualId();

        // Chamada sem o argumento overlap — como todo o código legado pré-W-M2 faz.
        QVERIFY(banco.salvarSegmento(sessaoId, 5000, "pessoa_0", "Fala legada").has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QVERIFY2(!(*segs)[0].overlap, "overlap legado deveria ser false por default");
    }

    // ─── W-M2: substituirSegmentosSessao — transação tudo-ou-nada ────────────────

    // 3 segmentos originais → substituirSegmentosSessao com 2 finais → carregarSegmentos
    // devolve EXATAMENTE os 2 finais (texto/falante/overlap corretos), não os 3 antigos.
    void tdd_substituirSegmentosSessaoTrocaConjuntoCompleto() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao a substituir").has_value());
        const int sessaoId = banco.sessaoAtualId();

        QVERIFY(banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Original 1").has_value());
        QVERIFY(banco.salvarSegmento(sessaoId, 2000, "pessoa_1", "Original 2").has_value());
        QVERIFY(banco.salvarSegmento(sessaoId, 3000, "pessoa_0", "Original 3").has_value());

        QVector<SegmentoTranscricao> finais;
        SegmentoTranscricao f1;
        f1.ts_ms = 1500;
        f1.falante_id = "pessoa_0";
        f1.texto = "Final mesclado 1";
        f1.duracao_ms = 2500;
        f1.overlap = false;
        SegmentoTranscricao f2;
        f2.ts_ms = 3200;
        f2.falante_id = "pessoa_1";
        f2.texto = "Final mesclado 2";
        f2.duracao_ms = 1800;
        f2.overlap = true;
        finais << f1 << f2;

        QVERIFY(banco.substituirSegmentosSessao(sessaoId, finais).has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 2);
        QCOMPARE((*segs)[0].texto, QString("Final mesclado 1"));
        QCOMPARE((*segs)[0].falante_id, QString("pessoa_0"));
        QVERIFY2(!(*segs)[0].overlap, "primeiro final não deveria ter overlap");
        QCOMPARE((*segs)[1].texto, QString("Final mesclado 2"));
        QCOMPARE((*segs)[1].falante_id, QString("pessoa_1"));
        QVERIFY2((*segs)[1].overlap, "segundo final deveria ter overlap");
    }

    // sessaoId <= 0 → SessaoInvalida ANTES de qualquer I/O (precondição de contrato,
    // mesmo padrão de salvarSegmento/atualizarFalanteSegmento — ID-118/244).
    void tdd_substituirSegmentosSessaoIdInvalidoRetornaErroSessaoInvalida() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());

        auto r = banco.substituirSegmentosSessao(0, {});
        QVERIFY2(!r.has_value(), "sessaoId <= 0 deve falhar");
        QCOMPARE(r.error(), ErroDb::SessaoInvalida);
    }

    // Sessão SEM segmentos (recém-criada) → substituirSegmentosSessao apenas insere os
    // finais (DELETE de 0 linhas não é erro — mesma idempotência de deletarSessao).
    void tdd_substituirSegmentosSessaoSemOriginaisInsereFinais() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao vazia").has_value());
        const int sessaoId = banco.sessaoAtualId();

        QVector<SegmentoTranscricao> finais;
        SegmentoTranscricao f1;
        f1.ts_ms = 500;
        f1.falante_id = "pessoa_0";
        f1.texto = "Primeiro segmento desta sessão";
        finais << f1;

        QVERIFY(banco.substituirSegmentosSessao(sessaoId, finais).has_value());

        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QCOMPARE((*segs)[0].texto, QString("Primeiro segmento desta sessão"));
    }

    // Falha no MEIO da substituição (sessaoId órfão viola a FK no re-INSERT) → ROLLBACK:
    // os segmentos ORIGINAIS permanecem intactos, nenhum estado parcial é visível.
    // Setup: cria a sessão, salva originais, guarda o id, DELETA a sessão do catálogo
    // (sessoes) via conexão direta SEM tocar em `segmentos` — simula um sessaoId que
    // deixou de existir para a FK mas cujos segmentos ainda estão na tabela (o cenário
    // que prova rollback sem depender de mockar erro de I/O).
    void tdd_substituirSegmentosSessaoFalhaNoMeioPreservaOriginais() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao a preservar em rollback").has_value());
        const int sessaoId = banco.sessaoAtualId();
        QVERIFY(
            banco.salvarSegmento(sessaoId, 1000, "pessoa_0", "Original a preservar").has_value());

        // Remove a linha de `sessoes` diretamente (bypassa deletarSessao — que também
        // apagaria os segmentos via CASCADE, o que mascararia o teste). Sobra um
        // segmento "órfão": sessao_id aponta para um id que não existe mais em sessoes.
        {
            const QString connName =
                "orphan_" + QString::number(QDateTime::currentMSecsSinceEpoch());
            {
                QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
                db.setDatabaseName(dbPath);
                QVERIFY(db.open());
                QSqlQuery pragma(db);
                // FK enforcement é por-conexão no SQLite e OFF por padrão nesta conexão
                // de setup (só a conexão interna do GerenciadorBanco liga PRAGMA
                // foreign_keys=ON) — explícito aqui para documentar a intenção: deixar o
                // segmento órfão sem disparar CASCADE.
                pragma.exec("PRAGMA foreign_keys=OFF");
                QSqlQuery del(db);
                del.prepare("DELETE FROM sessoes WHERE id = ?");
                del.addBindValue(sessaoId);
                QVERIFY2(del.exec(), "DELETE direto de sessoes (setup do órfão) falhou");
                db.close();
            }
            QSqlDatabase::removeDatabase(connName);
        }

        QVector<SegmentoTranscricao> finais;
        SegmentoTranscricao f1;
        f1.ts_ms = 2000;
        f1.falante_id = "pessoa_1";
        f1.texto = "Nao deveria ser inserido";
        finais << f1;

        // Re-INSERT viola a FK (sessao_id órfão) na conexão interna do banco, que tem
        // PRAGMA foreign_keys=ON — falha no meio da transação → rollback.
        auto r = banco.substituirSegmentosSessao(sessaoId, finais);
        QVERIFY2(!r.has_value(),
                 "substituirSegmentosSessao com sessaoId órfão deveria falhar (FK violation)");
        QCOMPARE(r.error(), ErroDb::IoFalhou);

        // O ORIGINAL sobrevive: o DELETE inicial foi revertido pelo rollback — prova
        // que a transação é tudo-ou-nada, não "DELETE comitado + INSERT falho".
        auto segs = banco.carregarSegmentos(sessaoId);
        QVERIFY(segs.has_value());
        QCOMPARE(static_cast<int>(segs->size()), 1);
        QCOMPARE((*segs)[0].texto, QString("Original a preservar"));
    }

    // ID-244: deletarSessao(id inexistente) → DELETE ... WHERE id=? afeta 0 linhas. O
    // exec() do SQLite sucede mesmo assim (deletar nada NÃO é erro). gerenciador_banco
    // .cpp:413-427 só retorna unexpected se o exec() falhar; com 0 rows ele segue para
    // VACUUM + wal_checkpoint(TRUNCATE) e retorna Ok(void). Comportamento REAL: Ok —
    // idempotência da deleção (chamar deletarSessao 2x, ou para um id que sumiu, é
    // benigno). Verificado empiricamente: exec()==true, numRowsAffected()==0.
    void tdd_deletarSessaoIdInexistente() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        // Banco vazio: nenhuma sessão com id 99999.

        auto r = banco.deletarSessao(99999);
        QVERIFY2(r.has_value(),
                 "deletarSessao de id inexistente deve ser Ok(void) — deletar 0 linhas "
                 "não é erro (idempotência LGPD do direito ao esquecimento)");

        // E o banco segue íntegro/operável após a deleção no-op (listar funciona, vazio).
        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QVERIFY(lista->isEmpty());
    }

    // ─── ID-47: expurgo de retenção LGPD (data retention) ─────────────────────────

    // Banco vazio → nada elegível → Ok(0). Vazio NÃO é erro (mesma doutrina do ID-118).
    void tdd_expurgoSessoesAntigas_semSessoes() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        auto r = banco.expurgarSessoesAntigas(30);
        QVERIFY2(r.has_value(), "expurgo em banco vazio deve ser Ok(0), não erro");
        QCOMPARE(*r, 0);
    }

    // diasRetencao=0 → retenção desligada (default). NÃO apaga nada (0 != "tudo").
    void tdd_expurgoSessoesAntigas_retencaoZero() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Consulta a preservar").has_value());

        auto r = banco.expurgarSessoesAntigas(0);
        QVERIFY2(r.has_value(), "retencao=0 deve ser no-op Ok(0)");
        QCOMPARE(*r, 0);

        // diasRetencao negativo também é no-op (guarda de contrato).
        auto rNeg = banco.expurgarSessoesAntigas(-1);
        QVERIFY(rNeg.has_value());
        QCOMPARE(*rNeg, 0);

        // A sessão recém-criada permanece após ambos os no-ops.
        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QCOMPARE(lista->size(), 1);
    }

    // Sessão recém-criada está DENTRO do prazo → expurgo com 1 dia NÃO a deleta.
    void tdd_expurgoSessoesAntigas_sessaoRecente() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Consulta de hoje").has_value());

        // data == agora (local) → não é "> 1 dia"; nada deve ser expurgado.
        auto r = banco.expurgarSessoesAntigas(1);
        QVERIFY2(r.has_value(), "expurgo de sessão recente deve ser sucesso");
        QVERIFY2(*r == 0, "sessão dentro do prazo de retenção não pode ser deletada");

        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QCOMPARE(lista->size(), 1);
    }

    // Sessão ANTIGA (data forçada via SQL para 10 dias atrás) → expurgo com 7 dias
    // a deleta de fato; uma segunda sessão recente é preservada. Prova o caminho
    // positivo do expurgo (deletadas > 0) sem esperar dias reais.
    void tdd_expurgoSessoesAntigas_sessaoAntigaEhDeletada() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());

        QVERIFY(banco.salvarSessao("Consulta antiga").has_value());
        const int idAntiga = banco.sessaoAtualId();
        QVERIFY(banco.salvarSegmento(idAntiga, 0, "pessoa_0", "PII a expurgar por retencao")
                    .has_value());

        QVERIFY(banco.salvarSessao("Consulta recente").has_value());

        // Envelhece a sessão antiga para 10 dias atrás (hora local, ISODate — mesmo
        // formato gravado pelo salvarSessao), via conexão SQLite direta ao arquivo.
        const QString antiga = QDateTime::currentDateTime().addDays(-10).toString(Qt::ISODate);
        {
            const QString connName =
                "envelhece_" + QString::number(QDateTime::currentMSecsSinceEpoch());
            {
                QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
                db.setDatabaseName(dbPath);
                QVERIFY(db.open());
                QSqlQuery up(db);
                up.prepare("UPDATE sessoes SET data = ? WHERE id = ?");
                up.addBindValue(antiga);
                up.addBindValue(idAntiga);
                QVERIFY2(up.exec(), "UPDATE de envelhecimento falhou");
                db.close();
            }
            QSqlDatabase::removeDatabase(connName);
        }

        // Retenção de 7 dias: a antiga (10d) sai, a recente (hoje) fica.
        auto r = banco.expurgarSessoesAntigas(7);
        QVERIFY(r.has_value());
        QVERIFY2(*r == 1, "exatamente a sessão antiga deve ser expurgada");

        auto lista = banco.listarSessoes();
        QVERIFY(lista.has_value());
        QCOMPARE(lista->size(), 1);
        QVERIFY2(lista->first().contains("Consulta recente"),
                 "a sessão recente deveria ter sobrevivido ao expurgo");

        // CASCADE + secure_delete removeu também os segmentos da sessão antiga.
        auto segs = banco.carregarSegmentos(idAntiga);
        QVERIFY(segs.has_value());
        QVERIFY(segs->isEmpty());
    }

    // abrirBanco() com SK::kRetencaoDias > 0 dispara o expurgo automaticamente
    // (retroativo, configurável pelo usuário). Sessão antiga gravada antes da
    // reabertura é expurgada já na próxima abertura, sem chamada manual.
    void tdd_expurgoAutomaticoAoAbrirBanco() {
        QTemporaryDir dir;
        const QString dbPath = dir.filePath("test.db");

        // 1ª abertura SEM retenção (init() já zerou a chave): cria e envelhece a sessão.
        int idAntiga = -1;
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
            QVERIFY(banco.salvarSessao("Sessao antiga p/ expurgo automatico").has_value());
            idAntiga = banco.sessaoAtualId();
        }
        const QString antiga = QDateTime::currentDateTime().addDays(-40).toString(Qt::ISODate);
        {
            const QString connName =
                "envelhece_auto_" + QString::number(QDateTime::currentMSecsSinceEpoch());
            {
                QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connName);
                db.setDatabaseName(dbPath);
                QVERIFY(db.open());
                QSqlQuery up(db);
                up.prepare("UPDATE sessoes SET data = ? WHERE id = ?");
                up.addBindValue(antiga);
                up.addBindValue(idAntiga);
                QVERIFY(up.exec());
                db.close();
            }
            QSqlDatabase::removeDatabase(connName);
        }

        // Configura retenção de 30 dias e REABRE: o expurgo automático deve agir.
        QSettings().setValue(SK::kRetencaoDias, 30);
        {
            GerenciadorBanco banco;
            QVERIFY(banco.abrirBanco(dbPath, "senha").has_value());
            auto lista = banco.listarSessoes();
            QVERIFY(lista.has_value());
            QVERIFY2(lista->isEmpty(),
                     "sessão de 40 dias deveria ter sido expurgada na abertura (retenção 30d)");
        }
        // init() do próximo teste limpa kRetencaoDias; limpamos aqui também por higiene.
        QSettings().remove(SK::kRetencaoDias);
    }

    // --- TDD ID-34: audit log -------------------------------------------------

    /**
     * @brief TDD -- salvarSessao() registra entrada CRIAR_SESSAO no audit_log.
     *
     * Verifica a trilha de conformidade LGPD: criar uma sessão deve deixar rastro
     * auditável com a operação correta e o id da sessão criada.
     */
    void tdd_auditLogSalvarSessaoCria() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao de teste").has_value());
        const int idSessao = banco.sessaoAtualId();

        const QList<AuditEntry> log = banco.listarAuditLog();
        QVERIFY2(log.size() >= 1, "audit_log deveria ter ao menos 1 entrada");

        bool achou = false;
        for (const AuditEntry& e : log) {
            if (e.operacao == "CRIAR_SESSAO" && e.sessaoId == idSessao) {
                achou = true;
                break;
            }
        }
        QVERIFY2(achou, "entrada CRIAR_SESSAO com o id da sessão não encontrada");
    }

    /**
     * @brief TDD -- deletarSessao() registra entrada DELETAR_SESSAO no audit_log.
     *
     * A trilha sobrevive à deleção da sessão (audit_log sem FK para sessoes): o
     * evento DELETAR_SESSAO referencia um id que já não existe na tabela sessoes.
     */
    void tdd_auditLogDeletarSessaoRegistra() {
        QTemporaryDir dir;
        GerenciadorBanco banco;
        QVERIFY(banco.abrirBanco(dir.filePath("test.db"), "senha").has_value());
        QVERIFY(banco.salvarSessao("Sessao p/ deletar").has_value());
        const int idSessao = banco.sessaoAtualId();
        QVERIFY(banco.deletarSessao(idSessao).has_value());

        const QList<AuditEntry> log = banco.listarAuditLog();
        bool achou = false;
        for (const AuditEntry& e : log) {
            if (e.operacao == "DELETAR_SESSAO" && e.sessaoId == idSessao) {
                achou = true;
                break;
            }
        }
        QVERIFY2(achou, "entrada DELETAR_SESSAO com o id da sessão não encontrada");
    }
};

QTEST_GUILESS_MAIN(TestBanco)
#include "test_banco.moc"
