// ─────────────────────────────────────────────────────────────────────────────
// F4 / ID-288 — Ferramenta de avaliação de modelos de embedding de falante.
//
// NÃO faz parte do produto. É ferramenta de bancada (build separado, fora do
// enable_testing) usada uma vez para a decisão de F4: escolher o modelo de
// produção (CAM++ vs WeSpeaker) por EER. Os embeddings DEVEM sair do caminho
// real de produção — featurizer F3 + ONNX via GerenciadorEmbeddings — para o EER
// refletir a pipeline, não um re-impl Python.
//
// Entrada : um manifesto TSV  "rotulo<TAB>caminho.f32"  (1 áudio por linha) +
//           um .onnx de speaker embedding.
//           Cada .f32 é PCM mono 16 kHz float32 little-endian (gerado por ffmpeg
//           '-f f32le -ac 1 -ar 16000'). Escolhemos .f32 cru para o tool não
//           depender de parser WAV; a conversão fica no script de preparação.
// Saída   : <out_prefix>.emb.f32   — matriz [N, D] float32 little-endian (row-major)
//           <out_prefix>.meta.tsv  — "rotulo<TAB>D<TAB>nFrames" por áudio (mesma ordem)
//           e imprime no stdout: D autodetectado, inputEhMel, nº de áudios OK.
//
// Uso: f4_eval_embeddings <modelo.onnx> <manifesto.tsv> <out_prefix>
//
// Build (não roda em CI): cmake -DBUILD_F4_EVAL_TOOL=ON ... && cmake --build . --target
// f4_eval_embeddings ─────────────────────────────────────────────────────────────────────────────
#include "middleware/gerenciador_embeddings.hpp"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QTextStream>

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

// Lê um arquivo de PCM float32 cru (mono 16 kHz) para um vetor<float>.
std::vector<float> lerF32(const QString& caminho, bool& ok) {
    ok = false;
    QFile f(caminho);
    if (!f.open(QIODevice::ReadOnly)) {
        std::fprintf(stderr, "  [erro] nao abriu %s\n", qPrintable(caminho));
        return {};
    }
    const QByteArray bytes = f.readAll();
    f.close();
    if (bytes.size() % static_cast<int>(sizeof(float)) != 0) {
        std::fprintf(stderr, "  [erro] %s nao e multiplo de 4 bytes\n", qPrintable(caminho));
        return {};
    }
    const size_t n = static_cast<size_t>(bytes.size()) / sizeof(float);
    std::vector<float> pcm(n);
    std::memcpy(pcm.data(), bytes.constData(), n * sizeof(float));
    ok = true;
    return pcm;
}

} // namespace

int main(int argc, char** argv) {
    // GerenciadorEmbeddings não precisa de event loop, mas QSettings/QStandardPaths
    // (usados em paths internos) querem um QCoreApplication vivo. Barato e seguro.
    QCoreApplication app(argc, argv);

    if (argc != 4) {
        std::fprintf(stderr,
                     "uso: %s <modelo.onnx> <manifesto.tsv> <out_prefix>\n"
                     "  manifesto: linhas 'rotulo<TAB>caminho.f32' (PCM mono 16kHz float32 LE)\n",
                     argv[0]);
        return 2;
    }
    const QString modelo = QString::fromLocal8Bit(argv[1]);
    const QString manifesto = QString::fromLocal8Bit(argv[2]);
    const QString outPrefix = QString::fromLocal8Bit(argv[3]);

    GerenciadorEmbeddings ge;
    if (!ge.inicializarONNX(modelo)) {
        std::fprintf(stderr, "[FATAL] inicializarONNX falhou para %s\n", qPrintable(modelo));
        std::fprintf(stderr, "        (modelo nao carregou / ficou em modo stub)\n");
        return 1;
    }
    std::fprintf(stderr, "[ok] modelo carregado: %s\n", qPrintable(QFileInfo(modelo).fileName()));

    QFile mf(manifesto);
    if (!mf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        std::fprintf(stderr, "[FATAL] nao abriu manifesto %s\n", qPrintable(manifesto));
        return 1;
    }
    QTextStream in(&mf);

    QFile embOut(outPrefix + ".emb.f32");
    QFile metaOut(outPrefix + ".meta.tsv");
    if (!embOut.open(QIODevice::WriteOnly) ||
        !metaOut.open(QIODevice::WriteOnly | QIODevice::Text)) {
        std::fprintf(stderr, "[FATAL] nao abriu saidas em %s.*\n", qPrintable(outPrefix));
        return 1;
    }
    QTextStream metaStream(&metaOut);

    int total = 0, ok = 0, dimGlobal = -1;
    while (!in.atEnd()) {
        const QString linha = in.readLine().trimmed();
        if (linha.isEmpty() || linha.startsWith('#'))
            continue;
        const QStringList campos = linha.split('\t');
        if (campos.size() < 2) {
            std::fprintf(stderr, "  [skip] linha mal-formada: %s\n", qPrintable(linha));
            continue;
        }
        ++total;
        const QString rotulo = campos[0];
        const QString caminho = campos[1];

        bool lido = false;
        std::vector<float> pcm = lerF32(caminho, lido);
        if (!lido || pcm.empty()) {
            std::fprintf(stderr, "  [skip] %s (pcm vazio/ilegivel)\n", qPrintable(caminho));
            continue;
        }

        // CAMINHO REAL DE PRODUÇÃO: F3 featurizer + ONNX.
        std::vector<float> emb = ge.extrairEmbedding(pcm);
        if (emb.empty()) {
            std::fprintf(stderr, "  [skip] %s -> embedding vazio\n", qPrintable(caminho));
            continue;
        }
        const int D = static_cast<int>(emb.size());
        if (dimGlobal < 0)
            dimGlobal = D;
        if (D != dimGlobal) {
            std::fprintf(stderr, "  [skip] %s -> D=%d != esperado %d\n", qPrintable(caminho), D,
                         dimGlobal);
            continue;
        }

        embOut.write(reinterpret_cast<const char*>(emb.data()),
                     static_cast<qint64>(emb.size() * sizeof(float)));
        metaStream << rotulo << '\t' << D << '\t' << static_cast<int>(pcm.size()) << '\n';
        ++ok;
    }
    metaStream.flush();
    embOut.close();
    metaOut.close();
    mf.close();

    std::fprintf(stderr, "[done] %s | D=%d | %d/%d audios extraidos -> %s.emb.f32\n",
                 qPrintable(QFileInfo(modelo).fileName()), dimGlobal, ok, total,
                 qPrintable(outPrefix));
    // stdout = linha-resumo machine-readable para o script orquestrador.
    std::printf("MODEL=%s\tDIM=%d\tOK=%d\tTOTAL=%d\n", qPrintable(QFileInfo(modelo).fileName()),
                dimGlobal, ok, total);
    return (ok > 0) ? 0 : 1;
}
