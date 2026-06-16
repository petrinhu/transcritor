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

#include "backend/motor_sherpa_whisper.hpp"
#include "foundation/IAudioFrame.hpp"
#include <QDir>
#include <QFile>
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
#endif
    }
};

QTEST_MAIN(TestMotorSherpaWhisper)
#include "test_sherpa_whisper.moc"
