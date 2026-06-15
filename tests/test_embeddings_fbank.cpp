/**
 * @file test_embeddings_fbank.cpp
 * @brief (F3/ID-288) Paridade numérica do featurizer fbank Kaldi do GerenciadorEmbeddings.
 *
 * O front-end acústico do GerenciadorEmbeddings foi migrado de log-mel "caseiro"
 * (mel-major [1,80,T], SEM CMN) para fbank estilo Kaldi 80-dim TIME-MAJOR [1,T,80]
 * + CMN global (mean-only). Os modelos de speaker embedding (CAM++/WeSpeaker/
 * pyannote-onnx) exigem exatamente esse front-end; divergência degrada o embedding
 * SEM dar erro (risco clínico). Este teste TRAVA a corretude do featurizer contra um
 * gabarito gerado pela impl canônica (kaldi-native-fbank 1.22.3), via cos_sim > 0.9999.
 *
 * GATE DE CI OFFLINE: NÃO requer o modelo .onnx — exercita apenas o featurizer puro
 * (computarFbankParaTeste, exposto para paridade). Roda headless.
 *
 * FIXTURES (geradas por tests/fixtures/gen_fbank_golden.py; ver doc no topo do script):
 *   fbank_input_pcm.f32 : [int32 N][N float32]                 — PCM cru de entrada.
 *   fbank_golden.f32    : [int32 T][int32 80][T*80 float32]    — features [T,80] time-major,
 *                                                                já com CMN global mean-only.
 */

#include "middleware/gerenciador_embeddings.hpp"
#include <QFile>
#include <QString>
#include <QtTest>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Diretório das fixtures, resolvido relativo ao SOURCE deste teste (padrão do projeto,
// cf. test_gerenciador_dicionario.cpp). __FILE__ = .../tests/test_embeddings_fbank.cpp →
// section(... 0,-2) corta o nome do arquivo, sobrando .../tests.
QString fixturesDir() {
    const QString aqui = QString(__FILE__).section('/', 0, -2); // .../tests
    return aqui + "/fixtures";
}

// Lê o PCM de entrada: [int32 N][N float32] little-endian.
bool lerPcm(const QString& path, std::vector<float>& out) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray raw = f.readAll();
    f.close();
    if (raw.size() < static_cast<int>(sizeof(qint32)))
        return false;
    const char* p = raw.constData();
    qint32 n = 0;
    std::memcpy(&n, p, sizeof(qint32));
    if (n <= 0)
        return false;
    const int esperado =
        static_cast<int>(sizeof(qint32) + static_cast<qsizetype>(n) * sizeof(float));
    if (raw.size() < esperado)
        return false;
    out.resize(static_cast<size_t>(n));
    std::memcpy(out.data(), p + sizeof(qint32), static_cast<size_t>(n) * sizeof(float));
    return true;
}

// Lê o gabarito: [int32 T][int32 80][T*80 float32] little-endian (time-major).
bool lerGolden(const QString& path, std::vector<float>& out, int& tOut, int& dOut) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QByteArray raw = f.readAll();
    f.close();
    if (raw.size() < static_cast<int>(2 * sizeof(qint32)))
        return false;
    const char* p = raw.constData();
    qint32 t = 0, d = 0;
    std::memcpy(&t, p, sizeof(qint32));
    std::memcpy(&d, p + sizeof(qint32), sizeof(qint32));
    if (t <= 0 || d <= 0)
        return false;
    const qsizetype nFloats = static_cast<qsizetype>(t) * d;
    const int esperado = static_cast<int>(2 * sizeof(qint32) + nFloats * sizeof(float));
    if (raw.size() < esperado)
        return false;
    out.resize(static_cast<size_t>(nFloats));
    std::memcpy(out.data(), p + 2 * sizeof(qint32), static_cast<size_t>(nFloats) * sizeof(float));
    tOut = static_cast<int>(t);
    dOut = static_cast<int>(d);
    return true;
}

double cosSim(const std::vector<float>& a, const std::vector<float>& b) {
    double dot = 0.0, na = 0.0, nb = 0.0;
    for (size_t i = 0; i < a.size(); ++i) {
        dot += static_cast<double>(a[i]) * b[i];
        na += static_cast<double>(a[i]) * a[i];
        nb += static_cast<double>(b[i]) * b[i];
    }
    if (na < 1e-30 || nb < 1e-30)
        return 0.0;
    return dot / (std::sqrt(na) * std::sqrt(nb));
}

} // namespace

class TestEmbeddingsFbank : public QObject {
    Q_OBJECT

private slots:
    // As fixtures precisam existir (geradas pelo script Python). Sem elas o gate de
    // paridade não pode rodar — falha explícita (não silenciosa).
    void initTestCase() {
        const QString dir = fixturesDir();
        QVERIFY2(QFile::exists(dir + "/fbank_input_pcm.f32"),
                 qPrintable("fixture ausente: " + dir +
                            "/fbank_input_pcm.f32 "
                            "(rode tests/fixtures/gen_fbank_golden.py)"));
        QVERIFY2(QFile::exists(dir + "/fbank_golden.f32"),
                 qPrintable("fixture ausente: " + dir +
                            "/fbank_golden.f32 "
                            "(rode tests/fixtures/gen_fbank_golden.py)"));
    }

    // Núcleo F3: featurizer C++ bate o gabarito kaldi-native-fbank em forma E valor.
    void tdd_fbankParidadeComGabaritoKaldi() {
        std::vector<float> pcm;
        QVERIFY2(lerPcm(fixturesDir() + "/fbank_input_pcm.f32", pcm),
                 "falha ao ler fbank_input_pcm.f32");
        QVERIFY(!pcm.empty());

        std::vector<float> golden;
        int tGolden = 0, dGolden = 0;
        QVERIFY2(lerGolden(fixturesDir() + "/fbank_golden.f32", golden, tGolden, dGolden),
                 "falha ao ler fbank_golden.f32");
        QCOMPARE(dGolden, 80);

        GerenciadorEmbeddings g; // modo stub (sem ONNX) — featurizer é independente do modelo
        int tCpp = 0;
        std::vector<float> feats = g.computarFbankParaTeste(pcm, tCpp);

        // Dimensões idênticas: mesmo número de frames e 80 bins, mesmo total de floats.
        QCOMPARE(tCpp, tGolden);
        QCOMPARE(static_cast<int>(feats.size()), tGolden * 80);
        QCOMPARE(feats.size(), golden.size());

        // Paridade numérica: cos_sim do flatten time-major deve passar do limiar travado.
        const double sim = cosSim(feats, golden);
        qInfo() << "fbank cos_sim(C++, golden) =" << sim;
        QVERIFY2(
            sim > 0.9999,
            qPrintable(
                QString("cos_sim %1 <= 0.9999 — featurizer fora de paridade").arg(sim, 0, 'f', 8)));
    }

    // Invariante de borda: PCM vazio → sem frames, sem crash (contrato do método de teste).
    void tdd_fbankPcmVazioRetornaVazio() {
        GerenciadorEmbeddings g;
        int t = -1;
        auto feats = g.computarFbankParaTeste({}, t);
        QVERIFY(feats.empty());
        QCOMPARE(t, 0);
    }
};

QTEST_GUILESS_MAIN(TestEmbeddingsFbank)
#include "test_embeddings_fbank.moc"
