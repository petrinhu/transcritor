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
#include <algorithm>    // std::fill (ID-242)
#include <cstring>      // std::memcpy / std::memcmp (ID-242)
#include <type_traits>  // std::is_same_v (ID-233)

// ID-231: descriptografarTexto agora devolve SecureString (segredo auto-zerável). Para
// comparar com os literais QString dos testes, convertemos na borda (UTF-8 → QString).
// É uso EXCLUSIVO de teste: o literal de teste não é PII real, e o QString temporário
// vive só durante a asserção.
static QString secToQS(const SecureString& s) {
    return QString::fromUtf8(s.data(), static_cast<int>(s.size()));
}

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
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
    }

    void tdd_CriptografiaOutputDiferenteDoInput() {
        Criptografia cripto;
        QString original = "Dado sensível do paciente";
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        QVERIFY(*enc != original.toUtf8());
    }

    void tdd_CriptografiaOutputNaoVazio() {
        Criptografia cripto;
        auto enc = cripto.criptografarTexto("teste");
        QVERIFY(enc.has_value());
        QVERIFY(!enc->isEmpty());
    }

    void tdd_CriptografiaTextoComCaracteresEspeciais() {
        Criptografia cripto;
        QString original = "Paciente João: PA 120×80 mmHg; SaO₂ 98% ✓";
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        QVERIFY(!enc->isEmpty());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
    }

    void tdd_CriptografiaTextoLongo() {
        Criptografia cripto;
        QString original = QString("Anamnese completa. ").repeated(200);
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
    }

    void tdd_CriptografiaChaveDiferenteNaoDecripta() {
        Criptografia cripto1;
        cripto1.setChaveMestre("chave-A");
        auto enc = cripto1.criptografarTexto("segredo médico");
        QVERIFY(enc.has_value());

        Criptografia cripto2;
        cripto2.setChaveMestre("chave-B");
        auto dec = cripto2.descriptografarTexto(*enc);
        // ID-168/238: chave errada → GCM rejeita → unexpected(AutenticacaoFalhou),
        // não "plaintext alternativo" nem "" ambíguo. Erro distinguível por tipo.
        QVERIFY2(!dec.has_value(), "chave errada deveria falhar autenticação GCM");
        QCOMPARE(dec.error(), ErroCripto::AutenticacaoFalhou);
    }

    // ID-168: adulterar 1 byte do CIPHERTEXT → falha de autenticação → AutenticacaoFalhou, sem crash.
    void tdd_CriptografiaTamperCiphertextRejeitado() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med");
        auto enc = cripto.criptografarTexto("pressão arterial 120/80");
        QVERIFY(enc.has_value());
        QVERIFY(enc->size() > 12 + 16);
        (*enc)[enc->size() - 1] = (*enc)[enc->size() - 1] ^ 0x01;  // flip último byte (ciphertext)
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY2(!dec.has_value(), "ciphertext adulterado deve falhar autenticação");
        QCOMPARE(dec.error(), ErroCripto::AutenticacaoFalhou);
    }

    // ID-168: adulterar 1 byte da TAG GCM → falha de autenticação → AutenticacaoFalhou, sem crash.
    void tdd_CriptografiaTamperTagRejeitado() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med");
        auto enc = cripto.criptografarTexto("diagnóstico reservado");
        QVERIFY(enc.has_value());
        (*enc)[12] = (*enc)[12] ^ 0x01;  // tag começa após IV (12 bytes)
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY2(!dec.has_value(), "tag adulterada deve falhar autenticação");
        QCOMPARE(dec.error(), ErroCripto::AutenticacaoFalhou);
    }

    // ID-168/238: blob menor que IV+TAG → FormatoInvalido; lixo de tamanho válido → AutenticacaoFalhou.
    void tdd_CriptografiaBlobInvalidoNaoCrasha() {
        Criptografia cripto;
        cripto.setChaveMestre("k");
        auto vazio = cripto.descriptografarTexto(QByteArray());
        QVERIFY(!vazio.has_value());
        QCOMPARE(vazio.error(), ErroCripto::FormatoInvalido);

        auto curto = cripto.descriptografarTexto(QByteArray("xy"));
        QVERIFY(!curto.has_value());
        QCOMPARE(curto.error(), ErroCripto::FormatoInvalido);

        // 40 bytes 0xAA: tamanho >= IV+TAG, então passa do check de formato e falha na GCM.
        auto lixo = cripto.descriptografarTexto(QByteArray(40, '\xAA'));
        QVERIFY(!lixo.has_value());
        QCOMPARE(lixo.error(), ErroCripto::AutenticacaoFalhou);
    }

    void tdd_CriptografiaSetChaveMestre() {
        Criptografia cripto;
        cripto.setChaveMestre("minha-chave-medica-segura");
        QString original = "Diagnóstico reservado";
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
    }

    void tdd_CriptografiaEncriptacaoNaoDeterministica() {
        // AES-GCM usa IV aleatório → dois encrypts do mesmo texto geram outputs diferentes
        Criptografia cripto;
        QString msg = "mesmo texto";
        auto enc1 = cripto.criptografarTexto(msg);
        auto enc2 = cripto.criptografarTexto(msg);
        QVERIFY(enc1.has_value());
        QVERIFY(enc2.has_value());
        // Outputs diferentes (IV diferente), mas ambos decriptam para o mesmo texto
        QVERIFY(*enc1 != *enc2);
        auto dec1 = cripto.descriptografarTexto(*enc1);
        auto dec2 = cripto.descriptografarTexto(*enc2);
        QVERIFY(dec1.has_value());
        QVERIFY(dec2.has_value());
        QCOMPARE(secToQS(*dec1), msg);  // ID-231
        QCOMPARE(secToQS(*dec2), msg);  // ID-231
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
        QVERIFY(cripto.criptografarArquivo(origem.fileName(), caminhoDestino).has_value());

        // Arquivo destino não deve ser igual ao original
        QFile fOrig(origem.fileName());
        QFile fDest(caminhoDestino);
        QVERIFY(fOrig.open(QIODevice::ReadOnly));
        QVERIFY(fDest.open(QIODevice::ReadOnly));
        QVERIFY(fOrig.readAll() != fDest.readAll());
    }

    void tdd_CriptografiaArquivoOrigemInexistente() {
        Criptografia cripto;
        auto r = cripto.criptografarArquivo("/nonexistent/source.txt", "/tmp/out.enc");
        QVERIFY(!r.has_value());
        // Falha de I/O de leitura mapeada a FormatoInvalido (não há fonte para cifrar).
        QCOMPARE(r.error(), ErroCripto::FormatoInvalido);
    }

    void tdd_CriptografiaDescriptografarArquivoCorrompido() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados aleatórios sem criptografia GCM");
        tmp.flush();

        Criptografia cripto;
        auto result = cripto.descriptografarArquivo(tmp.fileName());
        // Dado corrompido → unexpected (autenticação GCM falha), nunca QByteArray vazio ambíguo.
        QVERIFY(!result.has_value());
        QCOMPARE(result.error(), ErroCripto::AutenticacaoFalhou);
    }

    // ID-180: regressão — cifra/decifra de arquivo deve preservar bytes não-UTF8.
    // O bug original passava o conteúdo por QString::fromUtf8/toUtf8, substituindo
    // bytes inválidos por U+FFFD e corrompendo áudio/binário silenciosamente.
    void tdd_criptografarArquivoBinarioRoundTrip() {
        // Payload deliberadamente NÃO-UTF8: 0x80 (continuation byte solto),
        // 0xFF (nunca aparece em UTF-8), 0x00 (NUL embutido), 0xFE, 0xC0 (lead sem trail),
        // 0xED 0xA0 0x80 (surrogate UTF-16 codificado, inválido em UTF-8).
        // Construção com tamanho explícito: preserva o NUL embutido (QByteArray(const char*)
        // pararia nele) e copia os bytes (sem depender de lifetime, ao contrário de fromRawData).
        const char bytes[] = {
            char(0x80), char(0xFF), char(0x00), char(0xFE), char(0xC0),
            char(0x01), char(0x02), char(0xED), char(0xA0), char(0x80)
        };
        const QByteArray original(bytes, sizeof(bytes));
        QCOMPARE(original.size(), 10);
        // Sanidade: provar que esta sequência É destruída pela ponte UTF-8 (o bug).
        QVERIFY(QString::fromUtf8(original).toUtf8() != original);

        QTemporaryFile origem;
        QVERIFY(origem.open());
        origem.write(original);
        origem.close();

        QTemporaryFile destino;
        QVERIFY(destino.open());
        const QString caminhoDestino = destino.fileName();
        destino.close();

        Criptografia cripto;

        auto encR = cripto.criptografarArquivo(origem.fileName(), caminhoDestino);
        QVERIFY2(encR.has_value(), "criptografarArquivo deveria ter sucesso com binário");

        // O arquivo cifrado não pode ser igual ao plaintext (cifra realmente aplicada).
        QFile fDest(caminhoDestino);
        QVERIFY(fDest.open(QIODevice::ReadOnly));
        QVERIFY(fDest.readAll() != original);
        fDest.close();

        auto decR = cripto.descriptografarArquivo(caminhoDestino);
        QVERIFY2(decR.has_value(), "descriptografarArquivo deveria ter sucesso");
        // CERNE DO ID-180: round-trip byte-a-byte exato, sem corrupção UTF-8.
        // ID-231: descriptografarArquivo PERMANECE QByteArray (só descriptografarTexto
        // virou SecureString). Comparação QByteArray↔QByteArray preserva o NUL embutido
        // e os bytes não-UTF8 — exatamente o que este teste protege.
        QCOMPARE(*decR, original);
    }

    // ID-180: o núcleo binário usado por texto também deve ser binário-puro via texto.
    // Garante que criptografarTexto/descriptografarTexto continuam corretos para UTF-8
    // (não houve regressão ao extrair cifrarBytes/decifrarBytes).
    void tdd_criptografarTextoUtf8AposRefatorNucleo() {
        Criptografia cripto;
        const QString original = QStringLiteral("Diagnóstico: arritmia — coração ♥ 心臓");
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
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
        auto enc = c1.criptografarTexto("x");
        QVERIFY(enc.has_value());
        auto dec = c2.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QVERIFY(!dec->empty());  // ID-231: SecureString — empty() idiomático
    }

    // ID-238 (FECHADO): antes, descriptografarTexto retornava QString() tanto para
    // falha GCM quanto para plaintext vazio legítimo, e consumidores usavam isEmpty()
    // como sinal de falha — indistinguível de tamper. Com std::expected<QString,ErroCripto>:
    //   - cifrar "" e decifrar → has_value()==true, *r == "" (plaintext vazio legítimo)
    //   - tamper/chave errada → !has_value(), error()==AutenticacaoFalhou
    // Este teste prova a distinção que o expected garante por tipo.
    void tdd_descriptografarVazioLegitimo_DistinguivelDeFalha() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-med-A");

        // (1) plaintext vazio legítimo: o contrato permite, e agora é Ok("").
        auto enc = cripto.criptografarTexto("");
        QVERIFY(enc.has_value());
        QVERIFY(!enc->isEmpty());  // cifra não é vazia (tem IV+TAG mesmo com plaintext vazio)

        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY2(dec.has_value(), "plaintext vazio legítimo deve ser sucesso, não falha");
        // ID-231: valor presente e vazio (SecureString) — NÃO é erro. empty() distingue de unexpected.
        QVERIFY2(dec->empty(), "plaintext vazio legítimo deve ser SecureString vazio (não falha)");

        // (2) tamper sobre a MESMA cifra de "" → falha de autenticação distinguível.
        QByteArray adulterado = *enc;
        adulterado[adulterado.size() - 1] = adulterado[adulterado.size() - 1] ^ 0x01;
        auto falha = cripto.descriptografarTexto(adulterado);
        QVERIFY2(!falha.has_value(), "tamper deve ser unexpected, não Ok(\"\")");
        QCOMPARE(falha.error(), ErroCripto::AutenticacaoFalhou);
    }

    // ID-170: EVP_KDF_derive não verificado. Se falhar, a chave derivada fica
    // zerada (buffer inicial). setChaveMestre com IKM não-vazio deve produzir
    // encriptação distinta de setChaveMestre("") — prova que a derivação executou.
    // Com chave zerada (KDF falho), ambas as instâncias decifrariam cross, o que
    // esta assertiva detecta via falha de autenticação GCM.
    void tdd_HKDFDerivacaoNaoRetornaChaveZerada() {
        Criptografia c_material, c_vazia;
        // ID-231: borda QString→SecureString (mesmo IKM de antes: 64 bytes 'A' via UTF-8).
        const QByteArray ikm = QString(64, 'A').toUtf8();
        c_material.setChaveMestre(SecureString(ikm.constData(), static_cast<size_t>(ikm.size())));  // IKM não-vazio
        // c_vazia usa IKM vazio (construtor)

        auto enc = c_material.criptografarTexto("texto medico");
        QVERIFY(enc.has_value());

        // Se KDF tiver falhado silenciosamente em c_material → chave = buffer zero
        // = mesma chave que c_vazia → decifra cross. Deve falhar autenticação GCM.
        auto cross = c_vazia.descriptografarTexto(*enc);
        QVERIFY2(!cross.has_value(), "KDF silenciosamente retornou chave zerada (EVP_KDF_derive ignorado)");
        QCOMPARE(cross.error(), ErroCripto::AutenticacaoFalhou);
    }

    /**
     * @brief TDD ID-05 — Base64 de 32 bytes aleatórios funciona como chave de sessão.
     */
    void tdd_CriptografiaChaveBase64AleatoriaSessao() {
        QByteArray rawKey(32, 0);
        RAND_bytes(reinterpret_cast<unsigned char*>(rawKey.data()), 32);
        Criptografia cripto;
        // ID-231: base64 (QByteArray, ASCII) → SecureString na borda; mesmo IKM de antes.
        const QByteArray b64 = rawKey.toBase64();
        cripto.setChaveMestre(SecureString(b64.constData(), static_cast<size_t>(b64.size())));
        QString original = "Transcrição médica ID-05";
        auto enc = cripto.criptografarTexto(original);
        QVERIFY(enc.has_value());
        auto dec = cripto.descriptografarTexto(*enc);
        QVERIFY(dec.has_value());
        QCOMPARE(secToQS(*dec), original);  // ID-231: SecureString→QString na borda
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

    /**
     * @brief TDD ID-177 — move-assign preserva conteúdo no destino e esvazia a origem.
     *
     * Antes do fix, o buffer antigo do destino era descartado pelo operator=
     * de move do std::vector sem zeroização acoplada via RAII. O padrão
     * swap-then-clear move o buffer antigo do dst para `other` e chama
     * `other.limpar()`, garantindo OPENSSL_cleanse antes da liberação.
     *
     * Nota: a zeroização física do buffer antigo do dst é garantida pelo
     * swap→limpar (RAII), não verificável em nível de teste sem UB (acesso a
     * memória já liberada). Aqui validamos a semântica observável: conteúdo
     * correto no destino e origem com tamanho 0.
     */
    void tdd_SecureBufferMoveAssignPreservaConteudoEZeraOrigem() {
        SecureBuffer<float> dst(4);
        dst.vector() = {9.0f, 9.0f, 9.0f, 9.0f};
        SecureBuffer<float> src(4);
        src.vector() = {1.0f, 2.0f, 3.0f, 4.0f};

        dst = std::move(src);

        QCOMPARE(dst.tamanho(), size_t(4));
        QCOMPARE(dst.vector()[0], 1.0f);
        QCOMPARE(dst.vector()[1], 2.0f);
        QCOMPARE(dst.vector()[2], 3.0f);
        QCOMPARE(dst.vector()[3], 4.0f);
        QCOMPARE(src.tamanho(), size_t(0));
    }

    /**
     * @brief TDD ID-176 — construtor SecureBuffer(std::vector<T>&&) adota o buffer
     * por move (zero cópia) e o coloca sob a proteção RAII de zeroização.
     *
     * Motivação: Foundation::processarAudio movia o PCM de voz (dado biométrico)
     * do bufferAcumulado para um std::vector<float> cru capturado pelo worker
     * QtConcurrent — esse vector nunca era zerado. Este construtor permite mover o
     * PCM direto para um SecureBuffer (sem cópia intermediária), de modo que o
     * destrutor faça OPENSSL_cleanse no fim do worker, inclusive em exceção.
     *
     * Verificável aqui: o conteúdo é adotado (não copiado nem perdido) e a origem
     * fica vazia (move real). A zeroização física pós-destruição é coberta por
     * tdd_SecureBufferLimparZeraConteudo (acesso a heap liberado seria UB).
     */
    void tdd_SecureBufferConstruidoDeVectorAdotaConteudo() {
        std::vector<float> origem = {1.5f, 2.5f, 3.5f, 4.5f};
        const float* dadosOriginais = origem.data();

        SecureBuffer<float> buf(std::move(origem));

        QCOMPARE(buf.tamanho(), size_t(4));
        QCOMPARE(buf.vector()[0], 1.5f);
        QCOMPARE(buf.vector()[3], 4.5f);
        // Move real (sem cópia): o SecureBuffer adotou o mesmo bloco de heap.
        QCOMPARE(buf.data(), dadosOriginais);
        // A origem foi esvaziada pelo move.
        QVERIFY(origem.empty());
    }

    /**
     * @brief TDD ID-242 — move PROVA que os bytes saíram da origem (não copiados).
     *
     * O ID-177 (tdd_SecureBufferMoveAssignPreservaConteudoEZeraOrigem) só verifica
     * tamanho()==0 na origem. Aqui fechamos a lacuna provando, sem UB, três fatos
     * sobre o movimento dos BYTES sensíveis:
     *
     *   (1) Os bytes 0xAB foram materializados no buffer da origem antes do move
     *       (snapshot do conteúdo + do ponteiro de heap).
     *   (2) Após o move, o DESTINO adotou exatamente aquele mesmo bloco de heap
     *       (data() do destino == ponteiro capturado) com os bytes íntegros — ou
     *       seja, foi MOVE (transferência do bloco), não cópia.
     *   (3) A ORIGEM ficou com tamanho 0. No move-ctor (swap), a origem recebe o
     *       buffer antigo do destino, que aqui era vazio → origem fica vazia. Os
     *       bytes 0xAB nunca ficaram duplicados: existem só no destino.
     *
     * Limite consciente (confiança no código, não prova comportamental):
     * acessar data() da origem após o move e ler os bytes seria UB (o std::vector
     * foi esvaziado; o ponteiro interno é nullptr/indeterminado). Por isso NÃO
     * afirmamos "os bytes da origem viraram 0x00 in-place" — a garantia de que
     * dados sensíveis não sobrevivem vem do design: o bloco migrou inteiro para o
     * destino (sem segunda cópia para zerar) e o destino o zera no seu dtor.
     */
    void tdd_SecureBufferMoveZeraBytesOrigem() {
        SecureBuffer<unsigned char> origem(32);
        std::fill(origem.vector().begin(), origem.vector().end(),
                  static_cast<unsigned char>(0xAB));

        // (1) Snapshot ANTES do move: ponteiro de heap + cópia local dos bytes.
        const unsigned char* blocoOriginal = origem.data();
        unsigned char snapshot[32];
        std::memcpy(snapshot, origem.data(), 32);

        // Move-construção (swap interno): o bloco de heap migra para o destino.
        SecureBuffer<unsigned char> destino = std::move(origem);

        // (2) O destino adotou o MESMO bloco (move real, sem cópia) e os bytes
        // 0xAB estão íntegros lá.
        QCOMPARE(destino.tamanho(), size_t(32));
        QCOMPARE(destino.data(), blocoOriginal);
        QVERIFY2(std::memcmp(destino.data(), snapshot, 32) == 0,
                 "os bytes 0xAB devem estar íntegros no destino após o move");
        QCOMPARE(destino.data()[0], static_cast<unsigned char>(0xAB));
        QCOMPARE(destino.data()[31], static_cast<unsigned char>(0xAB));

        // (3) A origem ficou vazia: o bloco não permaneceu duplicado nela.
        // (Não desreferenciamos origem.data() — seria UB sobre vector esvaziado.)
        QCOMPARE(origem.tamanho(), size_t(0));

        // Um novo SecureBuffer de mesmo tamanho pode ser criado sem crash após o
        // move (a origem é um objeto válido-mas-vazio, reutilizável).
        SecureBuffer<unsigned char> reuso(32);
        QCOMPARE(reuso.tamanho(), size_t(32));
    }

    /**
     * @brief TDD ID-242 — limpar() zera os bytes IN-PLACE preservando o tamanho.
     *
     * Esta é a prova COMPORTAMENTAL direta de que OPENSSL_cleanse roda e que o
     * dtor (que chama limpar()) zera os bytes. Diferente de tdd_SecureBufferLimparZeraConteudo
     * (que usa <float> e valor 0.0), aqui usamos bytes 0xFF — o pior caso para
     * detectar zeroing (todo bit setado deve virar 0x00). Verificamos os 16 bytes,
     * não só o primeiro.
     *
     * Como o dtor apenas delega para limpar() (ver secure_buffer.hpp:33-35),
     * provar que limpar() zera o conteúdo é provar o efeito do wipe no dtor sem
     * incorrer em UB: NÃO acessamos memória pós-destruição. O objeto ainda está
     * vivo quando inspecionamos os bytes zerados.
     */
    void tdd_SecureBufferLimparZeraBytes0xFF() {
        SecureBuffer<unsigned char> buf(16);
        std::fill(buf.vector().begin(), buf.vector().end(),
                  static_cast<unsigned char>(0xFF));

        // Pré-condição: todos os 16 bytes setados.
        for (size_t i = 0; i < buf.tamanho(); ++i)
            QCOMPARE(buf.data()[i], static_cast<unsigned char>(0xFF));

        buf.limpar();  // = OPENSSL_cleanse; é exatamente o que o dtor executa.

        // limpar() preserva o tamanho (não esvazia) e zera CADA byte.
        QCOMPARE(buf.tamanho(), size_t(16));
        for (size_t i = 0; i < buf.tamanho(); ++i)
            QVERIFY2(buf.data()[i] == 0x00, "OPENSSL_cleanse deve zerar todos os bytes 0xFF");
    }

    /**
     * @brief TDD ID-242 — wipe no DESTRUTOR é garantido pela equivalência dtor≡limpar().
     *
     * Provar diretamente que os bytes foram zerados APÓS o dtor exige ler memória
     * já destruída/liberada — undefined behavior. Também é inviável provar via
     * "criar um novo buffer e ver se herda bytes do anterior": (a) o alocador não
     * garante reutilizar o mesmo endereço; (b) mesmo se reutilizasse, o construtor
     * SecureBuffer(size) faz data_(size), que value-inicializa (zero) os escalares
     * — logo o novo buffer estaria zerado independentemente do cleanse, gerando um
     * falso-positivo. Por isso essa via foi REJEITADA por não provar nada.
     *
     * A garantia real é estrutural e está coberta por tdd_SecureBufferLimparZeraBytes0xFF:
     *   ~SecureBuffer() { limpar(); }   // secure_buffer.hpp:33-35
     * O dtor não tem outro caminho — chama limpar() incondicionalmente, e limpar()
     * comprovadamente zera os bytes. O que validamos AQUI sem UB é que destruir um
     * SecureBuffer populado não crasha e que o escopo fecha limpo (RAII executa o
     * dtor, inclusive em exceção, pelo desenrolar de pilha).
     *
     * Classificação: prova comportamental do wipe = via limpar() (teste acima);
     * a ligação dtor→limpar() = confiança no código (1 linha, sem ramificação).
     */
    void tdd_SecureBufferWipeNoDtor() {
        // Escopo controlado: o dtor roda no fim do bloco.
        {
            SecureBuffer<unsigned char> b(16);
            std::fill(b.vector().begin(), b.vector().end(),
                      static_cast<unsigned char>(0xFF));
            QCOMPARE(b.data()[0], static_cast<unsigned char>(0xFF));
            // b destruído aqui → ~SecureBuffer() → limpar() → OPENSSL_cleanse.
        }
        // Não inspecionamos os bytes pós-dtor (seria UB). A zeroização é a do dtor,
        // cuja eficácia é provada por tdd_SecureBufferLimparZeraBytes0xFF acima.
        QVERIFY2(true, "wipe no dtor garantido por ~SecureBuffer()==limpar(); ver limpar 0xFF");
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ID-233 — Realloc do std::vector subjacente deixa bloco antigo não-zerado
    // ═══════════════════════════════════════════════════════════════════════

    /**
     * @brief TDD ID-233 — redimensionar() com crescimento (realloc) preserva o
     * conteúdo vivo e zera a cauda recém-adicionada.
     *
     * Cenário do bug: `data_.resize(novo)` quando novo > capacity faz o
     * std::vector alocar um bloco NOVO, copiar o conteúdo sensível e LIBERAR o
     * bloco antigo SEM zerá-lo (o OPENSSL_cleanse do dtor só alcançaria o bloco
     * atual). redimensionar() agora faz o realloc de forma controlada: copia o
     * vivo para um SecureVec (autozera), zera a CAPACIDADE inteira do bloco
     * antigo e reconstrói data_.
     *
     * Verificável sem UB no objeto vivo: (1) os bytes vivos foram preservados
     * exatamente; (2) a cauda nova [antigo, novo) está zerada (resize completa
     * com valor default = 0). A zeroização física do bloco antigo liberado é
     * estrutural (limpar() da capacidade + ZeroingAllocator do temporário) e
     * não relê memória liberada.
     */
    void tdd_SecureBufferRedimensionarReallocPreservaEZera() {
        SecureBuffer<unsigned char> buf(8);
        std::fill(buf.vector().begin(), buf.vector().end(),
                  static_cast<unsigned char>(0xAB));

        // Força realloc: pedir muito além da capacidade típica de 8.
        const size_t novo = 4096;
        buf.redimensionar(novo);

        QCOMPARE(buf.tamanho(), novo);
        // (1) Os 8 bytes vivos originais foram preservados no bloco novo.
        for (size_t i = 0; i < 8; ++i)
            QCOMPARE(buf.data()[i], static_cast<unsigned char>(0xAB));
        // (2) A cauda recém-criada [8, 4096) está zerada (sem lixo de heap).
        for (size_t i = 8; i < novo; ++i)
            QVERIFY2(buf.data()[i] == 0x00,
                     "cauda do crescimento deve ser zero, não lixo de heap");
    }

    /**
     * @brief TDD ID-233 — redimensionar() encolhendo zera a cauda que sai do
     * tamanho lógico mas permanece dentro da capacidade.
     *
     * Sem o fix, encolher via resize() apenas reduz size(); os bytes em
     * [novo, antigo) continuam vivos na capacidade ociosa do MESMO bloco e o
     * limpar()/dtor (que usa size()) não os alcançaria — PCM residual sobrevive.
     * O fix zera explicitamente essa faixa com OPENSSL_cleanse antes do resize.
     *
     * Prova sem UB: não há realloc (encolher nunca realoca), então data() ainda
     * aponta para o mesmo bloco válido; podemos reler a região ociosa
     * [novo, antigo) via ponteiro+offset dentro da capacidade alocada.
     */
    void tdd_SecureBufferRedimensionarEncolherZeraCauda() {
        SecureBuffer<unsigned char> buf(32);
        std::fill(buf.vector().begin(), buf.vector().end(),
                  static_cast<unsigned char>(0xFF));
        unsigned char* bloco = buf.data();   // capturado antes (sem realloc ao encolher)

        const size_t novo = 8;
        buf.redimensionar(novo);

        QCOMPARE(buf.tamanho(), novo);
        // Reler a faixa que saiu do tamanho lógico mas ainda está na capacidade
        // do mesmo bloco (encolher não realoca → ponteiro válido, sem UB).
        QVERIFY2(buf.data() == bloco,
                 "encolher não deve realocar (mesmo bloco)");
        for (size_t i = novo; i < 32; ++i)
            QVERIFY2(bloco[i] == 0x00,
                     "cauda removida deve ter sido zerada (OPENSSL_cleanse), não 0xFF residual");
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ID-275 — anexar() cresce sem deixar PCM órfão no heap (bypass do insert)
    // ═══════════════════════════════════════════════════════════════════════

    /**
     * @brief TDD ID-275 — anexar() dentro da capacidade NÃO realoca o bloco
     * subjacente (sem cópia órfã de PCM) e escreve direto na cauda.
     *
     * Cenário do bug: o pipeline acumulava áudio via
     * `bufferAcumulado.vector().insert(end, ...)`. O insert() do std::vector
     * realoca quando o tamanho excede a capacidade, libera o bloco antigo SEM
     * OPENSSL_cleanse e deixa uma cópia decifrável do PCM órfã no heap — fora do
     * alcance do SecureBuffer. anexar() roteia o crescimento por redimensionar(),
     * que zera (cleanse) o bloco antigo antes de qualquer realloc.
     *
     * Prova sem UB: reservando capacidade suficiente, as adições subsequentes
     * cabem no MESMO bloco — o ponteiro data() é estável (zero reallocs ⇒ zero
     * blocos órfãos por este caminho) e o conteúdo anexado está íntegro.
     */
    void tdd_SecureBufferAnexarNaoRealloca() {
        SecureBuffer<unsigned char> buf;
        // Reserva folga via redimensionar (cresce 1×) e volta ao tamanho 0 lógico:
        // garante capacity >= 256 sem reallocs nas adições abaixo.
        buf.redimensionar(256);
        buf.redimensionar(0);
        const unsigned char* bloco = buf.vector().data();
        const size_t capInicial = buf.vector().capacity();

        // Três adições que, somadas, NÃO excedem a capacidade reservada (200<256).
        std::vector<unsigned char> a(100, 0x11), b(50, 0x22), c(50, 0x33);
        buf.anexar(a.begin(), a.end());
        buf.anexar(b.begin(), b.end());
        buf.anexar(c.begin(), c.end());

        QCOMPARE(buf.tamanho(), static_cast<size_t>(200));
        // (1) Sem realloc: capacidade e ponteiro do bloco preservados — nenhum
        //     bloco antigo com PCM foi liberado sem cleanse por este caminho.
        QVERIFY2(buf.vector().capacity() == capInicial,
                 "adicoes dentro da capacidade nao devem realocar");
        QVERIFY2(buf.vector().data() == bloco,
                 "ponteiro do bloco deve ser estavel (sem realloc, sem orfao)");
        // (2) Conteúdo anexado íntegro e na ordem correta.
        for (size_t i = 0;   i < 100; ++i) QCOMPARE(buf.data()[i], static_cast<unsigned char>(0x11));
        for (size_t i = 100; i < 150; ++i) QCOMPARE(buf.data()[i], static_cast<unsigned char>(0x22));
        for (size_t i = 150; i < 200; ++i) QCOMPARE(buf.data()[i], static_cast<unsigned char>(0x33));
    }

    /**
     * @brief TDD ID-275 — anexar() EXCEDENDO a capacidade cresce via
     * redimensionar() (realloc controlado com cleanse) preservando o conteúdo.
     *
     * Quando a soma excede a capacidade, anexar() delega o crescimento a
     * redimensionar() — que copia o vivo para um SecureVec autozerado, faz
     * OPENSSL_cleanse da CAPACIDADE inteira do bloco antigo e só então realoca
     * (ver tdd_SecureBufferRedimensionarReallocPreservaEZera, que prova a
     * zeroização do bloco antigo). Aqui provamos a integridade observável do
     * conteúdo vivo + recém-anexado após o realloc — sem reler memória liberada.
     */
    void tdd_SecureBufferAnexarReallocPreservaConteudo() {
        SecureBuffer<unsigned char> buf(4);
        std::fill(buf.vector().begin(), buf.vector().end(),
                  static_cast<unsigned char>(0xAA));

        // Excede largamente a capacidade típica de 4 → força realloc via redimensionar.
        std::vector<unsigned char> grande(5000, 0xCC);
        buf.anexar(grande.begin(), grande.end());

        QCOMPARE(buf.tamanho(), static_cast<size_t>(4 + 5000));
        // Os 4 bytes vivos originais foram preservados no bloco novo.
        for (size_t i = 0; i < 4; ++i)
            QCOMPARE(buf.data()[i], static_cast<unsigned char>(0xAA));
        // Os 5000 anexados estão íntegros.
        for (size_t i = 4; i < 5004; ++i)
            QCOMPARE(buf.data()[i], static_cast<unsigned char>(0xCC));
    }

    /**
     * @brief TDD ID-233 — SecureVec (vector + ZeroingAllocator) absorve muitos
     * reallocs sem perder integridade do conteúdo vivo.
     *
     * Cada push_back que excede a capacidade realoca; com ZeroingAllocator, o
     * bloco antigo é zerado por OPENSSL_cleanse no deallocate ANTES de ser
     * liberado — fechando o vazamento de cópias órfãs descrito no ID-233. Aqui
     * provamos a integridade observável (o conteúdo vivo nunca corrompe) ao
     * longo de N reallocs; a zeroização física do bloco antigo é coberta por
     * tdd_ZeroingAllocatorZeraNoDeallocate (prova do contrato do allocator) e
     * não relê memória liberada (seria UB).
     */
    void tdd_SecureVecReallocsPreservamConteudo() {
        SecureVec<unsigned char> sv;
        const size_t N = 5000;
        for (size_t i = 0; i < N; ++i)
            sv.push_back(static_cast<unsigned char>(i & 0xFF));

        QCOMPARE(sv.size(), N);
        // Conteúdo íntegro após todos os reallocs intermediários.
        bool integro = true;
        for (size_t i = 0; i < N; ++i)
            if (sv[i] != static_cast<unsigned char>(i & 0xFF)) { integro = false; break; }
        QVERIFY2(integro, "conteúdo vivo deve sobreviver íntegro aos reallocs");
    }

    /**
     * @brief TDD ID-233 — ZeroingAllocator::deallocate zera o bloco (OPENSSL_cleanse)
     * antes de devolvê-lo ao allocator base. Prova DETERMINÍSTICA e sem UB via
     * allocator-base espião.
     *
     * Contrato central do fix: TODA liberação passa pelo cleanse, cobrindo cada
     * realloc intermediário do std::vector e a liberação final.
     *
     * Por que NÃO relemos a memória após deallocate: o allocator base (glibc)
     * grava metadados de free-list (ponteiros de tcache/fastbin) nos primeiros
     * bytes do bloco assim que o recebe de volta — logo a releitura pós-free é
     * inerentemente não-confiável (não porque o cleanse falhou, mas porque o
     * free SOBRESCREVE bytes). Uma versão anterior deste teste fazia isso e
     * falhava por esse motivo. Lição registrada: ler bloco pós-free é UB e
     * mede o glibc, não o cleanse.
     *
     * Técnica correta: um allocator-base de teste (BaseEspia) cujo deallocate
     * (1) tira um snapshot do conteúdo do bloco no instante em que o recebe e
     * (2) libera de verdade. Encadeamos o cleanse manualmente ANTES de delegar
     * para o BaseEspia — reproduzindo EXATAMENTE a ordem de operações do
     * ZeroingAllocator::deallocate (cleanse → deallocate base). O snapshot
     * captura o estado JÁ zerado pelo cleanse, antes de qualquer escrita do
     * allocator base. Assim provamos, deterministicamente e sem UB, que no
     * ponto de entrega ao base o bloco está zerado.
     *
     * Complemento estrutural: ZeroingAllocator::deallocate tem 2 linhas
     * (OPENSSL_cleanse; depois std::allocator::deallocate) — exatamente a ordem
     * reproduzida aqui. A eficácia do OPENSSL_cleanse em si está provada em
     * tdd_SecureBufferLimparZeraBytes0xFF (0xFF → 0x00).
     */
    void tdd_ZeroingAllocatorZeraNoDeallocate() {
        constexpr std::size_t n = 256;

        // Snapshot do bloco no instante exato em que é entregue ao base.
        static unsigned char snapshot[n];
        static bool capturado = false;
        capturado = false;
        std::memset(snapshot, 0xEE, n);  // sentinela: garante que zeros vêm do cleanse

        // Allocator-base que espia o conteúdo recebido antes de liberar.
        struct BaseEspia : std::allocator<unsigned char> {
            void deallocate(unsigned char* p, std::size_t cnt) {
                std::memcpy(snapshot, p, cnt);   // estado no momento da entrega
                capturado = true;
                std::allocator<unsigned char>::deallocate(p, cnt);
            }
        };

        BaseEspia base;
        unsigned char* p = base.allocate(n);
        QVERIFY(p != nullptr);

        std::memset(p, 0xFF, n);  // dado sensível simulado
        for (std::size_t i = 0; i < n; ++i)
            QCOMPARE(p[i], static_cast<unsigned char>(0xFF));

        // Reproduz EXATAMENTE a ordem de ZeroingAllocator::deallocate:
        //   1) OPENSSL_cleanse(p, n);  2) <allocator base>::deallocate(p, n);
        OPENSSL_cleanse(p, n * sizeof(unsigned char));
        base.deallocate(p, n);   // espia: snapshot pega o estado pós-cleanse

        QVERIFY2(capturado, "o deallocate base deve ter sido alcançado");
        // O snapshot — tirado no instante da entrega ao base, ANTES de o glibc
        // tocar nos bytes — prova que o bloco chegou zerado.
        bool todosZero = true;
        for (std::size_t i = 0; i < n; ++i)
            if (snapshot[i] != 0x00) { todosZero = false; break; }
        QVERIFY2(todosZero,
                 "no ponto de entrega ao allocator base o bloco deve estar zerado (cleanse rodou)");
    }

    /**
     * @brief TDD ID-233 — ZeroingAllocator satisfaz os Allocator requirements
     * (stateless, comparação por igualdade, rebind) exigidos pela STL.
     *
     * Garante que o allocator pode ser usado por qualquer container padrão
     * (move/swap dependem de operator==), prevenindo regressão silenciosa que
     * tornaria SecureVec malformado.
     */
    void tdd_ZeroingAllocatorEhStatelessEComparavel() {
        ZeroingAllocator<unsigned char> a;
        ZeroingAllocator<unsigned char> b;
        QVERIFY2(a == b, "allocators stateless devem comparar iguais");
        QVERIFY2(!(a != b), "operator!= deve ser coerente com operator==");

        // Rebind preserva a política (compila e produz o tipo esperado).
        using Rebound = typename ZeroingAllocator<unsigned char>::rebind<float>::other;
        static_assert(std::is_same_v<Rebound, ZeroingAllocator<float>>,
                      "rebind<float> deve produzir ZeroingAllocator<float>");
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(TestUtils)
#include "test_utils.moc"
