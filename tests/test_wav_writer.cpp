/**
 * @file test_wav_writer.cpp
 * @brief Testes do utilitário WAV compartilhado (T3) + WAV temporário LGPD (T4).
 *
 * Onda W-M2, Lane B. T3 cobre `escreverWavInt16` (extraído de
 * `LeitorEscritorArquivos::salvarAudio`, DRY) e o round-trip com
 * `LeitorEscritorArquivos::carregarAudio`. T4 cobre o contrato LGPD do WAV
 * temporário consumido pelo sidecar Python: permissões restritas
 * (dir 0700 / arquivo 0600) e expurgo seguro (zeroing físico antes do
 * unlink, espelhando `PRAGMA secure_delete` do SQLite — ID-152).
 */

#include "backend/leitor_escritor_arquivos.hpp"
#include "backend/wav_writer.hpp"
#include "foundation/secure_memory.hpp"
#include <QFile>
#include <QFileDevice>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtEndian>
#include <QtTest>

namespace {

/// Lê os 44 bytes do cabeçalho RIFF/WAVE cru, sem depender do struct WavHeader
/// (o teste verifica o FORMATO em disco, não a representação em memória).
struct CabecalhoCru {
    QByteArray riff;
    quint32 fileSize = 0;
    QByteArray wave;
    quint16 numChannels = 0;
    quint32 sampleRate = 0;
    quint16 bitsPerSample = 0;
    quint32 dataSize = 0;
};

CabecalhoCru lerCabecalhoCru(const QString& caminho) {
    QFile f(caminho);
    f.open(QIODevice::ReadOnly);
    const QByteArray bytes = f.read(44);
    CabecalhoCru h;
    h.riff = bytes.mid(0, 4);
    h.fileSize = qFromLittleEndian<quint32>(bytes.mid(4, 4).constData());
    h.wave = bytes.mid(8, 4);
    h.numChannels = qFromLittleEndian<quint16>(bytes.mid(22, 2).constData());
    h.sampleRate = qFromLittleEndian<quint32>(bytes.mid(24, 4).constData());
    h.bitsPerSample = qFromLittleEndian<quint16>(bytes.mid(34, 2).constData());
    h.dataSize = qFromLittleEndian<quint32>(bytes.mid(40, 4).constData());
    return h;
}

} // namespace

class TestWavWriter : public QObject {
    Q_OBJECT

private slots:
    // ═══════════════════ T3 — escreverWavInt16 compartilhado ═══════════════════

    void tdd_escreverWavInt16GeraHeaderRiffValido() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString caminho = dir.filePath("teste.wav");

        const std::vector<float> amostras(1600, 0.0f); // 0.1s @ 16kHz, silêncio
        QVERIFY2(escreverWavInt16(caminho, amostras, 16000),
                 "escreverWavInt16 deve ter sucesso escrevendo em diretório válido");

        const CabecalhoCru h = lerCabecalhoCru(caminho);
        QCOMPARE(h.riff, QByteArray("RIFF"));
        QCOMPARE(h.wave, QByteArray("WAVE"));
        QCOMPARE(h.numChannels, quint16(1));
        QCOMPARE(h.sampleRate, quint32(16000));
        QCOMPARE(h.bitsPerSample, quint16(16));
        QCOMPARE(h.dataSize, quint32(amostras.size() * sizeof(int16_t)));
        // fileSize = header(44) - 8 (RIFF+fileSize não contados) + dataSize
        QCOMPARE(h.fileSize, quint32(44 - 8 + amostras.size() * sizeof(int16_t)));
    }

    void tdd_escreverWavInt16FalhaAoAbrirDiretorioInexistente() {
        const QString caminho = "/caminho/que/nao/existe/nunca/teste.wav";
        const std::vector<float> amostras(10, 0.0f);

        // Contrato bool (desvio documentado no header): falha de abertura deve
        // ser sinalizada ao chamador, não engolida silenciosamente.
        QVERIFY2(!escreverWavInt16(caminho, amostras, 16000),
                 "escreverWavInt16 deve retornar false quando o diretório não existe");
    }

    void tdd_escreverWavInt16RoundTripComCarregarAudio() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString caminho = dir.filePath("roundtrip.wav");

        constexpr int kNumAmostras = 1600; // 0.1s @ 16kHz
        std::vector<float> amostras(kNumAmostras, 0.5f);
        QVERIFY(escreverWavInt16(caminho, amostras, 16000));

        LeitorEscritorArquivos leitor;
        const std::vector<float> resultado = leitor.carregarAudio(caminho);

        QVERIFY2(!resultado.empty(),
                 "round-trip escreverWavInt16 -> carregarAudio deve decodificar");
        // 16kHz->16kHz é 1:1; FFmpeg pode aparar/atrasar poucos frames (mesma
        // tolerância do teste legado tdd_carregarAudioWAVSintetico).
        QVERIFY2(resultado.size() <= kNumAmostras + 64, "tamanho decodificado deve ser coerente");
        for (float amostra : resultado) {
            QVERIFY2(amostra >= -1.0f && amostra <= 1.0f,
                     "amostra decodificada fora do clamp ±1.0");
        }
    }

    void tdd_escreverWavInt16ClampAmostrasForaDeFaixa() {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString caminho = dir.filePath("clamp.wav");

        // Fora de [-1, 1] — deve saturar em ±32767 (int16), não dar overflow/UB.
        const std::vector<float> amostras = {2.0f, -2.0f, 100.0f, -100.0f};
        QVERIFY(escreverWavInt16(caminho, amostras, 16000));

        QFile f(caminho);
        QVERIFY(f.open(QIODevice::ReadOnly));
        f.seek(44); // pula o header
        const QByteArray dados = f.readAll();
        QCOMPARE(dados.size(), int(amostras.size() * sizeof(int16_t)));

        const auto* amostrasInt16 = reinterpret_cast<const int16_t*>(dados.constData());
        QCOMPARE(amostrasInt16[0], int16_t(32767));  // clamp de 2.0f
        QCOMPARE(amostrasInt16[1], int16_t(-32767)); // clamp de -2.0f
        QCOMPARE(amostrasInt16[2], int16_t(32767));  // clamp de 100.0f
        QCOMPARE(amostrasInt16[3], int16_t(-32767)); // clamp de -100.0f
    }

    // ═══════════════════ T4 — WAV temporário LGPD ═══════════════════

    void tdd_escreverWavTemporarioArquivoComPermissao0600() {
        const SecureVec<float> amostras(1600, 0.5f);
        auto r = escreverWavTemporario(amostras, 16000);
        QVERIFY2(r.has_value(),
                 "escreverWavTemporario deve ter sucesso em ambiente de teste normal");

        const QString caminho = *r;
        QVERIFY(QFile::exists(caminho));

        const QFileDevice::Permissions perms = QFile::permissions(caminho);
        QVERIFY2(perms.testFlag(QFileDevice::ReadOwner), "dono deve poder ler");
        QVERIFY2(perms.testFlag(QFileDevice::WriteOwner), "dono deve poder escrever");
        QVERIFY2(!perms.testFlag(QFileDevice::ReadGroup), "grupo NÃO deve ler (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::WriteGroup), "grupo NÃO deve escrever (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::ReadOther), "outros NÃO devem ler (0600)");
        QVERIFY2(!perms.testFlag(QFileDevice::WriteOther), "outros NÃO devem escrever (0600)");

        apagarWavComZeroing(caminho); // cleanup
    }

    void tdd_escreverWavTemporarioDiretorioComPermissao0700() {
        const SecureVec<float> amostras(10, 0.0f);
        auto r = escreverWavTemporario(amostras, 16000);
        QVERIFY(r.has_value());

        const QString dirPath = QFileInfo(*r).absolutePath();
        const QFileDevice::Permissions perms = QFile::permissions(dirPath);
        QVERIFY2(perms.testFlag(QFileDevice::ReadOwner) &&
                     perms.testFlag(QFileDevice::WriteOwner) &&
                     perms.testFlag(QFileDevice::ExeOwner),
                 "dono deve ler/escrever/atravessar o diretório temporário");
        QVERIFY2(!perms.testFlag(QFileDevice::ReadGroup) && !perms.testFlag(QFileDevice::ReadOther),
                 "diretório temporário NÃO deve ser acessível por grupo/outros (0700)");

        apagarWavComZeroing(*r); // cleanup (diretório persiste — é compartilhado entre sessões)
    }

    void tdd_zerarConteudoArquivoSobrescreveComZerosPreservandoTamanho() {
        // Amostras que garantidamente produzem bytes não-zero no payload int16.
        const SecureVec<float> amostras(2000, 0.75f);
        auto r = escreverWavTemporario(amostras, 16000);
        QVERIFY(r.has_value());
        const QString caminho = *r;

        const qint64 tamanhoAntes = QFileInfo(caminho).size();
        QVERIFY(tamanhoAntes > 44); // header + payload

        {
            // Sanity: confirma que o payload TEM bytes não-zero antes de zerar
            // (senão o teste de zeroing seria vácuo).
            QFile f(caminho);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray conteudo = f.readAll();
            QVERIFY2(conteudo.count('\0') < conteudo.size(),
                     "payload de 0.75f não deveria ser todo-zero antes do zeroing");
        }

        QVERIFY2(zerarConteudoArquivo(caminho), "zerarConteudoArquivo deve ter sucesso");

        QCOMPARE(QFileInfo(caminho).size(), tamanhoAntes); // tamanho preservado (sem truncar)

        QFile f(caminho);
        QVERIFY(f.open(QIODevice::ReadOnly));
        const QByteArray conteudo = f.readAll();
        QCOMPARE(conteudo.size(), int(tamanhoAntes));
        QVERIFY2(conteudo.count('\0') == conteudo.size(),
                 "todos os bytes devem ser zero após zeroing");

        QFile::remove(caminho); // cleanup manual (já zerado)
    }

    void tdd_zerarConteudoArquivoCaminhoInexistenteNoop() {
        QVERIFY2(zerarConteudoArquivo("/caminho/que/nao/existe/nunca.wav"),
                 "zerarConteudoArquivo de caminho inexistente é NOOP (true), não erro");
    }

    void tdd_apagarWavComZeroingRemoveArquivo() {
        const SecureVec<float> amostras(100, 0.5f);
        auto r = escreverWavTemporario(amostras, 16000);
        QVERIFY(r.has_value());
        const QString caminho = *r;
        QVERIFY(QFile::exists(caminho));

        apagarWavComZeroing(caminho);

        QVERIFY2(!QFile::exists(caminho), "apagarWavComZeroing deve remover o arquivo");
    }

    void tdd_apagarWavComZeroingDuplaChamadaNaoErra() {
        const SecureVec<float> amostras(100, 0.5f);
        auto r = escreverWavTemporario(amostras, 16000);
        QVERIFY(r.has_value());
        const QString caminho = *r;

        apagarWavComZeroing(caminho);
        QVERIFY(!QFile::exists(caminho));

        // idempotência: segunda chamada sobre caminho já removido não deve
        // crashar nem "reaparecer" o arquivo.
        apagarWavComZeroing(caminho);
        QVERIFY2(!QFile::exists(caminho),
                 "dupla chamada de apagarWavComZeroing continua NOOP seguro");
    }
};

QTEST_GUILESS_MAIN(TestWavWriter)
#include "test_wav_writer.moc"
