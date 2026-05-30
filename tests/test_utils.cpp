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
#include "middleware/secure_buffer.hpp"
#include <openssl/rand.h>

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

    void tdd_CriptografiaRoundTrip() {
        Criptografia cripto;
        QString original = "Texto ultra secreto médico 123";
        QByteArray enc = cripto.criptografarTexto(original);
        QString dec = cripto.descriptografarTexto(enc);
        QCOMPARE(dec, original);
    }

    void tdd_CriptografiaOutputDiferenteDoInput() {
        Criptografia cripto;
        QString original = "Dado sensível do paciente";
        QByteArray enc = cripto.criptografarTexto(original);
        QVERIFY(enc != original.toUtf8());
    }

    void tdd_CriptografiaOutputNaoVazio() {
        Criptografia cripto;
        QByteArray enc = cripto.criptografarTexto("teste");
        QVERIFY(!enc.isEmpty());
    }

    void tdd_CriptografiaTextoComCaracteresEspeciais() {
        Criptografia cripto;
        QString original = "Paciente João: PA 120×80 mmHg; SaO₂ 98% ✓";
        QByteArray enc = cripto.criptografarTexto(original);
        QVERIFY(!enc.isEmpty());
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void tdd_CriptografiaTextoLongo() {
        Criptografia cripto;
        QString original = QString("Anamnese completa. ").repeated(200);
        QByteArray enc = cripto.criptografarTexto(original);
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void tdd_CriptografiaChaveDiferenteNaoDecripta() {
        Criptografia cripto1;
        cripto1.setChaveMestre("chave-A");
        QByteArray enc = cripto1.criptografarTexto("segredo médico");

        Criptografia cripto2;
        cripto2.setChaveMestre("chave-B");
        QString dec = cripto2.descriptografarTexto(enc);
        // ID-168: chave errada → GCM rejeita → QString() VAZIA (fail-secure),
        // não "plaintext alternativo". Assertiva forte em vez de só `!= original`.
        QVERIFY2(dec.isEmpty(), "chave errada deveria falhar autenticação GCM (vazio)");
    }

    // ID-168: adulterar 1 byte do CIPHERTEXT → falha de autenticação → vazio, sem crash.
    void tdd_CriptografiaTamperCiphertextRejeitado() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med");
        QByteArray enc = cripto.criptografarTexto("pressão arterial 120/80");
        QVERIFY(enc.size() > 12 + 16);
        enc[enc.size() - 1] = enc[enc.size() - 1] ^ 0x01;  // flip último byte (ciphertext)
        QVERIFY2(cripto.descriptografarTexto(enc).isEmpty(),
                 "ciphertext adulterado deve falhar autenticação (vazio)");
    }

    // ID-168: adulterar 1 byte da TAG GCM → falha de autenticação → vazio, sem crash.
    void tdd_CriptografiaTamperTagRejeitado() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med");
        QByteArray enc = cripto.criptografarTexto("diagnóstico reservado");
        enc[12] = enc[12] ^ 0x01;  // tag começa após IV (12 bytes)
        QVERIFY2(cripto.descriptografarTexto(enc).isEmpty(),
                 "tag adulterada deve falhar autenticação (vazio)");
    }

    // ID-168: blob menor que IV+TAG e lixo arbitrário → vazio, sem UB/crash.
    void tdd_CriptografiaBlobInvalidoNaoCrasha() {
        Criptografia cripto;
        cripto.setChaveMestre("k");
        QVERIFY(cripto.descriptografarTexto(QByteArray()).isEmpty());
        QVERIFY(cripto.descriptografarTexto(QByteArray("xy")).isEmpty());
        QVERIFY(cripto.descriptografarTexto(QByteArray(40, '\xAA')).isEmpty());
    }

    void tdd_CriptografiaSetChaveMestre() {
        Criptografia cripto;
        cripto.setChaveMestre("minha-chave-medica-segura");
        QString original = "Diagnóstico reservado";
        QByteArray enc = cripto.criptografarTexto(original);
        QCOMPARE(cripto.descriptografarTexto(enc), original);
    }

    void tdd_CriptografiaEncriptacaoNaoDeterministica() {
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

    void tdd_CriptografiaArquivoRoundTrip() {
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

    void tdd_CriptografiaArquivoOrigemInexistente() {
        Criptografia cripto;
        bool ok = cripto.criptografarArquivo("/nonexistent/source.txt", "/tmp/out.enc");
        QVERIFY(!ok);
    }

    void tdd_CriptografiaDescriptografarArquivoCorrompido() {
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

    void tdd_LoggerInstanciaUnica() {
        // Logger deve ser usável (não crasha)
        Logger::instancia().info("Teste de log unitário");
        QVERIFY(true);
    }

    void tdd_LoggerNivelInfo() {
        Logger::instancia().info("Evento de informação");
        QVERIFY(true);
    }

    void tdd_LoggerNivelWarning() {
        Logger::instancia().warning("Aviso de teste");
        QVERIFY(true);
    }

    void tdd_LoggerNivelError() {
        Logger::instancia().error("Erro de teste");
        QVERIFY(true);
    }

    void tdd_LoggerNivelDebug() {
        Logger::instancia().debug("Debug de teste");
        QVERIFY(true);
    }

    void tdd_LoggerMensagemVazia() {
        Logger::instancia().info(""); // Não deve crashar com mensagem vazia
        QVERIFY(true);
    }

    // ═══════════════════════════════════════════════════════════════════════
    // TDD ID-05 — Criptografia sem chave hardcoded + SecureBuffer
    // ═══════════════════════════════════════════════════════════════════════

    /**
     * @brief TDD ID-05 — Construtor padrão usa SHA256("") como chave neutra.
     *
     * Dois objetos Criptografia recém-construídos compartilham a mesma chave
     * padrão (SHA256 de string vazia) e conseguem descriptografar um do outro.
     */
    void tdd_CriptografiaConstrutorPadraoUsaChaveVazia() {
        Criptografia c1, c2;
        QByteArray enc = c1.criptografarTexto("x");
        QVERIFY(!c2.descriptografarTexto(enc).isEmpty());
    }

    // ID-238: descriptografarTexto retorna QString() tanto para falha GCM quanto
    // para plaintext vazio legítimo. Consumidores usam isEmpty() como sinal de falha.
    // Prova do problema: cifrar "" e decifrar retorna "" — indistinguível de tamper.
    // Nota: fix completo requer std::optional/std::expected (ID-187, W2).
    // Por ora: documentar o invariante via teste e garantir que nenhum consumidor
    // cifra strings vazias (o que criaria a ambiguidade).
    void tdd_descriptografarVazioLegitimo_RetornaVazioIndistinguivel() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med-A");

        // Cifrar string vazia é um caso que o domínio médico não usa
        // (nenhuma DEK/texto/alias/título é vazio), mas o contrato permite.
        QByteArray enc = cripto.criptografarTexto("");
        QVERIFY(!enc.isEmpty());  // cifra não é vazia (tem IV+TAG mesmo com plaintext vazio)

        QString dec = cripto.descriptografarTexto(enc);
        // Retorna "" — indistinguível de tamper sem contexto adicional.
        // Esta assertiva documenta o comportamento atual; ID-238+187 resolverão
        // com std::optional<QString> que distingue Ok("") de Err(GCMFail).
        QCOMPARE(dec, QString(""));
    }

    // ID-170: EVP_KDF_derive não verificado. Se falhar, a chave derivada fica
    // zerada (buffer inicial). setChaveMestre com IKM não-vazio deve produzir
    // encriptação distinta de setChaveMestre("") — prova que a derivação executou.
    // Com chave zerada (KDF falho), ambas as instâncias decifrariam cross, o que
    // esta assertiva detecta via falha de autenticação GCM.
    void tdd_HKDFDerivacaoNaoRetornaChaveZerada() {
        Criptografia c_material, c_vazia;
        c_material.setChaveMestre(QString(64, 'A'));  // IKM não-vazio
        // c_vazia usa IKM vazio (construtor)

        QByteArray enc = c_material.criptografarTexto("texto medico");
        QVERIFY(!enc.isEmpty());

        // Se KDF tiver falhado silenciosamente em c_material → chave = buffer zero
        // = mesma chave que c_vazia → decifra cross. Deve falhar autenticação GCM.
        QString cross = c_vazia.descriptografarTexto(enc);
        QVERIFY2(cross.isEmpty(), "KDF silenciosamente retornou chave zerada (EVP_KDF_derive ignorado)");
    }

    /**
     * @brief TDD ID-05 — Base64 de 32 bytes aleatórios funciona como chave de sessão.
     */
    void tdd_CriptografiaChaveBase64AleatoriaSessao() {
        QByteArray rawKey(32, 0);
        RAND_bytes(reinterpret_cast<unsigned char*>(rawKey.data()), 32);
        Criptografia cripto;
        cripto.setChaveMestre(rawKey.toBase64());
        QString original = "Transcrição médica ID-05";
        QCOMPARE(cripto.descriptografarTexto(cripto.criptografarTexto(original)), original);
    }

    /**
     * @brief TDD ID-05 — SecureBuffer::limpar() zera conteúdo explicitamente.
     */
    void tdd_SecureBufferLimparZeraConteudo() {
        SecureBuffer<float> buf(4);
        buf.vector() = {1.0f, 2.0f, 3.0f, 4.0f};
        buf.limpar();
        for (size_t i = 0; i < buf.tamanho(); ++i)
            QCOMPARE(buf.data()[i], 0.0f);
    }

    /**
     * @brief TDD ID-05 — SecureBuffer move semântico funciona corretamente.
     */
    void tdd_SecureBufferMoveSemantic() {
        SecureBuffer<float> a(4);
        a.vector() = {1.0f, 2.0f, 3.0f, 4.0f};
        SecureBuffer<float> b = std::move(a);
        QCOMPARE(b.tamanho(), size_t(4));
        QCOMPARE(a.tamanho(), size_t(0));
    }
};

QTEST_GUILESS_MAIN(TestUtils)
#include "test_utils.moc"
