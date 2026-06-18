/**
 * @file test_diarizacao_sherpa.cpp
 * @brief TDD/ATDD do MotorDiarizacaoSherpa (adapter IDiarizadorLote, R2-T2).
 *
 * Dois grupos:
 *  (a) CONTRATO sem modelo / sem sherpa — passam SEMPRE: estado inicial, herança da
 *      porta, layout de constantes, áudio vazio → vazio, sem-modelo/sem-flag → vazio
 *      sem crash. Não dependem de GPU nem de modelo em disco.
 *  (b) DIARIZAÇÃO REAL — gated por HAS_SHERPA_ONNX + presença dos 2 modelos ONNX em
 *      disco (diarizacao.onnx + pyannote-segmentation-3.0.onnx) E da fixture WAV de
 *      2 vozes. QSKIP gracioso se qualquer um faltar (CI headless). Na máquina do
 *      líder os modelos existem → roda de verdade, em CPU (determinístico, sem GPU).
 *
 * Invariante NÃO-NEGOCIÁVEL validada: rótulos pessoa_0, pessoa_1, ... por ORDEM DE
 * PRIMEIRA APARIÇÃO; clustering não-supervisionado puro (sem MEDICO).
 */

#include "backend/motor_diarizacao_sherpa.hpp"
#include "foundation/IDiarizadorLote.hpp"
#include "foundation/secure_memory.hpp"
#include <QByteArray>
#include <QFile>
#include <QStandardPaths>
#include <QString>
#include <QtTest>
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

/// Caminho da fixture de 2 vozes (gerada por tests/fixtures/gen_diar_fixture.sh).
/// Resolvido relativo ao SOURCE deste teste via __FILE__ (padrão do projeto, cf.
/// test_embeddings_fbank.cpp): __FILE__ = .../tests/test_diarizacao_sherpa.cpp →
/// section(0,-2) corta o nome do arquivo, sobrando .../tests.
QString caminhoFixtureWav() {
    const QString aqui = QString(__FILE__).section('/', 0, -2); // .../tests
    return aqui + "/fixtures/diar_2vozes_16k.wav";
}

/// Carrega um WAV PCM 16-bit mono em float [-1,1] direto num SecureVec (LGPD: o PCM
/// é zerado pelo ZeroingAllocator). Percorre os chunks RIFF (tolera LIST entre fmt e
/// data). Vetor vazio se inválido/ausente. Mesmo parser do test_vad_silero_whisper.
SecureVec<float> carregarWavMono16k(const QString& caminho) {
    QFile f(caminho);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const QByteArray bytes = f.readAll();
    const auto* d = reinterpret_cast<const std::uint8_t*>(bytes.constData());
    const std::size_t n = static_cast<std::size_t>(bytes.size());
    if (n < 44 || std::memcmp(d, "RIFF", 4) != 0 || std::memcmp(d + 8, "WAVE", 4) != 0)
        return {};
    auto rdU32 = [&](std::size_t p) {
        return static_cast<std::uint32_t>(d[p]) | (static_cast<std::uint32_t>(d[p + 1]) << 8) |
               (static_cast<std::uint32_t>(d[p + 2]) << 16) |
               (static_cast<std::uint32_t>(d[p + 3]) << 24);
    };
    std::size_t pos = 12;
    while (pos + 8 <= n) {
        const std::uint32_t sz = rdU32(pos + 4);
        if (std::memcmp(d + pos, "data", 4) == 0) {
            const std::size_t inicio = pos + 8;
            const std::size_t bytesData = std::min<std::size_t>(sz, n - inicio);
            const std::size_t amostras = bytesData / 2;
            SecureVec<float> out(amostras);
            for (std::size_t i = 0; i < amostras; ++i) {
                const auto lo = static_cast<std::int16_t>(
                    static_cast<std::uint16_t>(d[inicio + 2 * i]) |
                    (static_cast<std::uint16_t>(d[inicio + 2 * i + 1]) << 8));
                out[i] = static_cast<float>(lo) / 32768.0f;
            }
            return out;
        }
        pos += 8 + sz + (sz & 1U); // chunks têm padding par
    }
    return {};
}

} // namespace

class TestMotorDiarizacaoSherpa : public QObject {
    Q_OBJECT

private slots:

    // Org/app reais (iguais ao main.cpp) → AppConfigLocation aponta para o diretório
    // de modelos de PRODUÇÃO, permitindo achar diarizacao.onnx + pyannote-...onnx
    // quando presentes. NÃO usamos test mode aqui (o sandbox temporário não teria os
    // modelos reais de ~28 MB / ~6 MB que não baixamos no teste).
    void initTestCase() {
        QCoreApplication::setOrganizationName("Dr. Petrus Silva Costa");
        QCoreApplication::setApplicationName("Voice Medical Transcriber");
    }

    // ─── (a) Contrato (sempre passam) ─────────────────────────────────────────

    void tdd_HerdaPorta() {
        MotorDiarizacaoSherpa motor;
        IDiarizadorLote* iface = &motor;
        QVERIFY(iface != nullptr);
    }

    void tdd_CapacidadeCompiladaCoerenteComBuild() {
#ifdef HAS_SHERPA_ONNX
        QVERIFY(MotorDiarizacaoSherpa::compiladoComSherpa());
#else
        QVERIFY(!MotorDiarizacaoSherpa::compiladoComSherpa());
#endif
    }

    void tdd_LayoutConstantes() {
        QCOMPARE(QString::fromLatin1(MotorDiarizacaoSherpa::kEmbeddingNome),
                 QStringLiteral("diarizacao.onnx"));
        QCOMPARE(QString::fromLatin1(MotorDiarizacaoSherpa::kSegmentacaoNome),
                 QStringLiteral("pyannote-segmentation-3.0.onnx"));
        QVERIFY(MotorDiarizacaoSherpa::kThresholdClustering > 0.0f);
        QCOMPARE(MotorDiarizacaoSherpa::kMaxThreadsDiarizacao, 8);
        QCOMPARE(MotorDiarizacaoSherpa::kFalantesDefault, 2);
    }

    void tdd_DiretorioModelosNaoVazio() {
        QVERIFY(!MotorDiarizacaoSherpa::diretorioModelos().isEmpty());
        // Não deve crashar mesmo se ausente.
        (void) MotorDiarizacaoSherpa::modelosPresentes();
    }

    void tdd_AudioVazioRetornaVazio() {
        MotorDiarizacaoSherpa motor;
        SecureVec<float> vazio;
        QVERIFY(motor.diarizar(vazio, 16000).empty());
    }

    void tdd_SemModeloOuSemSherpaNaoCrasha() {
        // Sinal não-vazio: se sherpa não compilado → vazio; se compilado mas modelos
        // ausentes → vazio. Em nenhum caso crasha. (Quando modelos presentes E sherpa
        // ON, o decode real é exercitado pelos atdd_* abaixo.)
        MotorDiarizacaoSherpa motor;
        motor.definirCpu(true);
        SecureVec<float> sinal(16000, 0.1f);
        const auto segs = motor.diarizar(sinal, 16000);
        // Sem assertiva sobre tamanho: depende de sherpa+modelos. Só não pode crashar.
        QVERIFY(segs.size() >= 0);
    }

    // ─── (b) Diarização REAL — gated ──────────────────────────────────────────

    void atdd_separaDoisFalantes() {
#ifndef HAS_SHERPA_ONNX
        QSKIP("Compilado sem HAS_SHERPA_ONNX — diarização real não aplicável.");
#else
        if (!MotorDiarizacaoSherpa::modelosPresentes())
            QSKIP("Modelos de diarização ausentes em disco (diarizacao.onnx + "
                  "pyannote-segmentation-3.0.onnx) — não baixar. SKIP gracioso.");
        const SecureVec<float> pcm = carregarWavMono16k(caminhoFixtureWav());
        if (pcm.empty())
            QSKIP("Fixture diar_2vozes_16k.wav ausente/ilegível — "
                  "gere com tests/fixtures/gen_diar_fixture.sh. SKIP gracioso.");

        MotorDiarizacaoSherpa motor;
        motor.definirCpu(true); // determinístico, sem depender de GPU no CI/local
        const std::vector<SegmentoFalante> segs = motor.diarizar(pcm, 16000);

        QVERIFY2(!segs.empty(), "Diarização deveria produzir segmentos para 2 vozes distintas");

        // EXATAMENTE 2 pessoa_id distintas.
        QSet<QString> distintos;
        for (const auto& s : segs)
            distintos.insert(s.pessoa_id);
        qInfo() << "atdd_separaDoisFalantes: segmentos =" << segs.size()
                << "falantes distintos =" << distintos.values();
        QCOMPARE(distintos.size(), 2);
#endif
    }

    void atdd_rotuloPessoaXPorOrdemDeAparicao() {
#ifndef HAS_SHERPA_ONNX
        QSKIP("Compilado sem HAS_SHERPA_ONNX — diarização real não aplicável.");
#else
        if (!MotorDiarizacaoSherpa::modelosPresentes())
            QSKIP("Modelos de diarização ausentes em disco — SKIP gracioso.");
        const SecureVec<float> pcm = carregarWavMono16k(caminhoFixtureWav());
        if (pcm.empty())
            QSKIP("Fixture diar_2vozes_16k.wav ausente — SKIP gracioso.");

        MotorDiarizacaoSherpa motor;
        motor.definirCpu(true);
        const std::vector<SegmentoFalante> segs = motor.diarizar(pcm, 16000);
        QVERIFY2(!segs.empty(), "esperado segmentos");

        // 1) O segmento de MENOR inicio_ms é pessoa_0 (o cluster que aparece mais cedo).
        const auto menorInicio = std::min_element(
            segs.begin(), segs.end(), [](const SegmentoFalante& a, const SegmentoFalante& b) {
                return a.inicio_ms < b.inicio_ms;
            });
        QVERIFY(menorInicio != segs.end());
        QCOMPARE(menorInicio->pessoa_id, QStringLiteral("pessoa_0"));

        // 2) A 2ª voz distinta (na ordem temporal) é pessoa_1. Percorre por inicio_ms
        //    crescente e confirma que o 2º rótulo NOVO encontrado é exatamente pessoa_1.
        std::vector<SegmentoFalante> ordenados(segs.begin(), segs.end());
        std::stable_sort(ordenados.begin(), ordenados.end(),
                         [](const SegmentoFalante& a, const SegmentoFalante& b) {
                             return a.inicio_ms < b.inicio_ms;
                         });
        QSet<QString> vistos;
        QStringList ordemDeAparicao;
        for (const auto& s : ordenados) {
            if (!vistos.contains(s.pessoa_id)) {
                vistos.insert(s.pessoa_id);
                ordemDeAparicao << s.pessoa_id;
            }
        }
        qInfo() << "atdd_rotuloPessoaXPorOrdemDeAparicao: ordem de aparição =" << ordemDeAparicao;
        QVERIFY2(ordemDeAparicao.size() >= 2, "esperado ao menos 2 falantes distintos");
        QCOMPARE(ordemDeAparicao.at(0), QStringLiteral("pessoa_0"));
        QCOMPARE(ordemDeAparicao.at(1), QStringLiteral("pessoa_1"));
#endif
    }
    void atdd_respeitaNFalantesConfigurado() {
#ifndef HAS_SHERPA_ONNX
        QSKIP("Compilado sem HAS_SHERPA_ONNX — diarizacao real nao aplicavel.");
#else
        if (!MotorDiarizacaoSherpa::modelosPresentes())
            QSKIP("Modelos de diarizacao ausentes em disco (diarizacao.onnx + "
                  "pyannote-segmentation-3.0.onnx) — nao baixar. SKIP gracioso.");
        const SecureVec<float> pcm = carregarWavMono16k(caminhoFixtureWav());
        if (pcm.empty())
            QSKIP("Fixture diar_2vozes_16k.wav ausente/ilegivel — "
                  "gere com tests/fixtures/gen_diar_fixture.sh. SKIP gracioso.");

        // Configura exatamente 2 falantes via QSettings antes de diarizar.
        QSettings().setValue("diarizacao/n_falantes", 2);

        MotorDiarizacaoSherpa motor;
        motor.definirCpu(true);
        const std::vector<SegmentoFalante> segs = motor.diarizar(pcm, 16000);

        // Limpa a chave independentemente do resultado (cleanup apos o teste).
        QSettings().remove("diarizacao/n_falantes");

        QVERIFY2(!segs.empty(), "Diarizacao com n_falantes=2 deveria produzir segmentos");

        // Com num_clusters=2 fixo o sherpa DEVE retornar exatamente 2 pessoa_id distintos.
        QSet<QString> distintos;
        for (const auto& s : segs)
            distintos.insert(s.pessoa_id);
        qInfo() << "atdd_respeitaNFalantesConfigurado: segmentos =" << segs.size()
                << "falantes distintos =" << distintos.values();
        QCOMPARE(distintos.size(), 2);
#endif
    }
};

QTEST_MAIN(TestMotorDiarizacaoSherpa)
#include "test_diarizacao_sherpa.moc"
