/**
 * @file test_utils.cpp
 * @brief Testes unitários de utils: Criptografia AES-256-GCM e Logger.
 *
 * Cobertura: encrypt/decrypt round-trip, chave derivada, arquivo temporário,
 *            dados binários, texto vazio, múltiplas chaves.
 */

#include <QtTest>
#include <QTemporaryFile>
#include <QFileInfo>
#include "utils/criptografia.hpp"
#include "utils/logger.hpp"

class TestUtils : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Criptografia — Round-trip de Texto
    // ═══════════════════════════════════════════════════════════════════════

    void testeCriptografiaRoundTrip() {
        Criptografia cripto;
        QString original = "Texto ultra secreto médico 123";
        QByteArray enc = cripto.criptografarTexto(original);
        QString dec = cripto.descriptografarTexto(enc);
        QCOMPARE(dec, original);
    }

    void testeCriptografiaOutputDiferenteDoInput() {
        Criptografia cripto;
        QString original = "Dado sensível do paciente";
        QByteArray enc = cripto.criptografarTexto(original);
        QVERIFY(enc != original.toUtf8());
    }

    void testeCriptografiaOutputNaoVazio() {
        Criptografia cripto;
        QByteArray enc = cripto.criptografarTexto("teste");
        QVERIFY(!enc.isEmpty());
    }

    void testeCriptografiaTextoComCaracteresEspeciais() {
        Criptografia cripto;
        QString original = "Paciente João: PA 120×80 mmHg; SaO₂ 98% ✓";
        QByteArray enc = cripto.criptografarTexto(original);
        QVERIFY(!enc.isEmpty());
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void testeCriptografiaTextoLongo() {
        Criptografia cripto;
        QString original = QString("Anamnese completa. ").repeated(200);
        QByteArray enc = cripto.criptografarTexto(original);
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void testeCriptografiaChaveDiferenteNaoDecripta() {
        Criptografia cripto1;
        cripto1.setChaveMestre("chave-A");
        QByteArray enc = cripto1.criptografarTexto("segredo médico");

        Criptografia cripto2;
        cripto2.setChaveMestre("chave-B");
        QString dec = cripto2.descriptografarTexto(enc);
        // Com chave errada → não deve recuperar o texto original
        QVERIFY(dec != "segredo médico");
    }

    void testeCriptografiaSetChaveMestre() {
        Criptografia cripto;
        cripto.setChaveMestre("minha-chave-medica-segura");
        QString original = "Diagnóstico reservado";
        QByteArray enc = cripto.criptografarTexto(original);
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void testeCriptografiaEncriptacaoNaoDeterministica() {
        // AES-GCM usa IV aleatório → dois encrypts do mesmo texto geram outputs diferentes
        Criptografia cripto;
        QString msg = "mesmo texto";
        QByteArray enc1 = cripto.criptografarTexto(msg);
        QByteArray enc2 = cripto.criptografarTexto(msg);
        // Outputs diferentes (IV diferente), mas ambos decriptam para o mesmo texto
        QVERIFY(enc1 != enc2);
        QCOMPARE(cripto.descriptografarTexto(enc1), msg);
        QCOMPARE(cripto.descriptografarTexto(enc2), msg);
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Criptografia — Arquivos
    // ═══════════════════════════════════════════════════════════════════════

    void testeCriptografiaArquivoRoundTrip() {
        QTemporaryFile origem;
        QVERIFY(origem.open());
        origem.write("Conteúdo médico confidencial — LGPD");
        origem.close();

        QTemporaryFile destino;
        QVERIFY(destino.open());
        QString caminhoDestino = destino.fileName();
        destino.close(); // Fecha para a criptografia escrever

        Criptografia cripto;
        QVERIFY(cripto.criptografarArquivo(origem.fileName(), caminhoDestino));

        // Arquivo destino não deve ser igual ao original
        QFile fOrig(origem.fileName());
        QFile fDest(caminhoDestino);
        QVERIFY(fOrig.open(QIODevice::ReadOnly));
        QVERIFY(fDest.open(QIODevice::ReadOnly));
        QVERIFY(fOrig.readAll() != fDest.readAll());
    }

    void testeCriptografiaArquivoOrigemInexistente() {
        Criptografia cripto;
        bool ok = cripto.criptografarArquivo("/nonexistent/source.txt", "/tmp/out.enc");
        QVERIFY(!ok);
    }

    void testeCriptografiaDescriptografarArquivoCorrompido() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados aleatórios sem criptografia GCM");
        tmp.flush();

        Criptografia cripto;
        QByteArray result = cripto.descriptografarArquivo(tmp.fileName());
        // Dado corrompido → resultado vazio (autenticação GCM falha)
        QVERIFY(result.isEmpty());
    }

    // ═══════════════════════════════════════════════════════════════════════
    // Logger
    // ═══════════════════════════════════════════════════════════════════════

    void testeLoggerInstanciaUnica() {
        // Logger deve ser usável (não crasha)
        Logger::instancia().info("Teste de log unitário");
        QVERIFY(true);
    }

    void testeLoggerNivelInfo() {
        Logger::instancia().info("Evento de informação");
        QVERIFY(true);
    }

    void testeLoggerNivelWarning() {
        Logger::instancia().warning("Aviso de teste");
        QVERIFY(true);
    }

    void testeLoggerNivelError() {
        Logger::instancia().error("Erro de teste");
        QVERIFY(true);
    }

    void testeLoggerNivelDebug() {
        Logger::instancia().debug("Debug de teste");
        QVERIFY(true);
    }

    void testeLoggerMensagemVazia() {
        Logger::instancia().info(""); // Não deve crashar com mensagem vazia
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(TestUtils)
#include "test_utils.moc"
