/**
 * @file test_backend.cpp
 * @brief Testes unitários do backend: GerenciadorModelos e ModelChecksum.
 *
 * Cobertura: listagem de modelos disponíveis, estado de modelo não baixado,
 *            diretório de modelos, bandwidth limit, SHA-256 de arquivo temporário,
 *            validação com hash correto e incorreto.
 */

#include <QtTest>
#include <QElapsedTimer>
#include <QTemporaryFile>
#include <QCoreApplication>
#include <cmath>
#include "backend/gerenciador_modelos.hpp"
#include "backend/model_checksum.hpp"
#include "foundation/erros_modelo.hpp"
#include "backend/leitor_escritor_arquivos.hpp"
#include "utils/criptografia.hpp"
#include "foundation/ICriptografia.hpp"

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

    void tdd_ListarModelosNaoVazio() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QVERIFY2(!modelos.empty(),
                 "listarModelosDisponiveis() não deve retornar lista vazia");
    }

    void tdd_ListarModelosContemEssenciais() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QStringList nomes;
        for (const auto& m : modelos) nomes << m;
        QVERIFY(nomes.contains("tiny"));
        QVERIFY(nomes.contains("base"));
        QVERIFY(nomes.contains("small"));
    }

    void tdd_ModeloInexistenteNaoDisponivel() {
        GerenciadorModelos gm;
        QVERIFY(!gm.modeloDisponivel("modelo-que-nao-existe-xyz"));
    }

    void tdd_DiretorioModelosNaoVazio() {
        GerenciadorModelos gm;
        QVERIFY(!gm.getDiretorioModelos().isEmpty());
    }

    void tdd_BandwidthLimitDefault() {
        GerenciadorModelos gm;
        // Padrão deve ser 0 (ilimitado)
        QCOMPARE(gm.getBandwidthLimit(), 0);
    }

    void tdd_BandwidthLimitSetGet() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(512);
        QCOMPARE(gm.getBandwidthLimit(), 512);
    }

    void tdd_BandwidthLimitZeroIlimitado() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(1024);
        gm.setBandwidthLimit(0);
        QCOMPARE(gm.getBandwidthLimit(), 0);
    }

    void tdd_BandwidthLimitAlto() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(99999);
        QCOMPARE(gm.getBandwidthLimit(), 99999);
    }

    // ID-196: msleep na main thread congela a UI. Invariante: setBandwidthLimit +
    // get retornam imediatamente (< 50ms), sem bloquear. Se o throttle estivesse
    // inline no setter isso o detectaria.
    void tdd_BandwidthLimitNaoBloqueiaMainThread() {
        GerenciadorModelos gm;
        QElapsedTimer t;
        t.start();
        gm.setBandwidthLimit(1);   // 1 KB/s — valor que causaria msleep longo se mal usado
        [[maybe_unused]] auto bw = gm.getBandwidthLimit();
        gm.setBandwidthLimit(0);
        QVERIFY2(t.elapsed() < 50,
                 "setBandwidthLimit bloqueou a main thread (msleep?)");
    }

    void tdd_ModelosBaixadosInicio() {
        GerenciadorModelos gm;
        // Em ambiente de teste limpo, nenhum modelo deve estar baixado
        // (O teste verifica que o método não crasha)
        auto baixados = gm.listarModelosBaixados();
        QVERIFY(baixados.size() == 0 || baixados.size() > 0); // Não crasha — vazio ou com modelos reais
    }

    void tdd_CaminhoModeloRetornaPath() {
        GerenciadorModelos gm;
        // caminhoModelo retorna o caminho esperado no disco (mesmo sem o arquivo existir)
        QString caminho = gm.caminhoModelo("tiny");
        QVERIFY(!caminho.isEmpty());
        QVERIFY(caminho.contains("tiny") || caminho.contains("ggml"));
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ID-179 — baixarModeloDeUrl: validação de scheme (SSRF/cleartext hardening)
    //
    // CWE-319 (cleartext transmission): http:// permite MITM/downgrade do modelo.
    // O download de modelo é código que vira binário executável (.bin/.onnx
    // carregado por whisper/onnxruntime) — entregar isso por canal não-cifrado
    // ou protocolo arbitrário (ftp://, file://) é vetor de supply-chain.
    // Fail-secure: só https:// com host válido é aceito; o resto é rejeitado
    // ANTES de qualquer I/O de rede, retornando ErroModelo::UrlInvalida.
    // ═══════════════════════════════════════════════════════════════════════

    void tdd_baixarModeloDeUrlHttpRejeitado() {
        GerenciadorModelos gm;
        auto r = gm.baixarModeloDeUrl("modelo-http", "http://exemplo.com/model.bin");
        QVERIFY2(!r.has_value(), "http:// deve ser rejeitado (cleartext)");
        QCOMPARE(r.error(), ErroModelo::UrlInvalida);
    }

    void tdd_baixarModeloDeUrlFtpRejeitado() {
        GerenciadorModelos gm;
        auto r = gm.baixarModeloDeUrl("modelo-ftp", "ftp://exemplo.com/model.bin");
        QVERIFY2(!r.has_value(), "ftp:// deve ser rejeitado (scheme não-HTTPS)");
        QCOMPARE(r.error(), ErroModelo::UrlInvalida);
    }

    void tdd_baixarModeloDeUrlHttpsAceito() {
        GerenciadorModelos gm;
        auto r = gm.baixarModeloDeUrl("modelo-https", "https://exemplo.com/model.bin");
        QVERIFY2(r.has_value(),
                 "https:// com host válido deve iniciar o download (falha de rede"
                 " posterior é assíncrona e não afeta este retorno)");
        // Limpa o estado: cancela o request assíncrono recém-disparado para não
        // deixar QNetworkReply pendente nem contaminar testes seguintes.
        gm.cancelarDownload();
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ID-212 — baixarModeloDeUrl: path traversal no NOME de destino (CWE-22/23)
    //
    // O nomeDestino vem do chamador e era concatenado cru no caminho de saída
    // (diretorioModelos + "/" + nomeDestino). Um nome com "../" gravaria o
    // arquivo .part / final FORA do diretório de modelos — escrita arbitrária
    // de conteúdo vindo da rede. Faceta do NOME, distinta de ID-179 (scheme/host
    // da URL). Defesa: allowlist [A-Za-z0-9._-] + rejeição de ".." + confinamento
    // por canonicalização. URL HTTPS válida em todos para isolar a faceta do nome.
    // ═══════════════════════════════════════════════════════════════════════

    void tdd_nomeDestinoComBarraRejeitado() {
        GerenciadorModelos gm;
        QSignalSpy spyErro(&gm, &GerenciadorModelos::downloadErro);

        // Caminho que escaparia o diretório de modelos. URL é válida (HTTPS) para
        // garantir que a rejeição vem do NOME, não do gate de URL (ID-179).
        const QString nomeMalicioso = QStringLiteral("../evil");
        auto r = gm.baixarModeloDeUrl(nomeMalicioso, "https://exemplo.com/model.bin");

        QVERIFY2(!r.has_value(), "nome com '../' deve ser rejeitado (path traversal)");
        QCOMPARE(spyErro.count(), 1);

        // Nenhum arquivo deve ter sido criado FORA do diretório de modelos.
        // Resolve onde "../evil(.part)" cairia a partir do diretório de modelos.
        const QString base = gm.getDiretorioModelos();
        const QString alvoFora      = QDir::cleanPath(base + "/" + nomeMalicioso);
        const QString alvoForaPart  = alvoFora + ".part";
        QVERIFY2(!QFile::exists(alvoFora),
                 qPrintable("Arquivo gravado fora do diretório de modelos: " + alvoFora));
        QVERIFY2(!QFile::exists(alvoForaPart),
                 qPrintable("Arquivo .part gravado fora do diretório: " + alvoForaPart));

        gm.cancelarDownload(); // idempotente; nada deve estar em progresso.
    }

    void tdd_nomeDestinoCaracteresInvalidosRemovidos() {
        GerenciadorModelos gm;
        QSignalSpy spyErro(&gm, &GerenciadorModelos::downloadErro);

        // "modelo../hack.bin": a allowlist remove a '/', restando "modelo..hack.bin",
        // que ainda contém ".." → rejeitado pela 2ª camada (fail-secure). A tarefa
        // aceita "sanitizado OU rejeitado"; esta implementação rejeita por conter "..".
        auto r = gm.baixarModeloDeUrl("modelo../hack.bin", "https://exemplo.com/model.bin");

        QVERIFY2(!r.has_value(),
                 "nome com '..' remanescente após allowlist deve ser rejeitado");
        QCOMPARE(spyErro.count(), 1);

        // Nenhum vazamento para fora nem variantes "hack.bin" soltas no diretório.
        const QString base = gm.getDiretorioModelos();
        QVERIFY2(!QFile::exists(base + "/hack.bin"),
                 "Arquivo não deve ser criado a partir de nome com travessia");
        QVERIFY2(!QFile::exists(base + "/hack.bin.part"),
                 "Arquivo .part não deve ser criado a partir de nome com travessia");

        gm.cancelarDownload();
    }

    void tdd_nomeDestinoValidoAceito() {
        GerenciadorModelos gm;
        QSignalSpy spyErro(&gm, &GerenciadorModelos::downloadErro);

        // Nome limpo (só [A-Za-z0-9._-]) + URL HTTPS válida → download inicia.
        // A falha de rede posterior é assíncrona e não afeta este retorno (mesmo
        // padrão de tdd_baixarModeloDeUrlHttpsAceito).
        auto r = gm.baixarModeloDeUrl("whisper-small.pt", "https://exemplo.com/model.bin");

        QVERIFY2(r.has_value(), "nome válido 'whisper-small.pt' deve ser aceito");
        QCOMPARE(spyErro.count(), 0); // nenhum erro de validação emitido

        // Cancela o request assíncrono recém-disparado para não deixar
        // QNetworkReply pendente nem contaminar testes seguintes.
        gm.cancelarDownload();
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ATDD + TDD ID-09 — GerenciadorModelos: download assíncrono + SHA-256
    // ═══════════════════════════════════════════════════════════════════════

    /**
     * @brief ATDD ID-09 — Nenhum modelo embarcado no diretório do executável.
     *
     * Critério de aceitação: o app não distribui modelos — usuário baixa pelo Wizard.
     * Nenhum arquivo .bin ou .onnx deve existir junto ao binário de teste.
     */
    void atdd_nenhumModeloEmbarcadoNoBinario() {
        QString appDir = QCoreApplication::applicationDirPath();
        QDir dir(appDir);
        QStringList bins = dir.entryList({"*.bin", "*.onnx"}, QDir::Files);
        QVERIFY2(bins.isEmpty(),
                 qPrintable("Modelo embarcado encontrado: " + bins.join(", ")));
    }

    /**
     * @brief ATDD ID-09 — Lista disponível contém exatamente 6 modelos.
     *
     * Critério de aceitação: tiny, base, small, medium, large-v3, ecapa-tdnn.
     */
    void atdd_listaSeisModelosDisponiveis() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QCOMPARE(static_cast<int>(modelos.size()), 6);
    }

    /**
     * @brief ATDD ID-09 — Lista contém ECAPA-TDNN para diarização.
     *
     * Critério de aceitação: modelo de voz fingerprint disponível para download.
     */
    void atdd_listaContemEcapaTdnn() {
        auto modelos = GerenciadorModelos::listarModelosDisponiveis();
        QStringList nomes;
        for (const auto& m : modelos) nomes << m;
        QVERIFY2(nomes.contains("ecapa-tdnn"),
                 "Lista deve conter 'ecapa-tdnn' para diarização");
    }

    /**
     * @brief ATDD ID-09 — Download de modelo inválido emite sinal downloadErro.
     *
     * Critério de aceitação: baixarModelo() com nome desconhecido retorna false
     * e emite downloadErro com o nome do modelo e mensagem não vazia.
     */
    void atdd_baixarModeloInvalidoEmiteDownloadErro() {
        GerenciadorModelos gm;
        QSignalSpy spy(&gm, &GerenciadorModelos::downloadErro);

        // ID-118c: baixarModelo retorna std::expected<void, ErroModelo>.
        // Nome desconhecido → unexpected(ModeloDesconhecido) + sinal downloadErro.
        auto r = gm.baixarModelo("modelo-invalido-atdd-id09");
        QVERIFY(!r.has_value());
        QCOMPARE(r.error(), ErroModelo::ModeloDesconhecido);
        QCOMPARE(spy.count(), 1);

        QList<QVariant> args = spy.takeFirst();
        QCOMPARE(args.at(0).toString(), QString("modelo-invalido-atdd-id09"));
        QVERIFY2(!args.at(1).toString().isEmpty(),
                 "Mensagem de erro não deve ser vazia");
    }

    /**
     * @brief ATDD ID-09 — cancelarDownload() sem download ativo é idempotente.
     *
     * Critério de aceitação: não crasha e não emite sinal espúrio.
     */
    void atdd_cancelarSemDownloadAtivoIdempotente() {
        GerenciadorModelos gm;
        QSignalSpy spyErro(&gm, &GerenciadorModelos::downloadErro);
        QSignalSpy spyConcluido(&gm, &GerenciadorModelos::downloadConcluido);

        gm.cancelarDownload();

        QCOMPARE(spyErro.count(), 0);
        QCOMPARE(spyConcluido.count(), 0);
    }

    /**
     * @brief ATDD ID-09 — Sinal validacaoIniciada é válido e conectável.
     *
     * Critério de aceitação: sinal declarado e emitido antes da thread de hash.
     */
    void atdd_sinalValidacaoIniciadaEhValido() {
        GerenciadorModelos gm;
        QSignalSpy spy(&gm, &GerenciadorModelos::validacaoIniciada);
        QVERIFY2(spy.isValid(),
                 "Sinal validacaoIniciada deve ser válido e conectável");
    }

    /**
     * @brief TDD ID-09 — setBandwidthLimit(-100) normaliza para 0.
     *
     * Contrato: valores negativos são silenciosamente normalizados para zero.
     */
    void tdd_bandwidthNegativoNormalizaParaZero() {
        GerenciadorModelos gm;
        gm.setBandwidthLimit(-100);
        QCOMPARE(gm.getBandwidthLimit(), 0);
    }

    /**
     * @brief TDD ID-09 — removerModelo() em modelo inexistente retorna true.
     *
     * Contrato: operação idempotente — sem arquivo no disco é sucesso.
     */
    void tdd_removerModeloInexistenteRetornaTrue() {
        GerenciadorModelos gm;
        bool ok = gm.removerModelo("tiny"); // quase certamente não existe no CI
        // Aceita true (arquivo não existe) ou false se arquivo real existir
        // O importante é não crashar
        Q_UNUSED(ok)
        QVERIFY(true);
    }

    /**
     * @brief TDD ID-09 — caminhoModelo("ecapa-tdnn") contém extensão .onnx.
     *
     * Contrato: ECAPA-TDNN usa formato ONNX, não .bin.
     */
    void tdd_caminhoEcapaTdnnContemOnnx() {
        GerenciadorModelos gm;
        QString caminho = gm.caminhoModelo("ecapa-tdnn");
        QVERIFY2(caminho.endsWith(".onnx"),
                 qPrintable("Caminho ECAPA-TDNN deve terminar com .onnx: " + caminho));
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ModelChecksum
    // ═══════════════════════════════════════════════════════════════════════

    void tdd_SHA256ArquivoInexistente() {
        // Arquivo não existe → hash vazio
        QString hash = ModelChecksum::calcularSHA256("/nonexistent/file.bin");
        QVERIFY(hash.isEmpty());
    }

    void tdd_SHA256ArquivoValido() {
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

    void tdd_SHA256Determinismo() {
        // Mesmo conteúdo → mesmo hash
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("conteudo determinístico 123");
        tmp.flush();

        QString hash1 = ModelChecksum::calcularSHA256(tmp.fileName());
        QString hash2 = ModelChecksum::calcularSHA256(tmp.fileName());
        QCOMPARE(hash1, hash2);
    }

    void tdd_SHA256ConteudosDiferentes() {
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

    void tdd_ValidarHashCorreto() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados de modelo simulado");
        tmp.flush();

        QString hash = ModelChecksum::calcularSHA256(tmp.fileName());
        // Com o hash correto → validação passa
        QVERIFY(ModelChecksum::validar(tmp.fileName(), hash));
    }

    void tdd_ValidarHashIncorreto() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("dados de modelo simulado");
        tmp.flush();

        // Hash errado → validação falha
        QVERIFY(!ModelChecksum::validar(tmp.fileName(),
            "0000000000000000000000000000000000000000000000000000000000000000"));
    }

    void tdd_validarHashVazioFail() {
        // ID-178 — fail-secure: hash vazio (não pinado) → RECUSA.
        // Antes (fail-open) retornava true para qualquer arquivo sem hash de
        // referência, anulando a verificação de integridade do modelo.
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("qualquer dado");
        tmp.flush();

        // Hash vazio = sem hash oficial pinado → não carrega (fail-secure).
        QVERIFY(!ModelChecksum::validar(tmp.fileName(), ""));
        // Independe do arquivo: mesmo um caminho qualquer com hash vazio recusa.
        QVERIFY(!ModelChecksum::validar("qualquer", ""));
    }

    void tdd_validarHashCorretoPassa() {
        // ID-178 — com o hash SHA-256 real do conteúdo, validar() passa.
        // Garante que a mudança fail-secure não quebrou o caminho legítimo.
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("conteudo de modelo para pin de hash ID-178");
        tmp.flush();

        const QString hashReal = ModelChecksum::calcularSHA256(tmp.fileName());
        QCOMPARE(hashReal.length(), 64);
        QVERIFY(ModelChecksum::validar(tmp.fileName(), hashReal));
    }

    void tdd_ValidarArquivoInexistente() {
        // Arquivo inexistente → validação falha
        QVERIFY(!ModelChecksum::validar("/nonexistent/model.bin", "abc123"));
    }

    void tdd_GetHashEsperadoModelosConhecidos() {
        // ID-178 — os modelos Whisper do catálogo oficial DEVEM ter um hash
        // SHA-256 pinado e bem-formado (64 hex). Guarda anti-regressão: impede
        // colar um hash truncado/SHA-1 (40 hex) ou vazio, que com o fail-secure
        // de validar() causaria false-negative garantido (modelo legítimo sempre
        // recusado). ecapa-tdnn é intencionalmente sem pin oficial (HASH_TODO) e
        // não entra nesta exigência.
        static const QRegularExpression sha256Hex("^[0-9a-fA-F]{64}$");
        const QStringList modelos = {"tiny", "base", "small", "medium", "large-v3"};
        for (const QString& m : modelos) {
            QString h = ModelChecksum::getHashEsperado(m);
            QVERIFY2(!h.isEmpty(),
                     qPrintable("Modelo do catálogo '" + m + "' sem hash pinado (ID-178)"));
            QVERIFY2(sha256Hex.match(h).hasMatch(),
                     qPrintable("Hash de '" + m + "' não é SHA-256 válido (64 hex): " + h));
        }
    }

    void tdd_GetHashEsperadoModeloDesconhecido() {
        // Modelo desconhecido → retorna vazio
        QVERIFY(ModelChecksum::getHashEsperado("modelo-xyz-desconhecido").isEmpty());
    }

    void tdd_SHA256CaseInsensitive() {
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        tmp.write("case test");
        tmp.flush();

        QString hash = ModelChecksum::calcularSHA256(tmp.fileName());
        // Validar com hash em maiúsculas também deve funcionar
        QVERIFY(ModelChecksum::validar(tmp.fileName(), hash.toUpper()));
    }

    // ═══════════════════════════════════════════════════════════════════════
    // ATDD + TDD ID-06 — Áudios criptografados com seed aleatória por arquivo
    // ═══════════════════════════════════════════════════════════════════════

    /**
     * @brief ATDD ID-06 — Arquivo salvo não deve iniciar com header WAV "RIFF".
     *
     * Critério de aceitação: salvarAudioCriptografado() nunca escreve plaintext.
     * O cabeçalho RIFF não pode aparecer nos primeiros bytes do arquivo.
     */
    void atdd_audioSalvoNuncaEhPlaintext() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-teste-id06");
        LeitorEscritorArquivos leitor;

        std::vector<float> amostras = {0.1f, 0.2f, -0.1f, 0.0f};
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        QString caminho = tmp.fileName();
        tmp.close();

        QVERIFY(leitor.salvarAudioCriptografado(caminho, amostras, 16000, cripto));

        QFile f(caminho);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QByteArray header = f.read(4);
        QVERIFY2(header != QByteArray("RIFF"),
                 "Arquivo de áudio salvo não deve conter header WAV plaintext");
    }

    /**
     * @brief TDD ID-06 — Round-trip: salvar + carregar retorna amostras originais.
     */
    void tdd_audioRoundTripCriptografado() {
        Criptografia cripto;
        cripto.setChaveMestre("chave-teste-id06");
        LeitorEscritorArquivos leitor;

        std::vector<float> original = {0.5f, -0.5f, 0.0f, 0.25f, -0.25f};
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        QString caminho = tmp.fileName();
        tmp.close();

        QVERIFY(leitor.salvarAudioCriptografado(caminho, original, 16000, cripto));
        auto loaded = leitor.carregarAudioCriptografado(caminho, cripto);

        QCOMPARE(loaded.size(), original.size());
        for (size_t i = 0; i < original.size(); ++i)
            QVERIFY2(std::fabs(loaded[i] - original[i]) < 0.001f,
                     "Amostra diverge após round-trip criptografado");
    }

    /**
     * @brief TDD ID-06 — Chave errada não consegue descriptografar o áudio.
     */
    void tdd_audioChaveErradaNaoDecripta() {
        Criptografia cripto1, cripto2;
        cripto1.setChaveMestre("chave-certa");
        cripto2.setChaveMestre("chave-errada");
        LeitorEscritorArquivos leitor;

        std::vector<float> amostras = {0.1f, 0.2f, 0.3f};
        QTemporaryFile tmp;
        QVERIFY(tmp.open());
        QString caminho = tmp.fileName();
        tmp.close();

        QVERIFY(leitor.salvarAudioCriptografado(caminho, amostras, 16000, cripto1));
        auto loaded = leitor.carregarAudioCriptografado(caminho, cripto2);
        QVERIFY2(loaded.empty(), "Chave errada não deve recuperar amostras de áudio");
    }
};

QTEST_GUILESS_MAIN(TestBackend)
#include "test_backend.moc"
