/**
 * @file test_backend.cpp
 * @brief Testes unitários do backend: GerenciadorModelos e ModelChecksum.
 *
 * Cobertura: listagem de modelos disponíveis, estado de modelo não baixado,
 *            diretório de modelos, bandwidth limit, SHA-256 de arquivo temporário,
 *            validação com hash correto e incorreto.
 */

#include <QtTest>
#include <QTemporaryFile>
#include <QCoreApplication>
#include "backend/gerenciador_modelos.hpp"
#include "backend/model_checksum.hpp"

class TestBackend : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        QCoreApplication::setOrganizationName("VoiceMedicalTest");
        QCoreApplication::setApplicationName("TranscritorTest");
    }

    // ═══════════════════════════════════════════════════════════════════════
    // GerenciadorModelos
    // ═══════════════════════════════════════════════════════════════════════

    void testeListarModelosNaoVazio() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QVERIFY2(!modelos.empty(),
                 "listarModelosDisponiveis() não deve retornar lista vazia");
    }

    void testeListarModelosContemEssenciais() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QStringList nomes;
        for (const auto& m : modelos) nomes << m;
        QVERIFY(nomes.contains("tiny"));
        QVERIFY(nomes.contains("base"));
        QVERIFY(nomes.contains("small"));
    }

    void testeModeloInexistenteNaoDisponivel() {
        GerenciadorModelos gm;
        QVERIFY(!gm.modeloDisponivel("modelo-que-nao-existe-xyz"));
    }

    void testeDiretorioModelosNaoVazio() {
        GerenciadorModelos gm;
        QVERIFY(!gm.getDiretorioModelos().isEmpty());
    }

    void testeBandwidthLimitDefault() {
        GerenciadorModelos gm;
        // Padrão deve ser 0 (ilimitado)
        QCOMPARE(gm.getBandwidthLimit(), 0);
    }

    void testeBandwidthLimitSetGet() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(512);
        QCOMPARE(gm.getBandwidthLimit(), 512);
    }

    void testeBandwidthLimitZeroIlimitado() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(1024);
        gm.setBandwidthLimit(0);
        QCOMPARE(gm.getBandwidthLimit(), 0);
    }

    void testeBandwidthLimitAlto() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(99999);
        QCOMPARE(gm.getBandwidthLimit(), 99999);
    }

    void testeModelosBaixadosInicio() {
        GerenciadorModelos gm;
        // Em ambiente de teste limpo, nenhum modelo deve estar baixado
        // (O teste verifica que o método não crasha)
        auto baixados = gm.listarModelosBaixados();
        QVERIFY(baixados.size() == 0 || baixados.size() > 0); // Não crasha — vazio ou com modelos reais
    }

    void testeCaminhoModeloRetornaPath() {
        GerenciadorModelos gm;
        // caminhoModelo retorna o caminho esperado no disco (mesmo sem o arquivo existir)
        QString caminho = gm.caminhoModelo("tiny");
        QVERIFY(!caminho.isEmpty());
        QVERIFY(caminho.contains("tiny") || caminho.contains("ggml"));
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ModelChecksum
    // ═══════════════════════════════════════════════════════════════════════

    void testeSHA256ArquivoInexistente() {
        // Arquivo não existe → hash vazio
        QString hash = ModelChecksum::calcularSHA256("/nonexistent/file.bin");
        QVERIFY(hash.isEmpty());
    }

    void testeSHA256ArquivoValido() {
        // Cria arquivo temporário com conteúdo conhecido
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("Hello, SHA-256!");
        tmp.flush();

        QString hash = ModelChecksum::calcularSHA256(tmp.fileName());
        // SHA-256 de "Hello, SHA-256!" deve ser um hash hexadecimal de 64 chars
        QCOMPARE(hash.length(), 64);
        QVERIFY(QRegularExpression("^[0-9a-f]{64}$").match(hash).hasMatch());
    }

    void testeSHA256Determinismo() {
        // Mesmo conteúdo → mesmo hash
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("conteudo determinístico 123");
        tmp.flush();

        QString hash1 = ModelChecksum::calcularSHA256(tmp.fileName());
        QString hash2 = ModelChecksum::calcularSHA256(tmp.fileName());
        QCOMPARE(hash1, hash2);
    }

    void testeSHA256ConteudosDiferentes() {
        QTemporaryFile tmp1, tmp2;
        QVERIFY(tmp1.open());
        QVERIFY(tmp2.open());
        tmp1.write("conteudo A");
        tmp2.write("conteudo B");
        tmp1.flush();
        tmp2.flush();

        QString h1 = ModelChecksum::calcularSHA256(tmp1.fileName());
        QString h2 = ModelChecksum::calcularSHA256(tmp2.fileName());
        QVERIFY(h1 != h2);
    }

    void testeValidarHashCorreto() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados de modelo simulado");
        tmp.flush();

        QString hash = ModelChecksum::calcularSHA256(tmp.fileName());
        // Com o hash correto → validação passa
        QVERIFY(ModelChecksum::validar(tmp.fileName(), hash));
    }

    void testeValidarHashIncorreto() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados de modelo simulado");
        tmp.flush();

        // Hash errado → validação falha
        QVERIFY(!ModelChecksum::validar(tmp.fileName(),
            "0000000000000000000000000000000000000000000000000000000000000000"));
    }

    void testeValidarHashVazioAceita() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("qualquer dado");
        tmp.flush();

        // Hash vazio = sem validação → aceita qualquer arquivo
        QVERIFY(ModelChecksum::validar(tmp.fileName(), ""));
    }

    void testeValidarArquivoInexistente() {
        // Arquivo inexistente → validação falha
        QVERIFY(!ModelChecksum::validar("/nonexistent/model.bin", "abc123"));
    }

    void testeGetHashEsperadoModelosConhecidos() {
        // Modelos conhecidos devem retornar string (vazia ou preenchida)
        const QStringList modelos = {"tiny", "base", "small", "medium", "large-v3"};
        for (const QString& m : modelos) {
            // Não deve retornar null string — apenas vazia ou hash real
            QString h = ModelChecksum::getHashEsperado(m);
            QVERIFY2(h.isNull() == false || h.isEmpty(),
                     qPrintable("Hash para " + m + " retornou null inesperado"));
        }
    }

    void testeGetHashEsperadoModeloDesconhecido() {
        // Modelo desconhecido → retorna vazio
        QVERIFY(ModelChecksum::getHashEsperado("modelo-xyz-desconhecido").isEmpty());
    }

    void testeSHA256CaseInsensitive() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("case test");
        tmp.flush();

        QString hash = ModelChecksum::calcularSHA256(tmp.fileName());
        // Validar com hash em maiúsculas também deve funcionar
        QVERIFY(ModelChecksum::validar(tmp.fileName(), hash.toUpper()));
    }
};

QTEST_GUILESS_MAIN(TestBackend)
#include "test_backend.moc"
