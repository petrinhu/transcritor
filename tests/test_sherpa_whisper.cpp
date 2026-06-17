/**
 * @file test_sherpa_whisper.cpp
 * @brief Testes TDD/ATDD do MotorSherpaWhisper (adapter sherpa-onnx, R1.3).
 *
 * Dois grupos:
 *  (a) CONTRATO sem modelo — passam SEMPRE (com ou sem HAS_SHERPA_ONNX, com ou sem
 *      GPU/modelo em disco): estado inicial, path inválido, transcrever sem modelo
 *      retorna nullopt sem crashar, herança da porta, toggle de dispositivo.
 *  (b) DECODE REAL — gated por HAS_SHERPA_ONNX + presença do modelo em disco. Faz
 *      QSKIP se o .onnx (~1.7 GB) não está presente (NÃO baixa). Usa os modelos do
 *      spike em /tmp/spike-sherpa/models/... se existirem.
 */

#include "backend/gerenciador_modelos.hpp" // R1.6: contrato de caminho do catálogo
#include "backend/motor_sherpa_whisper.hpp"
#include "foundation/IAudioFrame.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtConcurrent>
#include <QtTest>
#include <cmath>
#include <vector>

namespace {

// Diretórios candidatos dos modelos do spike (NÃO baixa nada; só usa se já existe).
// Aceita override por env TRANSCRITOR_SHERPA_MODEL_DIR (CI / outra máquina).
QString acharDiretorioModelo() {
    QStringList candidatos;
    const QByteArray env = qgetenv("TRANSCRITOR_SHERPA_MODEL_DIR");
    if (!env.isEmpty())
        candidatos << QString::fromLocal8Bit(env);
    candidatos << QStringLiteral("/tmp/spike-sherpa/models/sherpa-onnx-whisper-large-v3")
               << (QDir::homePath() + "/spike-sherpa/models/sherpa-onnx-whisper-large-v3");
    for (const QString& d : candidatos) {
        if (QFile::exists(d + "/large-v3-encoder.int8.onnx") &&
            QFile::exists(d + "/large-v3-decoder.int8.onnx") &&
            QFile::exists(d + "/large-v3-tokens.txt"))
            return d;
    }
    return {};
}

} // namespace

class TestMotorSherpaWhisper : public QObject {
    Q_OBJECT

private slots:

    void initTestCase() {
        // R1.6: isola o diretório de modelos do GerenciadorModelos (AppConfigLocation)
        // num sandbox temporário — os testes de catálogo não tocam o ~/.config real.
        QStandardPaths::setTestModeEnabled(true);
        QCoreApplication::setOrganizationName("voice-medical-transcriber-test");
        QCoreApplication::setApplicationName("transcritor-test-sherpa");
    }

    // ─── (a) Estado inicial / contrato ────────────────────────────────────────

    void tdd_EstadoInicial() {
        MotorSherpaWhisper motor;
        QVERIFY(!motor.modeloCarregado());
        QVERIFY(!motor.backendAtivo().isEmpty()); // identificação para tooltip
    }

    void tdd_HerdaInterface() {
        MotorSherpaWhisper motor;
        IMotorTranscricao* iface = &motor;
        QVERIFY(iface != nullptr);
        QVERIFY(!iface->modeloCarregado());
        // O toggle de dispositivo é da porta (virtual não-puro) — não deve crashar.
        iface->definirPreferenciaDispositivo(true);
        iface->definirPreferenciaDispositivo(false);
    }

    void tdd_CapacidadeCompiladaCoerenteComBuild() {
        // C4: a consulta compile-time deve refletir a flag de build.
#ifdef HAS_SHERPA_ONNX
        QVERIFY(MotorSherpaWhisper::compiladoComSherpa());
#else
        QVERIFY(!MotorSherpaWhisper::compiladoComSherpa());
#endif
    }

    // ─── carregarModelo (sem modelo válido) ───────────────────────────────────

    void tdd_CarregarModeloCaminhoVazio() {
        MotorSherpaWhisper motor;
        QVERIFY(!motor.carregarModelo(""));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloPathInexistente() {
        MotorSherpaWhisper motor;
        QVERIFY(!motor.carregarModelo("/nonexistent/sherpa-whisper-dir"));
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_CarregarModeloDiretorioSemArquivos() {
        // Diretório existe mas sem os 3 .onnx/tokens → falha limpa, sem crash.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        MotorSherpaWhisper motor;
        QVERIFY(!motor.carregarModelo(tmp.path()));
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── R1.6: contrato de layout do modelo (fonte única da verdade) ───────────
    // O wiring E2E exige que adapter, Foundation e catálogo concordem sobre ONDE
    // os 3 arquivos vivem e COMO se chamam. Essas constantes/helper são a
    // autoridade do layout — os outros pontos as importam (DRY estrito).

    void tdd_LayoutConstantesNativas() {
        // Os 3 nomes de arquivo são EXATAMENTE os do tarball sherpa-onnx (nativos),
        // não os ids soltos prefixados do catálogo. Casa com resolverArquivosModelo.
        QCOMPARE(QString::fromLatin1(MotorSherpaWhisper::kEncoderNome),
                 QStringLiteral("large-v3-encoder.int8.onnx"));
        QCOMPARE(QString::fromLatin1(MotorSherpaWhisper::kDecoderNome),
                 QStringLiteral("large-v3-decoder.int8.onnx"));
        QCOMPARE(QString::fromLatin1(MotorSherpaWhisper::kTokensNome),
                 QStringLiteral("large-v3-tokens.txt"));
        // Subdir canônico (relativo ao diretório de modelos).
        QCOMPARE(QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo),
                 QStringLiteral("sherpa-whisper-large-v3"));
    }

    void tdd_ModeloPresenteEmFalsoSemArquivos() {
        // Diretório vazio → presença = false (mesma checagem do adapter).
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        QVERIFY(!MotorSherpaWhisper::modeloPresenteEm(tmp.path()));
        // Caminho inexistente também é false (sem crash).
        QVERIFY(!MotorSherpaWhisper::modeloPresenteEm("/nonexistent/sherpa-dir"));
        QVERIFY(!MotorSherpaWhisper::modeloPresenteEm(QString()));
    }

    void tdd_ModeloPresenteEmVerdadeiroComOsTresArquivos() {
        // Cria os 3 arquivos nativos (vazios) no subdir → presença = true.
        // NÃO baixa 1.7 GB: a checagem é só de existência (QFile::exists).
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        const QString subdir =
            tmp.path() + "/" + QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo);
        QVERIFY(QDir().mkpath(subdir));
        for (const char* nome : {MotorSherpaWhisper::kEncoderNome, MotorSherpaWhisper::kDecoderNome,
                                 MotorSherpaWhisper::kTokensNome}) {
            QFile f(subdir + "/" + QString::fromLatin1(nome));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
            f.close();
        }
        QVERIFY(MotorSherpaWhisper::modeloPresenteEm(subdir));

        // Faltando UM arquivo (tokens) → false (defesa: os 3 são obrigatórios).
        QVERIFY(QFile::remove(subdir + "/" + QString::fromLatin1(MotorSherpaWhisper::kTokensNome)));
        QVERIFY(!MotorSherpaWhisper::modeloPresenteEm(subdir));
    }

    // ─── R1.6: catálogo aponta os ids sherpa para o subdir + nome NATIVO ───────
    // ANTES (gap): caminhoModelo() devolvia <dirModelos>/sherpa-whisper-large-v3-
    // encoder.int8.onnx (id solto prefixado, SOLTO no dirModelos) — nome que o
    // adapter NÃO procura. DEPOIS: <dirModelos>/sherpa-whisper-large-v3/<nativo>.

    void tdd_CatalogoApontaIdsSherpaProSubdirComNomeNativo() {
        GerenciadorModelos g;
        const QString dirModelos = g.getDiretorioModelos();
        QVERIFY(!dirModelos.isEmpty());
        const QString subdir =
            dirModelos + "/" + QString::fromLatin1(MotorSherpaWhisper::kSubdirModelo);

        QCOMPARE(g.caminhoModelo("whisper-sherpa-large-v3-encoder"),
                 subdir + "/" + QString::fromLatin1(MotorSherpaWhisper::kEncoderNome));
        QCOMPARE(g.caminhoModelo("whisper-sherpa-large-v3-decoder"),
                 subdir + "/" + QString::fromLatin1(MotorSherpaWhisper::kDecoderNome));
        QCOMPARE(g.caminhoModelo("whisper-sherpa-large-v3-tokens"),
                 subdir + "/" + QString::fromLatin1(MotorSherpaWhisper::kTokensNome));
    }

    void tdd_CatalogoNaoRegridiuParaOutrosEngines() {
        // Engine-aware: ggml (whisper.cpp) e diarização permanecem como ARQUIVOS no
        // dirModelos raiz — R1.6 NÃO pode mexer nesses caminhos.
        GerenciadorModelos g;
        const QString dir = g.getDiretorioModelos();
        QCOMPARE(g.caminhoModelo("base"), dir + "/ggml-base.bin");
        QCOMPARE(g.caminhoModelo("large-v3"), dir + "/ggml-large-v3.bin");
        QCOMPARE(g.caminhoModelo("diarizacao"), dir + "/diarizacao.onnx");
        QCOMPARE(g.caminhoModelo("pyannote-segmentation"), dir + "/pyannote-segmentation.onnx");
    }

    void tdd_CatalogoSherpaCasaComResolverArquivosDoAdapter() {
        // Costura ponta-a-ponta da LÓGICA (sem baixar): se os 3 ids do catálogo
        // forem materializados nos seus caminhoModelo(), o subdir resultante é
        // exatamente o que modeloPresenteEm()/o adapter reconhecem.
        QTemporaryDir tmp;
        QVERIFY(tmp.isValid());
        // Reaponta o GerenciadorModelos para o sandbox via AppConfigLocation? Ele
        // deriva do QStandardPaths — em test mode já é sandbox. Materializamos os
        // 3 arquivos NOS caminhos que o catálogo declara e validamos a presença.
        GerenciadorModelos g;
        const QStringList ids = {"whisper-sherpa-large-v3-encoder",
                                 "whisper-sherpa-large-v3-decoder",
                                 "whisper-sherpa-large-v3-tokens"};
        QString subdirResolvido;
        for (const QString& id : ids) {
            const QString caminho = g.caminhoModelo(id);
            const QFileInfo fi(caminho);
            subdirResolvido = fi.absolutePath();
            QVERIFY(QDir().mkpath(subdirResolvido));
            QFile f(caminho);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("x");
            f.close();
        }
        // O subdir onde o catálogo gravou os 3 é reconhecido pela checagem do adapter.
        QVERIFY(MotorSherpaWhisper::modeloPresenteEm(subdirResolvido));
        // Limpa o sandbox (não polui execuções seguintes do mesmo processo).
        QDir(subdirResolvido).removeRecursively();
    }

    // ─── transcrever sem modelo ───────────────────────────────────────────────

    void tdd_TranscreverSemModeloRetornaNullopt() {
        MotorSherpaWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras))).has_value());
    }

    void tdd_TranscreverAmostrasVaziasSemModelo() {
        MotorSherpaWhisper motor;
        QVERIFY(!motor.transcrever(IAudioFrame{}).has_value());
    }

    void tdd_DefinirPromptNaoCrasha() {
        MotorSherpaWhisper motor;
        motor.definirPromptInicial("Médico:"); // não deve crashar
        QVERIFY(!motor.modeloCarregado());
    }

    void tdd_IdiomaOmitidoNaoCrasha() {
        MotorSherpaWhisper motor;
        std::vector<float> amostras(16000, 0.0f);
        QVERIFY(!motor.transcrever(IAudioFrame(amostras)).has_value());
        QVERIFY(!motor.transcrever(IAudioFrame(std::move(amostras)), "en").has_value());
    }

    // ─── ID-345: guard de 30 s (clampAmostras30s — pura/estática) ──────────────
    // O OfflineRecognizer whisper do sherpa-onnx descarta SILENCIOSAMENTE qualquer
    // áudio > 30 s (offline-recognizer-whisper-impl.h: clampa num_frames). A perda
    // silenciosa é inaceitável em uso médico. A LÓGICA do clamp é extraída para um
    // helper PURO testável sem o modelo (Create ~6 s); transcrever() o aplica antes
    // do AcceptWaveform e LOGA um qWarning quando dispara (perda visível, não silente).

    void tdd_ClampAmostras30sNaoCortaAbaixoDoLimite() {
        // Abaixo de 30 s (480000 amostras @16k) → passa intacto.
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(0u), size_t{0});
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(16000u), size_t{16000});   // 1 s
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(448000u), size_t{448000}); // 28 s (teto)
        // Exatamente 30 s = 480000 amostras → NÃO corta (o clamp é em > 30 s, estrito).
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(480000u), size_t{480000});
    }

    void tdd_ClampAmostras30sCortaAcimaDoLimite() {
        // Acima de 30 s → clampa em exatamente 480000 (primeiros 30 s).
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(480001u), size_t{480000});
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(960000u), size_t{480000}); // 60 s → 30 s
        QCOMPARE(MotorSherpaWhisper::clampAmostras30s(1234567u), size_t{480000});
    }

    // ─── resolverIdioma (pura) ────────────────────────────────────────────────

    void tdd_ResolverIdioma() {
        QCOMPARE(MotorSherpaWhisper::resolverIdioma(""), QString("pt"));
        QCOMPARE(MotorSherpaWhisper::resolverIdioma("auto"), QString("pt"));
        QCOMPARE(MotorSherpaWhisper::resolverIdioma("AUTO"), QString("pt"));
        QCOMPARE(MotorSherpaWhisper::resolverIdioma("en"), QString("en"));
        QCOMPARE(MotorSherpaWhisper::resolverIdioma("  pt-BR "), QString("pt-BR"));
    }

    // ─── thread-safety do contrato sem modelo ─────────────────────────────────

    void tdd_CarregarModeloConcorrenteNaoCrasha() {
        MotorSherpaWhisper motor;
        bool r1 = false, r2 = false;
        QFuture<void> f = QtConcurrent::run([&]() { r1 = motor.carregarModelo(""); });
        r2 = motor.carregarModelo("");
        f.waitForFinished();
        QVERIFY(!r1);
        QVERIFY(!r2);
        QVERIFY(!motor.modeloCarregado());
    }

    // ─── (b) DECODE REAL — gated por HAS_SHERPA_ONNX + modelo em disco ─────────

    void atdd_DecodeRealNaGpu() {
#ifndef HAS_SHERPA_ONNX
        QSKIP("Compilado sem HAS_SHERPA_ONNX — decode real não aplicável.");
#else
        const QString dir = acharDiretorioModelo();
        if (dir.isEmpty())
            QSKIP("Modelo sherpa whisper-large-v3 ausente em disco (não baixar 1.7 GB). "
                  "Defina TRANSCRITOR_SHERPA_MODEL_DIR ou use /tmp/spike-sherpa/models/...");

        MotorSherpaWhisper motor;
        QVERIFY2(motor.carregarModelo(dir), "carregarModelo deveria suceder com modelo presente");
        QVERIFY(motor.modeloCarregado());

        // backendAtivo deve indicar GPU ou CPU explicitamente (detecção de fallback).
        const QString backend = motor.backendAtivo();
        qInfo() << "atdd_DecodeRealNaGpu: backendAtivo =" << backend;
        QVERIFY2(backend.contains("GPU") || backend.contains("CPU"),
                 "backendAtivo deve nomear o dispositivo efetivo (GPU/CPU)");

        // 1 s de silêncio: o pipeline NÃO deve crashar e deve devolver um resultado
        // (texto possivelmente vazio). Não asserimos conteúdo — silêncio é válido.
        std::vector<float> silencio(16000, 0.0f);
        auto r = motor.transcrever(IAudioFrame(std::move(silencio)));
        QVERIFY2(r.has_value(), "transcrever de silêncio deve retornar resultado (texto vazio ok)");

        // Tom senoidal de 0.5 s: exercita o decode com sinal real (não asserimos texto,
        // só que o caminho de inferência roda sem crashar e devolve ResultadoTranscricao).
        std::vector<float> tom(8000);
        for (size_t i = 0; i < tom.size(); ++i)
            tom[i] = 0.2f * std::sin(2.0 * M_PI * 440.0 * double(i) / 16000.0);
        auto r2 = motor.transcrever(IAudioFrame(std::move(tom)));
        QVERIFY2(r2.has_value(), "transcrever de tom deve retornar resultado sem crashar");
        qInfo() << "atdd_DecodeRealNaGpu: texto(tom) =" << r2->texto;

        // ID-345: janela > 30 s (35 s de silêncio = 560000 amostras). O guard deve
        // clampar para os primeiros 30 s (perda VISÍVEL via qWarning), NUNCA crashar,
        // e ainda devolver um ResultadoTranscricao (contrato preservado). Esperamos um
        // qWarning do guard (não falha o teste por causa dele — só registra que rodou).
        QTest::ignoreMessage(QtWarningMsg,
                             QRegularExpression(QStringLiteral("MotorSherpaWhisper.*30")));
        std::vector<float> longo(35u * 16000u, 0.0f); // 35 s > 30 s → dispara o guard
        auto r3 = motor.transcrever(IAudioFrame(std::move(longo)));
        QVERIFY2(r3.has_value(),
                 "janela > 30 s deve ser clampada e ainda retornar resultado (sem crash)");
#endif
    }
};

QTEST_MAIN(TestMotorSherpaWhisper)
#include "test_sherpa_whisper.moc"
